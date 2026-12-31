#include "feedback.h"

static int16_t ReadSignedBigEndian(const uint8_t data[2])
{
    const uint16_t value = (uint16_t)((uint16_t)data[0] << 8 | data[1]);
    return value <= INT16_MAX ? (int16_t)value : (int16_t)((int32_t)value - 65536);
}

bool C620Feedback_Update(volatile C620Feedback *feedback, const uint8_t data[8], uint32_t now_ms)
{
    const uint16_t angle = (uint16_t)((uint16_t)data[0] << 8 | data[1]);
    if (angle > 8191) {
        return false;
    }

    feedback->rotor_angle = angle;
    feedback->rotor_rpm = ReadSignedBigEndian(&data[2]);
    feedback->torque_current_raw = ReadSignedBigEndian(&data[4]);
    feedback->temperature_c = data[6];
    feedback->last_rx_ms = now_ms;

    // Keep zero reserved for IDs that have never reported.
    if (feedback->frame_count < UINT32_MAX) {
        ++feedback->frame_count;
    }
    return true;
}

bool C620Feedback_IsFresh(const volatile C620Feedback *feedback, uint32_t now_ms)
{
    return feedback->frame_count != 0 && (uint32_t)(now_ms - feedback->last_rx_ms) < 100;
}
