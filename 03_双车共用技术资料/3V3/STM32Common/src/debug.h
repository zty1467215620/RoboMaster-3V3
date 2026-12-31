#pragma once
#include "robot.h"
#define REPLY_SIZE 40
typedef struct {
    uint8_t buf[6], used;
    uint32_t bad, at;
} Debug;
uint16_t crc16(const uint8_t *, unsigned);
bool debug_byte(Debug *, const Robot *, uint32_t, uint8_t, uint8_t[REPLY_SIZE]);
