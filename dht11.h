#ifndef DHT11_H
#define DHT11_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t humidity_integer;
    uint8_t humidity_decimal;
    uint8_t temperature_integer;
    uint8_t temperature_decimal;
} dht11_reading_t;

void start(void);
bool dht11response(void);
bool bitreading(uint8_t *bit);
bool byte_to_bit(uint8_t *value);
void hntcalc(void);
bool dht11_read(dht11_reading_t *reading);

#endif