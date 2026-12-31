#include "feedback.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    C620Feedback feedback = {0};
    const uint8_t frame[] = {0x1F, 0xFF, 0xFF, 0x9C, 0x01, 0x2C, 42, 0};
    const uint8_t bad_angle[] = {0x20, 0x00, 0, 0, 0, 0, 0, 0};
    assert(!C620Feedback_IsFresh(&feedback, 0));
    assert(C620Feedback_Update(&feedback, frame, 30));
    assert(feedback.frame_count == 1);
    assert(feedback.rotor_angle == 8191);
    assert(feedback.rotor_rpm == -100);
    assert(feedback.torque_current_raw == 300);
    assert(feedback.temperature_c == 42);
    assert(!C620Feedback_Update(&feedback, bad_angle, 100));
    assert(feedback.frame_count == 1 && feedback.last_rx_ms == 30);
    assert(C620Feedback_IsFresh(&feedback, 129));
    assert(!C620Feedback_IsFresh(&feedback, 130));

    const uint8_t next_frame[] = {0x00, 0x00, 0x7F, 0xFF, 0x80, 0x00, 23, 0};
    assert(C620Feedback_Update(&feedback, next_frame, UINT32_MAX - 9));
    assert(feedback.frame_count == 2);
    assert(feedback.rotor_rpm == 32767);
    assert(feedback.torque_current_raw == -32768);
    assert(C620Feedback_IsFresh(&feedback, 89));
    assert(!C620Feedback_IsFresh(&feedback, 90));

    feedback.frame_count = UINT32_MAX;
    assert(C620Feedback_Update(&feedback, next_frame, 100));
    assert(C620Feedback_IsFresh(&feedback, 100));
    puts("C620 feedback tests passed");
    return 0;
}
