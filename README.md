# Sularin-projekti: IoT-Kasvuolosuhteiden seurantajärjestelmä KasteluVahti

Raspberry Pi Pico 2 W -alustalle rakennettu kasvuolosuhteiden seurantajärjestelmä. Projekti on toteutettu **resurssipula-teemalla** mahdollisimman yksinkertaisilla komponenteilla ja työkaluilla – itse kosteusanturista lähtien.

**Keskeiset ominaisuudet:**
- **Mittaukset:** Itse rakennettu mullankosteusanturi (%) sekä DHT11-anturi lämpötilan ja ilmankosteuden mittaukseen.
- **Paikallinen hälytys:** LED-merkkivalo syttyy, kun mullan kosteus alittaa asetetun kastelurajan.
- **Kalibrointi ilman lisäpainikkeita:** Käyttäjäkalibrointi ja tehdasasetusten palautus hoituvat suoraan Picon `BOOTSEL`-painikkeella.
- **Pilvipalvelu & käyttöliittymä:** Laite lähettää 10 minuutin keskiarvot suojatusti (HTTPS) Renderissä pyörivälle backendille, ja mittauksia sekä hälytysrajaa hallitaan GitHub Pages -käyttöliittymästä.

## Live-palvelut

- **Web-käyttöliittymä (Frontend):** https://fabiantimplaru.github.io/Sularin-projekti/
- **Backend API (Render):** [sularin-backend.onrender.com](https://sularin-backend.onrender.com)
  - [Viimeisin mittaus (`/api/measurements/latest`)](https://sularin-backend.onrender.com/api/measurements/latest)
  - [Hälytysraja-asetus (`/api/settings`)](https://sularin-backend.onrender.com/api/settings)
  - [Palvelimen tila (`/api/status`)](https://sularin-backend.onrender.com/api/status)
*(Huom. Renderin ilmaisinstanssi menee lepotilaan käyttämättömänä, joten ensimmäinen pyyntö voi kestää 30–60 sekuntia.)*

---

## Quick Start

1. **Kloonaa repositorio**
   ```bash
   git clone [https://github.com/FabianTimplaru/Sularin-projekti.git](https://github.com/FabianTimplaru/Sularin-projekti.git)
   ```
2. **Rakenna laite:** Kasaa kosteusanturi ja kytke komponentit Pico 2 W:hen [laitteisto- ja firmware-ohjeen](firmware/README.md) mukaisesti.
3. **Määritä verkkoyhteys:** Kopioi `firmware/include/wifi_config.example.h` nimelle `wifi_config.h` ja täytä oma `WIFI_SSID`, `WIFI_PASSWORD`, `SERVER_ADDRESS` (`sularin-backend.onrender.com`) ja `API_KEY`.
4. **Asenna firmware:** Käännä koodi ja kopioi `PicoApp.uf2` Raspberry Pi Pico 2 W:lle ([tarkemmat kääntöohjeet](firmware/README.md#firmwaren-kääntäminen-ja-asennus)).
5. **Seuraa mittauksia:** Tarkista viimeisin saapunut mittaus [backendin API:sta](https://sularin-backend.onrender.com/api/measurements/latest) tai avaa [web-käyttöliittymä](https://fabiantimplaru.github.io/Sularin-projekti/).

---

## Kansiorakenne ja tarkemmat ohjeet

```text
sularin-projekti/
├── backend/       # Node.js / TypeScript REST API (Render + Supabase PostgreSQL)
├── calibration/   # Anturin kalibrointidata ja regressiomalli
├── firmware/      # Raspberry Pi Pico 2 W -ohjelmisto ja laitteiston rakennusohje
└── front/         # Staattinen web-käyttöliittymä (GitHub Pages)
```

- **[Firmware ja laitteisto](firmware/README.md)** – komponenttilista, kytkennät, kääntäminen, kalibrointi ja TLS-toteutus
- **[Backend](backend/README.md)** – REST API, PostgreSQL/Supabase-tietokanta, Render-julkaisu ja integraatio-ohjeet
- **[Frontend](front/README.md)** – käyttöliittymä, SSE-päivitykset ja GitHub Pages -julkaisu
- **[Testausraportti](TESTING.md)** – järjestelmän yhteistoimintatestit, virhetilanteet ja mittausvarmennus
