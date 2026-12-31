#pragma once
#include "debug.h"
#include "stm32f4xx_hal.h"
typedef struct {
    Robot robot;
    Debug debug;
    CAN_HandleTypeDef *can[2];
    UART_HandleTypeDef *uart;
    uint8_t reply[REPLY_SIZE], remaining;
    uint32_t uart_errors;
} Monitor;
bool monitor_init(Monitor *, const Profile *, CAN_HandleTypeDef *, CAN_HandleTypeDef *,
                  UART_HandleTypeDef *);
void monitor_poll(Monitor *);
