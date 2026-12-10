#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "dht11.h"

#define DHT11_GPIO GPIO_NUM_4

void start(void)
{
    gpio_set_direction(DHT11_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(DHT11_GPIO, 0);
    vTaskDelay(pdMS_TO_TICKS(20));

    gpio_set_level(DHT11_GPIO, 1);
    esp_rom_delay_us(30);

    gpio_set_direction(DHT11_GPIO, GPIO_MODE_INPUT);
    gpio_set_pull_mode(DHT11_GPIO, GPIO_PULLUP_ONLY);
}

bool dht11response(void)
{
    gpio_set_direction(DHT11_GPIO, GPIO_MODE_INPUT);
    gpio_set_pull_mode(DHT11_GPIO, GPIO_PULLUP_ONLY);

    int elapsed = 0;

    /* Wait for the sensor to pull the line low. */
    while (gpio_get_level(DHT11_GPIO) == 1) {
        esp_rom_delay_us(1);
        if (++elapsed > 100) {
            printf("DHT11 response timeout waiting for low\n");
            return false;
        }
    }

    /* Wait for the sensor's low response pulse to finish. */
    elapsed = 0;
    while (gpio_get_level(DHT11_GPIO) == 0) {
        esp_rom_delay_us(1);
        if (++elapsed > 100) {
            printf("DHT11 response timeout during low pulse\n");
            return false;
        }
    }

    /* Wait for the sensor's high response pulse to finish. */
    elapsed = 0;
    while (gpio_get_level(DHT11_GPIO) == 1) {
        esp_rom_delay_us(1);
        if (++elapsed > 100) {
            printf("DHT11 response timeout during high pulse\n");
            return false;
        }
    }

    return true;
}

bool bitreading(uint8_t *bit)
{
    if (bit == NULL) {
        return false;
    }

    int elapsed = 0;

    /* Each data bit starts with a low pulse. */
    while (gpio_get_level(DHT11_GPIO) == 0) {
        esp_rom_delay_us(1);
        if (++elapsed > 80) {
            return false;
        }
    }

    /* Measure the following high pulse: short means 0, long means 1. */
    elapsed = 0;
    while (gpio_get_level(DHT11_GPIO) == 1) {
        esp_rom_delay_us(1);
        if (++elapsed > 100) {
            return false;
        }
    }

    *bit = (elapsed >= 40) ? 1 : 0;
    return true;
}

bool byte_to_bit(uint8_t *value)
{
    if (value == NULL) {
        return false;
    }

    uint8_t result = 0;

    for (int i = 0; i < 8; i++) {
        uint8_t bit;

        if (!bitreading(&bit)) {
            return false;
        }

        result = (uint8_t)((result << 1) | bit);
    }

    *value = result;
    return true;
}

/*
 * Reads and prints a frame after start() and dht11response() have
 * already been called.
 */
void hntcalc(void)
{
    uint8_t data[5] = {0};

    for (int i = 0; i < 5; i++) {
        if (!byte_to_bit(&data[i])) {
            printf("DHT11 bit read failed\n");
            return;
        }
    }

    uint8_t checksum =
        (uint8_t)(data[0] + data[1] + data[2] + data[3]);

    printf("Received checksum: %u; calculated checksum: %u\n",
           data[4], checksum);
    printf("Humidity: %u.%u\n", data[0], data[1]);
    printf("Temperature: %u.%u\n", data[2], data[3]);
}

bool dht11_read(dht11_reading_t *reading)
{
    if (reading == NULL) {
        return false;
    }

    uint8_t data[5] = {0};

    start();

    if (!dht11response()) {
        return false;
    }

    for (int i = 0; i < 5; i++) {
        if (!byte_to_bit(&data[i])) {
            return false;
        }
    }

    uint8_t checksum =
        (uint8_t)(data[0] + data[1] + data[2] + data[3]);

    if (checksum != data[4]) {
        printf("DHT11 checksum mismatch: received %u, calculated %u\n",
               data[4], checksum);
        return false;
    }

    reading->humidity_integer = data[0];
    reading->humidity_decimal = data[1];
    reading->temperature_integer = data[2];
    reading->temperature_decimal = data[3];

    return true;
}