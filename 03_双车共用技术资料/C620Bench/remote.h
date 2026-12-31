#ifndef C620_BENCH_REMOTE_H
#define C620_BENCH_REMOTE_H

#include <stdbool.h>
#include <stdint.h>

#define M2006_CURRENT_LIMIT 500
#define C620_REMOTE_STATUS_SIZE 33U

typedef struct {
    uint32_t value;
    uint32_t issued_ms;
} C620RemoteOffer;

typedef struct {
    uint16_t kp, ki, kd;
    uint8_t filter_ms, ramp_ticks;
} MotorGains;

typedef struct {
    MotorGains gains[4];
    int32_t filtered[4], reference[4];
    bool armed;
    uint8_t received;
    uint8_t reason;
    uint8_t frame[17];
    uint16_t commands_received;
    uint32_t last_command_ms;
    uint32_t arm_ack;
    C620RemoteOffer current_offer;
    C620RemoteOffer previous_offer;
    int16_t target[4];
    int32_t integral[4];
} C620Remote;

void C620Remote_Gains(const C620Remote *remote, uint8_t data[40]);
uint16_t C620Remote_Crc(const uint8_t *data, unsigned length);
void C620Remote_Disarm(C620Remote *remote);
void C620Remote_Offer(C620Remote *remote, uint32_t value, uint32_t now);
void C620Remote_Byte(C620Remote *remote, uint8_t byte, uint32_t now, bool healthy,
                     const int16_t rpm[4]);
void C620Remote_Tick(C620Remote *remote, uint32_t now, bool healthy,
                     const int16_t rpm[4], int16_t current[4]);
void C620Remote_Can(const int16_t current[4], uint8_t data[8]);
void C620Remote_Status(const C620Remote *remote, uint8_t online, bool healthy,
                       const int16_t rpm[4], uint8_t data[C620_REMOTE_STATUS_SIZE]);

#endif
