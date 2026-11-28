import express, { Express, NextFunction, Request, Response } from 'express';
import { measurementSchema } from './schemas/measurement.schema';
import type { Measurement } from './types/measurement';
import { addMeasurement, getAllMeasurements, getLatestMeasurement } from './storage/measurement.store';
import { getSettings, updateSettings } from './storage/settings.store';
import { settingsSchema } from './schemas/settings.schema';
import 'dotenv/config';
import cors from 'cors';

const app: Express = express();
const PORT = Number(process.env.PORT ?? 3000);

// SSE (Server-Sent Events) clients set
const clients = new Set<Response>();

// SSE helper function
function broadcastMeasurement(measurement: Measurement) {
    const stringMeasurement = JSON.stringify(measurement);
    clients.forEach(client => {
        client.write(`event: measurement\ndata: ${stringMeasurement}\n\n`);
    });
}

// Enable CORS for the whitelisted origins
app.use(cors({
    origin: process.env.ALLOWED_ORIGINS?.split(',')
        .map((origin) => origin.trim()) ?? []
}));

// Middleware to parse JSON request bodies
app.use(express.json());

// Endpoint to check if the server is running
app.get('/', (req: Request, res: Response) => {
    res.send('Sularin api is running');
});

// Endpoint to check the status of the device and sensor
app.get('/api/status', (req: Request, res: Response) => {
    res.json({
        "status": "online",
        "device": "Pico 2 W",
        "sensor": "soil-moisture"
    });
});

// Endpoint to get the current settings
app.get('/api/settings', async (req: Request, res: Response) => {
    res.status(200).json(await getSettings());
});

// Endpoint to get all measurements
app.get('/api/measurements', async (req: Request, res: Response) => {
    res.status(200).json(await getAllMeasurements());
});

// Endpoint to get the latest measurement
app.get('/api/measurements/latest', async (req: Request, res: Response) => {
    const latestMeasurement = await getLatestMeasurement();
    if (latestMeasurement !== undefined) {
        res.status(200).json(latestMeasurement);
    } else {
        res.status(404).json({
            "error": "No measurements available"
        });
    }
});

// Endpoint to stream measurements to the client
app.get('/api/measurements/stream', (req: Request, res: Response) => {
    res.setHeader("Content-Type", "text/event-stream");
    res.setHeader("Cache-Control", "no-cache");
    res.set("Connection", "keep-alive");
    clients.add(res);
    res.write(": connected\n\n");
    res.on("close", () => {
        clients.delete(res);
        console.log(clients.size, "clients connected");
    });
    console.log(clients.size, "clients connected");
});


// Endpoint to receive measurements from the device
// We use zod to validate the incoming data against the measurementSchema
app.post('/api/measurements', async (req: Request, res: Response) => {
    const result = measurementSchema.safeParse(req.body);

    if (result.success) {
        if (!process.env.API_TOKEN || result.data.token !== process.env.API_TOKEN) {
            res.status(401).json({
                "error": "Not authorised"
            });
            return;
        }

        const measurement: Measurement = {
            temp: result.data.temp,
            airHumidity: result.data.airHumidity,
            soilMoisture_adc: result.data.soilMoisture_adc,
            soilMoisture_percent: result.data.soilMoisture_percent,
            timestamp: new Date(),
        };

        console.log("Received measurement:", measurement);

        await addMeasurement(measurement);
        broadcastMeasurement({ ...measurement, isSimulated: false });
        res.status(201).json({
            "message": "Measurements received",
            "success": true
        });
    } else {
        res.status(400).json({
            "error": "Invalid measurement data"
        });
    }
});

// Endpoint to update the settings
// We use zod to validate the incoming data against the settingsSchema
app.patch('/api/settings', async (req: Request, res: Response) => {
    const authHeader = req.get("Authorization");
    const expectedAuth = `Bearer ${process.env.SETTINGS_TOKEN}`;

    if (authHeader !== expectedAuth) {
        res.status(401).json({
            "error": "Unauthorized access"
        });
        return;
    }

    const result = settingsSchema.safeParse(req.body);

    if (result.success) {
        await updateSettings(result.data);
        res.status(200).json(await getSettings());
    } else {
        res.status(400).json({
            "error": "Invalid settings"
        });
    }
});

// Error handling middleware
app.use((err: unknown, req: Request, res: Response, next: NextFunction) => {
    console.error('Unhandled error:', err);
    if (res.headersSent) {
        return next(err);
    }
    let statusCode = 500;

    if (typeof err === 'object' &&
        err !== null &&
        'status' in err &&
        typeof err.status === 'number' &&
        Number.isInteger(err.status) &&
        err.status >= 400 &&
        err.status <= 599) {

        statusCode = err.status;
    }

    const message = statusCode >= 500
        ? "Internal server error"
        : "Invalid request";

    res.status(statusCode).json({ error: message });
});

// Start the server
if (!process.env.API_TOKEN?.trim() || !process.env.SETTINGS_TOKEN) {
    console.error("API_TOKEN is not set in the environment variables. The server will not start.");
    process.exit(1);
}

if (Number.isInteger(PORT) && PORT > 0 && PORT < 65536) {
    app.listen(PORT, "0.0.0.0", () => {
        console.log(`Server is running on http://localhost:${PORT}`);
    });
} else {
    console.error(`Invalid PORT number: ${PORT}. Please set a valid port number between 1 and 65535.`);
    process.exit(1);
}
