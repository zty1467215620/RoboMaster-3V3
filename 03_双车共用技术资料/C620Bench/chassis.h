#pragma once
#include "dr16.h"
#include "remote.h"

typedef struct {
    uint32_t samples;
    int32_t lateral_sum, yaw_sum;
    int32_t target_sum[4], rpm_sum[4];
    uint32_t limited[4];
} StraightRun;

typedef struct {
    C620Remote motor;
    bool centered, ready;
    uint32_t centered_since;
    StraightRun forward, reverse, pending;
    int32_t run_direction;
    uint32_t run_ticks;
} Chassis;

void ChassisStep(Chassis *c, const volatile Dr16State *rc, uint32_t now,
                 bool healthy, const int16_t rpm[4], int16_t current[4]);
