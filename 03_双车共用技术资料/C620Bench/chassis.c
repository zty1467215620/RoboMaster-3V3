#include "chassis.h"
#include <stdlib.h>

enum { UP = 1, DOWN = 2, MIDDLE = 3, DEAD_ZONE = 25 };

static int axis(int value)
{
    int magnitude = abs(value);
    if (magnitude <= DEAD_ZONE) return 0;
    if (magnitude > 660) magnitude = 660;
    return (value < 0 ? -1 : 1) * (magnitude - DEAD_ZONE);
}

static void mix(C620Remote *motor, const volatile int32_t *ch)
{
    // Motor IDs 1..4: front left, front right, rear left, rear right.
    static const int direction[4] = {1, -1, 1, -1};
    int forward = axis(ch[3]), left = -axis(ch[2]), yaw = -axis(ch[0]);
    // At full forward travel allow 50 extra counts of lateral stick error.
    // Rescale the rest of the travel so full diagonals are still available.
    const int span = 660 - DEAD_ZONE;
    int margin = abs(forward) * 50 / span;
    if (abs(left) <= margin) {
        left = 0;
    } else {
        left = (left - (left > 0 ? margin : -margin)) * span / (span - margin);
    }
    int limit = ch[4] == UP ? 600 : ch[4] == MIDDLE ? 1200 : 3600;
    if (ch[4] == DOWN) {
        // Keep full-stick rotation at the previous 1800 rpm in high gear.
        forward *= 2;
        left *= 2;
    }
    int wheels[4] = {forward-left-yaw, forward+left+yaw,
                     forward+left-yaw, forward-left+yaw};
    int peak = ch[4] == DOWN ? 2*span : span;
    for (unsigned i=0; i<4; ++i)
        if (abs(wheels[i]) > peak) peak = abs(wheels[i]);
    for (unsigned i=0; i<4; ++i) {
        int target = direction[i] * wheels[i] * limit / peak;
        if (!target || target*motor->target[i] < 0) motor->integral[i] = 0;
        motor->target[i] = (int16_t)target;
    }
}

// Retain the latest run in each direction for SWD inspection after the driver stops.
static void record_straight(Chassis *c, const volatile int32_t *ch, const int16_t rpm[4],
                            const int16_t current[4])
{
    StraightRun *run = &c->pending;
    const C620Remote *motor = &c->motor;
    if (!motor->armed || ch[4] != DOWN || abs(ch[3]) < 620 ||
        abs(ch[2]) > 120 || abs(ch[0]) > 80) {
        c->run_direction = 0;
        return;
    }
    int direction = ch[3] > 0 ? 1 : -1;
    if (direction != c->run_direction) {
        c->run_direction = direction;
        c->run_ticks = 0;
        *run = (StraightRun){0};
    }
    // Skip the first 1.3 s of acceleration, then average up to 5 s.
    if (c->run_ticks < 260) {
        ++c->run_ticks;
        return;
    }
    if (run->samples >= 1000) return;
    // A direct reversal can take longer than a start from rest.
    for (unsigned i=0; i<4; ++i)
        if (abs(motor->reference[i]/256 - motor->target[i]) > 60) return;
    ++run->samples;
    run->lateral_sum += ch[2];
    run->yaw_sum += ch[0];
    for (unsigned i=0; i<4; ++i) {
        run->target_sum[i] += motor->target[i];
        run->rpm_sum[i] += rpm[i];
        if (abs(current[i]) >= M2006_CURRENT_LIMIT) ++run->limited[i];
    }
    // Preserve the previous result until 250 ms of usable samples exist.
    if (run->samples >= 50)
        *(direction > 0 ? &c->forward : &c->reverse) = *run;
}

void ChassisStep(Chassis *c, const volatile Dr16State *rc, uint32_t now,
                 bool healthy, const int16_t rpm[4], int16_t current[4])
{
    C620Remote *motor = &c->motor;
    const volatile int32_t *ch = rc->channels;
    bool safe = healthy && rc->online && now-rc->last_ms < 100 &&
                ch[4] >= UP && ch[4] <= MIDDLE;
    bool neutral = true;
    for (unsigned i=0; i<4; ++i)
        if (axis(ch[i]) || abs(rpm[i]) > 10) neutral = false;

    if (!safe || ch[5] != MIDDLE) {
        C620Remote_Disarm(motor);
        if (safe && ch[5] == UP && neutral) {
            if (!c->centered) c->centered_since = now;
            c->centered = true;
            c->ready = now-c->centered_since >= 300;
        } else {
            c->ready = c->centered = false;
        }
    } else {
        if (c->ready && neutral) motor->armed = true;
        c->ready = c->centered = false;
        if (motor->armed) {
            motor->last_command_ms = rc->last_ms;
            mix(motor, ch);
        }
    }
    C620Remote_Tick(motor, now, healthy, rpm, current);
    record_straight(c, ch, rpm, current);
}
