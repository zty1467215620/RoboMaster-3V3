#include "jog.h"

#define RELEASE_MS 60U
#define PRESS_MS 30U
#define PULSE_MS 120U
#define START_RPM 100
#define STOP_RPM 300
#define JOG_CURRENT_RAW 400U
#define MAX_JOG_ID 4U

bool C620Jog_Step(C620Jog *jog, uint32_t now_ms, bool key_pressed, bool feedback_ok,
                  int16_t rotor_rpm)
{
    const int32_t rpm = rotor_rpm;
    const int32_t speed = rpm < 0 ? -rpm : rpm;
    if (!feedback_ok || speed >= STOP_RPM ||
        (jog->phase != C620_JOG_ACTIVE && speed > START_RPM)) {
        jog->phase = C620_JOG_WAIT_RELEASE;
        return false;
    }

    const uint32_t elapsed = now_ms - jog->since_ms;
    switch (jog->phase) {
        case C620_JOG_WAIT_RELEASE:
            if (!key_pressed) {
                jog->phase = C620_JOG_CONFIRM_RELEASE;
                jog->since_ms = now_ms;
            }
            break;

        case C620_JOG_CONFIRM_RELEASE:
            if (key_pressed) {
                jog->phase = C620_JOG_WAIT_RELEASE;
            } else if (elapsed >= RELEASE_MS) {
                jog->phase = C620_JOG_READY;
            }
            break;

        case C620_JOG_READY:
            if (key_pressed) {
                jog->phase = C620_JOG_CONFIRM_PRESS;
                jog->since_ms = now_ms;
            }
            break;

        case C620_JOG_CONFIRM_PRESS:
            if (!key_pressed) {
                jog->phase = C620_JOG_READY;
            } else if (elapsed >= PRESS_MS) {
                jog->phase = C620_JOG_ACTIVE;
                jog->since_ms = now_ms;
                return true;
            }
            break;

        case C620_JOG_ACTIVE:
            if (key_pressed && elapsed < PULSE_MS) {
                return true;
            }
            jog->phase = C620_JOG_WAIT_RELEASE;
            break;
    }
    return false;
}

uint8_t C620Jog_SelectId(uint32_t seen_ids, uint32_t active_ids)
{
    // An additional ID remains disqualifying until the next power cycle.
    if (seen_ids != active_ids) {
        return 0;
    }
    for (uint8_t id = 1; id <= MAX_JOG_ID; ++id) {
        if (active_ids == (1U << (id - 1))) {
            return id;
        }
    }
    return 0;
}

void C620Jog_Encode(uint8_t id, bool drive, uint8_t data[8])
{
    for (uint32_t n = 0; n < 8; ++n) {
        data[n] = 0;
    }
    if (drive && id >= 1 && id <= MAX_JOG_ID) {
        const uint32_t offset = 2U * (id - 1);
        data[offset] = (uint8_t)(JOG_CURRENT_RAW >> 8);
        data[offset + 1] = (uint8_t)JOG_CURRENT_RAW;
    }
}
