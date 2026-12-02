#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "pico/cyw43_arch.h"
#include "lwip/netif.h" // Tarvitaan IP-osoitteen lukemiseen
#include "wifi_config.h"
#include "dht11.h"
#include "pico_led.h"
#include "bootsel_button.h"
#include "network.h"

// Määritellään pinnit
#define POWER_PIN 15
#define ADC_PIN 26
#define ADC_CHANNEL 0 // GP26 on ADC-kanava 0
#define LED_PIN 13
#define DHT11_PIN 14

// ADC-oletusarvot:
#define DEFAULT_DRY_ADC 1342.0f
#define DEFAULT_WET_ADC 3200.0f

static bool trigger_fetch = false;
float moisture_threshold = 30.0f;

// Kuiva ja märkä ADC (0 % ja 100 %) 
float dry_adc = DEFAULT_DRY_ADC;
float wet_adc = DEFAULT_WET_ADC;
bool is_custom_calibrated = false;

typedef enum {
    STATE_NORMAL,         // Normaalitoiminta
    STATE_CALIBRATE_INIT, // 5 s painallus siirtää tänne; 10 s resetoi tehdasasetukset
    STATE_CALIBRATE_DRY,  // Odotetaan kuivan mullan kalibrointia
    STATE_CALIBRATE_WET   // Odotetaan märän mullan kalibrointia
} system_state_t;

system_state_t current_state = STATE_NORMAL;

float calculate_moisture(uint16_t adc);

// Mullankosteusanturin lukufunktio
uint16_t read_soil_adc(void) 
{
    gpio_put(POWER_PIN, 1);
    sleep_ms(10);
    uint16_t raw_value = adc_read();
    gpio_put(POWER_PIN, 0);
    return raw_value;
}

int main()
{
    stdio_init_all();
    
    if (cyw43_arch_init())
    {
        printf("Virhe: Wi-Fi-piirin alustus epaonnistui!\n");
        return -1;
    }

    // Määritellään ajastukset toiminnoille
    const uint32_t sensor_wait_time = 2000;   // 2 sekuntia
    const uint32_t calibration_timeout = 30000; // 30 sekuntia
    const uint32_t sensor_sample_count = 300; // 300 * 2 s = 10 minuuttia
    bool first_send = true; 
    const int first_send_dht_target = 1; // Haluttu määrä onnistuneita DHT-lukuja
    const int first_send_max_tries  = 3; // Katto yrityksille (3 * 2 s = 6 s)
    
    bool button_was_pressed = false;
    uint32_t button_press_start_time = 0;
    bool five_sec_triggered = false;
    bool ten_sec_triggered = false;
   
    uint32_t last_sensor_read_time = to_ms_since_boot(get_absolute_time());
    uint32_t last_cal_blink_time = 0;
    uint32_t cal_state_enter_time = 0;

    // DHT11
    dht11_data_t dht;

    // Virransyöttöpinni (GP15)
    gpio_init(POWER_PIN);
    gpio_set_dir(POWER_PIN, GPIO_OUT);
    gpio_put(POWER_PIN, 0); 

    // ADC
    adc_init();
    adc_gpio_init(ADC_PIN);
    adc_select_input(ADC_CHANNEL);

    // Ulkoinen LED (GP13)
    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);
    gpio_put(LED_PIN, 0);

    // Annetaan USB-yhteydelle aikaa aueta ennen tulostelua
    led_play_sequence(SEQ_STARTUP);
    uint32_t wait_start = to_ms_since_boot(get_absolute_time());
    while (to_ms_since_boot(get_absolute_time()) - wait_start < 2000)
    {
        led_sequencer_update(to_ms_since_boot(get_absolute_time()));
        sleep_ms(1);
    }

    printf("DIY Mullan Kosteusmittari (Pico 2W) kaynnistetty!\n");

    // Alustetaan TLS-verkkopino (CA-sertifikaatti)
    network_init();

    bool led_state = false;
    
    printf("Alustetaan Wi-Fi-piiri..\n");
    cyw43_arch_enable_sta_mode();

    printf("Yhdistetaan verkkoon: %s\n", WIFI_SSID);
    if (cyw43_arch_wifi_connect_timeout_ms(WIFI_SSID, WIFI_PASSWORD, CYW43_AUTH_WPA2_MIXED_PSK, 10000))
    {
        printf("Virhe: Verkkoon yhdistaminen epaonnistui.\n");
    }
    else 
    {
    printf("Yhdistetty onnistuneesti!\n");
    led_play_sequence(SEQ_ONLINE);
    printf("IP-osoite: %s\n", ip4addr_ntoa(netif_ip4_addr(netif_default)));
}

    // Haetaan raja-arvo backendista käynnistyksessä
