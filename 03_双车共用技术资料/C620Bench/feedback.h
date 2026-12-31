#ifndef C620_BENCH_FEEDBACK_H
#define C620_BENCH_FEEDBACK_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t frame_count;
    uint32_t last_rx_ms;
    uint16_t rotor_angle;
    int16_t rotor_rpm;
    int16_t torque_current_raw;
    uint8_t temperature_c;
} C620Feedback;

// The caller checks the CAN frame format and provides an eight-byte payload.
bool C620Feedback_Update(volatile C620Feedback *feedback, const uint8_t data[8], uint32_t now_ms);
bool C620Feedback_IsFresh(const volatile C620Feedback *feedback, uint32_t now_ms);

#endif
