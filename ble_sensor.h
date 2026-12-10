#ifndef BLE_SENSOR_H
#define BLE_SENSOR_H

#include "esp_err.h"
#include "dht11.h"

esp_err_t ble_sensor_init(void);
void ble_sensor_update(const dht11_reading_t *reading);

#endif
