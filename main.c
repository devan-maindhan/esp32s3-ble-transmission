#include <stdio.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ble_sensor.h"
#include "dht11.h"

void app_main(void)
{
    printf("DHT11 + BLE starting...\n");
    ESP_ERROR_CHECK(ble_sensor_init());

    while (1) {
        dht11_reading_t reading;

        if (dht11_read(&reading)) {
            printf("Temperature: %u.%u C, Humidity: %u.%u %%\n",
                   reading.temperature_integer, reading.temperature_decimal,
                   reading.humidity_integer, reading.humidity_decimal);
            ble_sensor_update(&reading);
        } else {
            printf("DHT11 read failed; skipping BLE update\n");
        }

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}
