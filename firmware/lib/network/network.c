#include "network.h"
#include "render_ca.h"
#include "wifi_config.h"

#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "lwip/dns.h"
#include "lwip/altcp.h"
#include "lwip/altcp_tls.h"
#include "mbedtls/ssl.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#ifndef SERVER_PORT
#define SERVER_PORT 443
#endif

#define NETWORK_TIMEOUT_MS  90000   // 90 s Renderin lepotilasta heräämistä varten
#define REQUEST_BUF_SIZE    512
#define RESPONSE_BUF_SIZE   2048    // Render/Cloudflare-headerit vievät usein ~700-1000 tavua

typedef enum {
    REQ_NONE = 0,
    REQ_MEASUREMENT,
    REQ_SETTINGS
} request_type_t;

// Jaettu TLS-konfiguraatio (luodaan kerran -> vältetään muistin pirstoutuminen ja use-after-free)
static struct altcp_tls_config *tls_config = NULL;
static struct altcp_pcb *tls_pcb = NULL;

static bool is_busy = false;
static uint32_t request_start_ms = 0;
static uint32_t active_request_id = 0;
static request_type_t active_request = REQ_NONE;

static network_event_t pending_event = NET_EVENT_NONE;
static int fetched_threshold = 0;

static char request_buffer[REQUEST_BUF_SIZE];
static size_t request_len = 0;

static char response_buffer[RESPONSE_BUF_SIZE];
static size_t response_len = 0;

// Sulkee ALTCP-yhteyden siististi (kutsutaan vain LwIP-lukon / callbackin sisällä)
static err_t close_connection(void)
{
    if (tls_pcb == NULL) {
        return ERR_OK;
    }

    struct altcp_pcb *pcb = tls_pcb;
    tls_pcb = NULL;

    altcp_arg(pcb, NULL);
    altcp_recv(pcb, NULL);
    altcp_err(pcb, NULL);
    altcp_sent(pcb, NULL);

    err_t err = altcp_close(pcb);
    if (err != ERR_OK) {
        printf("altcp_close epaonnistui (%d), pakotetaan abort\n", err);
        altcp_abort(pcb);
        return ERR_ABRT;
    }
    return ERR_OK;
}

// Jäsentää kokonaisen HTTP-vastauksen ja asettaa pending_event-tilan
static void handle_http_response(void)
{
    int status_code = 0;
    if (sscanf(response_buffer, "HTTP/%*d.%*d %d", &status_code) != 1) {
        printf("HTTP-vastauksen tilakoodia ei voitu lukea\n");
        pending_event = NET_EVENT_ERROR;
        return;
    }

    printf("HTTP-vastaus: %d\n", status_code);

    if (active_request == REQ_MEASUREMENT) {
        if (status_code == 201 || status_code == 200) {
            pending_event = NET_EVENT_MEASUREMENT_OK;
        } else {
            printf("Mittauksen tallennus hylattiin (HTTP %d)\n", status_code);
            pending_event = NET_EVENT_ERROR;
        }
    } else if (active_request == REQ_SETTINGS) {
        if (status_code != 200) {
            printf("Asetusten haku epaonnistui (HTTP %d)\n", status_code);
            pending_event = NET_EVENT_ERROR;
            return;
        }

        const char *body = strstr(response_buffer, "\r\n\r\n");
        if (body != NULL) {
            const char *key = strstr(body, "\"minMoistureThreshold\"");
            if (key != NULL) {
                const char *colon = strchr(key, ':');
                if (colon != NULL) {
                    char *endptr = NULL;
                    long val = strtol(colon + 1, &endptr, 10);
                    if (endptr != colon + 1 && val >= 10 && val <= 50) {
                        fetched_threshold = (int)val;
                        pending_event = NET_EVENT_SETTINGS_OK;
                        return;
                    }
                }
            }
        }

        printf("Asetusten vastaus virheellinen tai arvo rajojen (10-50) ulkopuolella\n");
        pending_event = NET_EVENT_ERROR;
    }
}

// Callback: yhteys katkesi tai TLS-kättely epäonnistui (LwIP on jo vapauttanut PCB:n)
static void tls_err_cb(void *arg, err_t err)
{
    (void)arg;
    printf("TLS/TCP-virhe: %d\n", err);
    tls_pcb = NULL;
    is_busy = false;
    active_request = REQ_NONE;
    pending_event = NET_EVENT_ERROR;
}