trigger_fetch = true;

    const float hysteresis = 5.0f;

    float temp_sum = 0.0f;
    float humidity_sum = 0.0f;
    float moisture_sum = 0.0f;
    float adc_sum = 0.0f;

    int sample_count = 0;
    int dht_sample_count = 0;

while (1) 
{
    uint32_t now = to_ms_since_boot(get_absolute_time());
    
    // BOOTSEL-painike ja LED-sekvensseri
    bool is_pressed = read_bootsel_button();
    led_set_continuous_long(is_pressed && !five_sec_triggered);
    led_sequencer_update(now);

    bool short_press = false;
    bool long_press = false;
    bool reset_press = false;

    if (is_pressed && !button_was_pressed) 
    {
        button_was_pressed = true;
        button_press_start_time = now;
        five_sec_triggered = false;
        ten_sec_triggered = false;
    }
    else if (is_pressed && button_was_pressed) 
    {
        uint32_t held_time = now - button_press_start_time;

        if (!five_sec_triggered && held_time >= 5000) 
        {
            five_sec_triggered = true;
            long_press = true;
        }  
        if (!ten_sec_triggered && held_time >= 10000) 
        {
            ten_sec_triggered = true;
            reset_press = true;
        }    
    }
    else if (!is_pressed && button_was_pressed) 
    {
        if (!five_sec_triggered && !ten_sec_triggered) 
        {
            short_press = true;
        }
        button_was_pressed = false;
    }

    // TILAKONE
    switch (current_state) 
    {
    case STATE_NORMAL:
        if (long_press) 
        {
            printf("\nSiirrytaan kalibrointitilaan.\n");
            printf("10 sekuntia painiketta pohjassa palautetaan tehdasasetukset.\n");
            current_state = STATE_CALIBRATE_INIT;
            break;
        }
    
        // Valvotaan käynnissä olevaa HTTPS-pyyntöä (90 s timeout + vastaukset)
        int new_threshold = 0;
        network_event_t net_ev = network_poll(&new_threshold);
        if (net_ev == NET_EVENT_MEASUREMENT_OK) 
        {
            printf("Mittaus tallennettu backendiin!\n");
            led_play_sequence(SEQ_BACKEND_OK);
            trigger_fetch = true; // Haetaan tuore raja-arvo mittauksen perään
        } 
        else if (net_ev == NET_EVENT_SETTINGS_OK) 
        {
            moisture_threshold = (float)new_threshold;
            printf("Uusi raja-arvo kayttoon: %.0f %%\n", moisture_threshold);
            led_play_sequence(SEQ_BACKEND_OK);
        }  
        else if (net_ev == NET_EVENT_ERROR || net_ev == NET_EVENT_TIMEOUT) 
        {
            led_play_sequence(SEQ_BACKEND_ERR);
        }
        
        // Käynnistetään asetusten haku, kun verkko on vapaa ja Wi-Fi ylhäällä
        if (trigger_fetch && !network_is_busy() && network_is_wifi_connected())
        {
            if (network_fetch_settings())
            {
                trigger_fetch = false;
            }
        }

        // Antureiden luku 2 s välein
        if (now - last_sensor_read_time >= sensor_wait_time) 
        {
            last_sensor_read_time = now;
        
            if (dht11_read(DHT11_PIN, &dht))
            {
                printf("Lampotila: %d C\n", dht.temperature);
                printf("Ilmankosteus: %d %%\n", dht.humidity);
                temp_sum += dht.temperature;
                humidity_sum += dht.humidity;
                dht_sample_count++;
            }
            else
            {
                printf("DHT11 luku epaonnistui\n");
            }

            const float conversion_factor = 3.3f / (1 << 12);
            uint16_t raw_value = read_soil_adc();
            float moisture = calculate_moisture(raw_value);
  
            moisture_sum += moisture;
            adc_sum += raw_value;
            sample_count++;

            // Ulkoinen LED hystereesillä
            if (!led_state && moisture < moisture_threshold)
            {
                gpio_put(LED_PIN, 1);
                led_state = true;
            }
            if (led_state && moisture > (moisture_threshold + hysteresis))
            {
                gpio_put(LED_PIN, 0);
                led_state = false;
            }

            printf("Mullan kosteus (raaka-arvo): %d, Voltit %.2f V, Suhteellinen kosteus %.2f %%\n",
                    raw_value, raw_value * conversion_factor, moisture);

            // 10 min keskiarvojen lähetys (tai ensimmäinen käynnistyslähetys)
            bool ready_for_first_send = first_send && !network_is_busy() &&
                                (dht_sample_count >= first_send_dht_target ||
                                sample_count >= first_send_max_tries);

            if (sample_count >= sensor_sample_count || ready_for_first_send)
            {
                first_send = false;
                int avg_temp = (dht_sample_count > 0) ? (int)(temp_sum / dht_sample_count + 0.5f) : 0;
                int avg_humidity = (dht_sample_count > 0) ? (int)(humidity_sum / dht_sample_count + 0.5f) : 0;
                int avg_adc = (int)(adc_sum / sample_count + 0.5f);
                int avg_moisture = (int)(moisture_sum / sample_count + 0.5f);
          
                if (!network_is_busy())
                {
                    printf("\nLahetetaan tulosten keskiarvot...\n");
                    if (network_send_measurement(avg_temp, avg_humidity, avg_adc, avg_moisture))
                    {
                        led_play_sequence(SEQ_WIFI_SEND);
                    }
                    else 
                    {
                        led_play_sequence(SEQ_BACKEND_ERR);
                    }
                }
                else
                {
                    printf("Verkko varattu, ohitetaan lahetys...\n");
                }
    
                temp_sum = 0.0f;
                humidity_sum = 0.0f;
                moisture_sum = 0.0f;
                adc_sum = 0.0f;
                sample_count = 0;
                dht_sample_count = 0;
            }  
        }
        break;

        case STATE_CALIBRATE_INIT:
            if (!is_pressed)
            {
                printf("Aseta anturi KUIVAAN ja paina nappia.\n");
                printf("Siirry tallentamatta kuivaa arvoa painamalla 5 sekuntia painiketta.\n");
            
                led_play_sequence(SEQ_DRY);
                last_cal_blink_time = now;
                cal_state_enter_time = now;
                current_state = STATE_CALIBRATE_DRY;
                break;
            }
            else if (now - last_cal_blink_time >= 500 && !reset_press) 
            {
                led_play_sequence(".");
                last_cal_blink_time = now;
            }

            if (reset_press) 
            {
                printf("Tehdasasetukset palautettu!\n");

                is_custom_calibrated = false;
                dry_adc = DEFAULT_DRY_ADC;
                wet_adc = DEFAULT_WET_ADC;
                printf("Kuiva: %.0f Marka: %.0f\n\n", dry_adc, wet_adc);
                led_play_sequence(SEQ_STARTUP);

                sample_count = 0;
                dht_sample_count = 0;
                temp_sum = humidity_sum = moisture_sum = adc_sum = 0.0f;
                last_sensor_read_time = now;
                current_state = STATE_NORMAL;
            }
            break;

        case STATE_CALIBRATE_DRY:
            if (!is_pressed && (now - cal_state_enter_time >= calibration_timeout)) 
            {
                printf("Kalibrointi aikakatkaistiin. Palataan normaaliin tilaan.\n");
                led_play_sequence(SEQ_STARTUP);
                sample_count = 0;
                dht_sample_count = 0;
                temp_sum = humidity_sum = moisture_sum = adc_sum = 0.0f;
                last_sensor_read_time = now;
                current_state = STATE_NORMAL;
                break;
            }
            if (!is_pressed && (now - last_cal_blink_time >= 4000)) 
            {
                led_play_sequence(SEQ_DRY);
                last_cal_blink_time = now;
            }
            
            if (long_press) 
            {
                printf("Arvoa ei tallennettu. Kuiva-arvo on %.0f.\nAseta anturi MARKAAN ja paina nappia.\n", dry_adc);
                printf("Lopeta kalibrointi tallentamatta markaa arvoa painamalla 5 sekuntia painiketta.\n");
                led_play_sequence(SEQ_LOAD);
                cal_state_enter_time = now; 
                last_cal_blink_time = now;
                current_state = STATE_CALIBRATE_WET;
            }
            else if (short_press) 
            {
                dry_adc = (float)read_soil_adc();
                printf("Kuiva arvo tallennettu %.0f!\nAseta anturi MARKAAN ja paina nappia.\n", dry_adc);
                is_custom_calibrated = true;
                led_play_sequence(SEQ_SAVE);
                cal_state_enter_time = now; 
                last_cal_blink_time = now;
                current_state = STATE_CALIBRATE_WET;
            }
            break;

        case STATE_CALIBRATE_WET:
            if (!is_pressed && (now - cal_state_enter_time >= calibration_timeout)) 
            {
                printf("Kalibrointi aikakatkaistiin. Palataan normaaliin tilaan.\n");
                led_play_sequence(SEQ_STARTUP);
                sample_count = 0;
                dht_sample_count = 0;
                temp_sum = humidity_sum = moisture_sum = adc_sum = 0.0f;
                last_sensor_read_time = now;
                current_state = STATE_NORMAL;
                break;
            }
            if (!is_pressed && (now - last_cal_blink_time >= 4000)) 
            {  
                led_play_sequence(SEQ_WET);
                last_cal_blink_time = now;
            }

            if (long_press || short_press) 
            {
                if (long_press) 
                {
                    printf("Arvoa ei tallennettu. Marka-arvo on %.0f.\n", wet_adc);
                    led_play_sequence(SEQ_LOAD);
            }
            else if (short_press) 
            {
                wet_adc = (float)read_soil_adc();
                printf("Marka arvo tallennettu %.0f!\n", wet_adc);
                is_custom_calibrated = true;
                led_play_sequence(SEQ_SAVE);    
                }
                printf("Palataan takaisin normaaliin tilaan.\n\n");
    
                sample_count = 0;
                dht_sample_count = 0;
                temp_sum = humidity_sum = moisture_sum = adc_sum = 0.0f;
                last_sensor_read_time = now;
                current_state = STATE_NORMAL;
            }
            break;
        }

        sleep_ms(1);
    }
}

float regression(float x)
{
    return 0.0000909081f * x * x - 0.244061f * x + 177.237f;
}

float calculate_moisture(uint16_t adc)
{
    if (adc <= dry_adc)
        return 0.0f;
    if (adc >= wet_adc)
        return 100.0f;
    if (wet_adc <= dry_adc) 
        return 0.0f;

    float moisture;
    if (is_custom_calibrated) 
    {
        moisture = ((float)adc - dry_adc) / (wet_adc - dry_adc) * 100.0f;
    } 
    else
    {
    moisture = (regression(adc) - regression(dry_adc)) / (regression(wet_adc) - regression(dry_adc)) * 100.0f;
    }
    
    if (moisture < 0.0f) return 0.0f;
    if (moisture > 100.0f) return 100.0f;

    return moisture;
}