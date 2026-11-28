#ifndef NETWORK_H
#define NETWORK_H

#include <stdbool.h>

typedef enum {
    NET_EVENT_NONE = 0,
    NET_EVENT_MEASUREMENT_OK,   // POST /api/measurements onnistui (HTTP 201)
    NET_EVENT_SETTINGS_OK,      // GET /api/settings onnistui (HTTP 200) ja arvo 10-50 %
    NET_EVENT_ERROR,            // DNS-, TLS-, TCP- tai HTTP-virhe (400, 401, 500 ym.)
    NET_EVENT_TIMEOUT           // 90 s aikakatkaisu (esim. Render ei herännyt ajoissa)
} network_event_t;

// Alustaa TLS-konfiguraation CA-sertifikaatilla (kutsu cyw43_arch_init() jälkeen)
bool network_init(void);

// Palauttaa true, jos verkkopyyntö on parhaillaan käynnissä
bool network_is_busy(void);

// Palauttaa true, jos Wi-Fi-yhteys on päällä (CYW43_LINK_UP)
bool network_is_wifi_connected(void);

// Käynnistää asynkronisen POST /api/measurements -pyynnön
bool network_send_measurement(int temp, int air_humidity, int soil_adc, int soil_percent);

// Käynnistää asynkronisen GET /api/settings -pyynnön
bool network_fetch_settings(void);

// Kutsu pääsilmukassa: valvoo 90 s aikakatkaisua ja palauttaa valmistuneen tapahtuman.
// Jos paluuarvo on NET_EVENT_SETTINGS_OK, uusi raja-arvo kirjoitetaan out_threshold-osoittimeen.
network_event_t network_poll(int *out_threshold);

#endif // NETWORK_H