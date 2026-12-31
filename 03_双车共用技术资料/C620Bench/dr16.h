#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t valid, last_ms, rejected, errors, online;
    int32_t channels[6];
} Dr16State;
extern volatile Dr16State dr16;
void Dr16Init(void);
void Dr16Poll(void);

// Four centered stick channels followed by the two raw switch codes.
static inline bool dr16_decode(const uint8_t data[18], int32_t out[6])
{
    for (unsigned i = 0; i < 4; ++i) {
        unsigned bit = 11*i;
        const uint8_t *p = data + bit/8;
        uint32_t bits = p[0] | (p[1]<<8) | (p[2]<<16);
        out[i] = (int32_t)((bits >> (bit%8)) & 2047) - 1024;
        if (out[i] < -700 || out[i] > 700) return false;
    }
    out[4] = (data[5] >> 4) & 3;
    out[5] = data[5] >> 6;
    return out[4] && out[5];
}
