#ifndef C620_BENCH_JOG_H
#define C620_BENCH_JOG_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    C620_JOG_WAIT_RELEASE,
    C620_JOG_CONFIRM_RELEASE,
    C620_JOG_READY,
    C620_JOG_CONFIRM_PRESS,
    C620_JOG_ACTIVE,
} C620JogPhase;

typedef struct {
    C620JogPhase phase;
    uint32_t since_ms;
} C620Jog;

bool C620Jog_Step(C620Jog *jog, uint32_t now_ms, bool key_pressed, bool feedback_ok,
                  int16_t rotor_rpm);
uint8_t C620Jog_SelectId(uint32_t seen_ids, uint32_t active_ids);
void C620Jog_Encode(uint8_t id, bool drive, uint8_t data[8]);

#endif
