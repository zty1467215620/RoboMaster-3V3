#pragma once
#include <stdint.h>
#include "imu.h"
#define CAP 24
#define MAX_PACKET (56+CAP*18)
typedef struct {
    uint32_t last, count;
    uint16_t id;
    uint8_t bus, len, data[8];
} Slot;
typedef struct {
    Imu imu;
    Slot slots[CAP];
    uint32_t rx[2], lost[2];
    uint16_t sequence;
    uint8_t used, errors;
} Monitor;
void capture(Monitor *, unsigned, unsigned, unsigned, const uint8_t *, uint32_t);
unsigned report(Monitor *, uint32_t, uint8_t *);