// Callback: dataa vastaanotettu tai palvelin sulki yhteyden (p == NULL)
static err_t tls_recv_cb(void *arg, struct altcp_pcb *pcb, struct pbuf *p, err_t err)
{
    (void)arg;

    if (err != ERR_OK) {
        if (p != NULL) {
            pbuf_free(p);
        }
        err_t close_err = close_connection();
        is_busy = false;
        active_request = REQ_NONE;
        pending_event = NET_EVENT_ERROR;
        return (close_err == ERR_ABRT) ? ERR_ABRT : err;
    }

    // Palvelin sulki yhteyden -> koko HTTP-vastaus on nyt puskurissa
    if (p == NULL) {
        response_buffer[response_len] = '\0';
        handle_http_response();
        err_t close_err = close_connection();
        is_busy = false;
        active_request = REQ_NONE;
        return close_err;
    }

    // Kerätään pbuf-ketjun data yhteen puskuriin
    size_t space_left = (sizeof(response_buffer) - 1) - response_len;
    if (space_left > 0) {
        size_t to_copy = (p->tot_len < space_left) ? p->tot_len : space_left;
        pbuf_copy_partial(p, response_buffer + response_len, (u16_t)to_copy, 0);
        response_len += to_copy;
    }

    altcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}

// Callback: TLS-kättely valmis -> lähetetään HTTP-pyyntö
static err_t tls_connected_cb(void *arg, struct altcp_pcb *pcb, err_t err)
{
    (void)arg;

    if (err != ERR_OK) {
        printf("TLS-yhteys epaonnistui: %d\n", err);
        err_t close_err = close_connection();
        is_busy = false;
        active_request = REQ_NONE;
        pending_event = NET_EVENT_ERROR;
        return (close_err == ERR_ABRT) ? ERR_ABRT : err;
    }

    err_t write_err = altcp_write(pcb, request_buffer, (u16_t)request_len, TCP_WRITE_FLAG_COPY);
    if (write_err != ERR_OK) {
        printf("altcp_write virhe: %d\n", write_err);
        err_t close_err = close_connection();
        is_busy = false;
        active_request = REQ_NONE;
        pending_event = NET_EVENT_ERROR;
        return (close_err == ERR_ABRT) ? ERR_ABRT : write_err;
    }

    err_t out_err = altcp_output(pcb);
    if (out_err != ERR_OK) {
        printf("altcp_output virhe: %d\n", out_err);
        err_t close_err = close_connection();
        is_busy = false;
        active_request = REQ_NONE;
        pending_event = NET_EVENT_ERROR;
        return (close_err == ERR_ABRT) ? ERR_ABRT : out_err;
    }

    return ERR_OK;
}

// Callback: DNS selvitetty -> avataan TLS-yhteys porttiin 443
static void render_dns_found_cb(const char *name, const ip_addr_t *ipaddr, void *arg)
{
    uint32_t cb_req_id = (uint32_t)(uintptr_t)arg;

    // Ohitetaan myöhässä saapunut DNS-vastaus, jos pyyntö ehti jo aikakatkaistua
    if (!is_busy || cb_req_id != active_request_id) {
        return;
    }

    if (ipaddr == NULL) {
        printf("DNS-selvitys epaonnistui: %s\n", name);
        is_busy = false;
        active_request = REQ_NONE;
        pending_event = NET_EVENT_ERROR;
        return;
    }

    tls_pcb = altcp_tls_new(tls_config, IPADDR_TYPE_V4);
    if (tls_pcb == NULL) {
        printf("altcp_tls_new epaonnistui (muisti loppu?)\n");
        is_busy = false;
        active_request = REQ_NONE;
        pending_event = NET_EVENT_ERROR;
        return;
    }

    // Pakollinen Renderille (SNI): kertoo palvelimelle kohdedomainin
    mbedtls_ssl_set_hostname((mbedtls_ssl_context *)altcp_tls_context(tls_pcb), SERVER_ADDRESS);

    altcp_arg(tls_pcb, NULL);
    altcp_recv(tls_pcb, tls_recv_cb);
    altcp_err(tls_pcb, tls_err_cb);

    err_t err = altcp_connect(tls_pcb, ipaddr, SERVER_PORT, tls_connected_cb);
    if (err != ERR_OK) {
        printf("altcp_connect virhe: %d\n", err);
        close_connection();
        is_busy = false;
        active_request = REQ_NONE;
        pending_event = NET_EVENT_ERROR;
    }
}

