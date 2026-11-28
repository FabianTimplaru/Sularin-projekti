#include "dht11.h"
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include <stdint.h>

static bool wait_for_level(uint gpio, bool expected_level, uint32_t timeout_us)
{
    while (gpio_get(gpio) != expected_level)
    {
        if (timeout_us == 0)
        {
            return false;
        }
        timeout_us--;
        sleep_us(1);
    }
    return true;
}

bool dht11_read(uint gpio, dht11_data_t *data)
{
    // Lähetetään DHT11:lle aloitussignaali
    gpio_init(gpio);
    gpio_pull_up(gpio);
    gpio_set_dir(gpio, GPIO_OUT);

    gpio_put(gpio, 0);
    sleep_ms(20);

    gpio_put(gpio, 1);
    sleep_us(30);

    gpio_set_dir(gpio, GPIO_IN);

    // Odotetaan DHT11:n vastauskättely (LOW -> HIGH -> LOW)
    if (!wait_for_level(gpio, false, 100)) return false;
    if (!wait_for_level(gpio, true, 100))  return false;
    if (!wait_for_level(gpio, false, 100)) return false;

   uint8_t bits[5] = {0};

    for (int i = 0; i < 40; i++)
    {
        // Odota bitin alku-LOW:n päättymistä (nouseva reuna)
        if (!wait_for_level(gpio, true, 100))
        {
            return false;
        }

        // Mittaa HIGH-pulssin pituus
        uint32_t pulse_length = 0;
        while (gpio_get(gpio) == 1)
        {
            pulse_length++;
            sleep_us(1);
            if (pulse_length > 100)
            {
                return false;
            }
        }

        // Pitkä HIGH (~70 us) = 1, lyhyt HIGH (~26-28 us) = 0

        if (pulse_length > 40)
        {
            bits[i / 8] |= (1 << (7 - (i % 8)));
        }
    }
    
    // 1. Tarkistussumman varmistus (8-bittinen summa)
    uint8_t checksum = (uint8_t)(bits[0] + bits[1] + bits[2] + bits[3]);
    if (checksum != bits[4])
    {
        return false;
    }

    // 2. Järkiperäisyystarkistus (estää 0+0+0+0 == 0 -haamuluvun ja virheelliset arvot)
    if ((bits[0] == 0 && bits[2] == 0) || bits[0] > 100 || bits[2] > 50)
    {
        return false;
    }

    data->humidity = bits[0];
    data->temperature = bits[2];

    return true;
}