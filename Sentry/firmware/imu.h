#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    uint32_t stamp,samples,due;
    uint16_t errors;
    uint8_t stage,valid,raw[12];
} Imu;
void imu_bus_init(void);
bool imu_io(unsigned gyro,uint8_t address,uint8_t *data,unsigned size,bool read);
void imu_step(Imu *imu,uint32_t now);