// Yhteinen aloitusrutiini kaikille HTTPS-pyynnöille
static bool start_request(request_type_t type)
{
    if (!network_is_wifi_connected()) {
        printf("Wi-Fi poikki, pyynto ohitetaan\n");
        return false;
    }

    cyw43_arch_lwip_begin();

    if (is_busy) {
        cyw43_arch_lwip_end();
        return false;
    }

    // Varmistetaan TLS-konfiguraatio, vaikka network_init() olisi jäänyt kutsumatta
    if (tls_config == NULL) {
        tls_config = altcp_tls_create_config_client(RENDER_ROOT_CA, sizeof(RENDER_ROOT_CA));
        if (tls_config == NULL) {
            printf("TLS-konfiguraation luonti epaonnistui (tarkista RENDER_ROOT_CA)\n");
            cyw43_arch_lwip_end();
            return false;
        }
    }

    is_busy = true;
    active_request = type;
    active_request_id++;
    request_start_ms = to_ms_since_boot(get_absolute_time());
    response_len = 0;
    response_buffer[0] = '\0';
    pending_event = NET_EVENT_NONE;

    ip_addr_t server_ip;
    void *req_arg = (void *)(uintptr_t)active_request_id;
    err_t err = dns_gethostbyname(SERVER_ADDRESS, &server_ip, render_dns_found_cb, req_arg);

    if (err == ERR_OK) {
        // IP löytyi suoraan DNS-välimuistista
        render_dns_found_cb(SERVER_ADDRESS, &server_ip, req_arg);
    } else if (err != ERR_INPROGRESS) {
        printf("DNS-kutsu epaonnistui: %d\n", err);
        is_busy = false;
        active_request = REQ_NONE;
        cyw43_arch_lwip_end();
        return false;
    }

    cyw43_arch_lwip_end();
    return true;
}

bool network_init(void)
{
    cyw43_arch_lwip_begin();
    if (tls_config == NULL) {
        tls_config = altcp_tls_create_config_client(RENDER_ROOT_CA, sizeof(RENDER_ROOT_CA));
    }
    bool ok = (tls_config != NULL);
    cyw43_arch_lwip_end();

    if (!ok) {
        printf("network_init: TLS-konfiguraation luonti epaonnistui!\n");
    }
    return ok;
}

bool network_is_busy(void)
{
    cyw43_arch_lwip_begin();
    bool busy = is_busy;
    cyw43_arch_lwip_end();
    return busy;
}

bool network_is_wifi_connected(void)
{
    return cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
}

bool network_send_measurement(int temp, int air_humidity, int soil_adc, int soil_percent)
{
    if (network_is_busy()) {
        return false;
    }

    char json_body[256];
    int json_len = snprintf(json_body, sizeof(json_body),
        "{\"token\":\"%s\",\"temp\":%d,\"airHumidity\":%d,"
        "\"soilMoisture_adc\":%d,\"soilMoisture_percent\":%d}",
        API_KEY, temp, air_humidity, soil_adc, soil_percent);

    if (json_len < 0 || json_len >= (int)sizeof(json_body)) {
        printf("JSON-puskuri ylittyi\n");
        return false;
    }

    int len = snprintf(request_buffer, sizeof(request_buffer),
        "POST /api/measurements HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n"
        "\r\n"
        "%s",
        SERVER_ADDRESS, json_len, json_body);

    if (len < 0 || len >= (int)sizeof(request_buffer)) {
        printf("HTTP POST -puskuri ylittyi\n");
        return false;
    }

    request_len = (size_t)len;
    printf("Lahetetaan mittaus: %s\n", json_body);
    return start_request(REQ_MEASUREMENT);
}

bool network_fetch_settings(void)
{
    if (network_is_busy()) {
        return false;
    }

    int len = snprintf(request_buffer, sizeof(request_buffer),
        "GET /api/settings HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Connection: close\r\n"
        "\r\n",
        SERVER_ADDRESS);

    if (len < 0 || len >= (int)sizeof(request_buffer)) {
        printf("HTTP GET -puskuri ylittyi\n");
        return false;
    }

    request_len = (size_t)len;
    printf("Haetaan asetukset backendista...\n");
    return start_request(REQ_SETTINGS);
}

network_event_t network_poll(int *out_threshold)
{
    cyw43_arch_lwip_begin();

    if (is_busy) {
        uint32_t now = to_ms_since_boot(get_absolute_time());
        if ((now - request_start_ms) >= NETWORK_TIMEOUT_MS) {
            printf("Verkkopyynto aikakatkaistiin (%d s)\n", NETWORK_TIMEOUT_MS / 1000);
            if (tls_pcb != NULL) {
                altcp_arg(tls_pcb, NULL);
                altcp_recv(tls_pcb, NULL);
                altcp_err(tls_pcb, NULL);
                altcp_abort(tls_pcb);
                tls_pcb = NULL;
            }
            is_busy = false;
            active_request = REQ_NONE;
            pending_event = NET_EVENT_TIMEOUT;
        }
    }

    network_event_t event = pending_event;
    pending_event = NET_EVENT_NONE;

    if (event == NET_EVENT_SETTINGS_OK && out_threshold != NULL) {
        *out_threshold = fetched_threshold;
    }

    cyw43_arch_lwip_end();
    return event;
}