#include "remote.h"

#include <string.h>

enum {
    REMOTE_ARM = 1,
    REMOTE_SET_SPEED = 2,
    REMOTE_DISARM = 3,
    COMMAND_TIMEOUT_MS = 150,
    OFFER_TIMEOUT_MS = 100,
    ARM_MAX_RPM = 100,
    TARGET_MAX_RPM = 300,
#ifdef M2006_CHASSIS
    STOP_RPM = 4500,
    MAX_CURRENT = M2006_CURRENT_LIMIT, // C610 command units, 0.5 A bench limit
#else
    STOP_RPM = 600,
    MAX_CURRENT = 1200,
#endif
    GAIN_OPCODE = 16,
};

uint16_t C620Remote_Crc(const uint8_t *data, unsigned length)
{
    uint16_t crc = 0xffff;
    while (length-- != 0) {
        crc ^= (uint16_t)*data++ << 8;
        for (unsigned bit = 0; bit < 8; ++bit) {
            const bool high = (crc & 0x8000) != 0;
            crc = (uint16_t)(crc << 1);
            if (high) crc ^= 0x1021;
        }
    }
    return crc;
}

static int32_t clamp(int32_t value, int32_t limit)
{
    if (value > limit) return limit;
    if (value < -limit) return -limit;
    return value;
}

static bool speeds_within(const int16_t rpm[4], int16_t limit)
{
    for (unsigned i = 0; i < 4; ++i) {
        if (rpm[i] > limit || rpm[i] < -limit) return false;
    }
    return true;
}

void C620Remote_Disarm(C620Remote *remote)
{
    memset(remote->reference, 0, sizeof(remote->reference));
    memset(remote->filtered, 0, sizeof(remote->filtered));
    remote->armed = false;
    remote->received = 0;
    remote->arm_ack = 0;
    remote->current_offer.value = 0;
    remote->previous_offer.value = 0;
    memset(remote->target, 0, sizeof(remote->target));
    memset(remote->integral, 0, sizeof(remote->integral));
}

void C620Remote_Offer(C620Remote *remote, uint32_t value, uint32_t now)
{
    remote->previous_offer = remote->current_offer;
    remote->current_offer = (C620RemoteOffer){.value = value, .issued_ms = now};
}

static bool consume_offer(C620Remote *remote, uint32_t value, uint32_t now)
{
    if (value == 0) return false;
    C620RemoteOffer *offer = value == remote->current_offer.value ?
        &remote->current_offer : &remote->previous_offer;
    if (offer->value != value || now - offer->issued_ms >= OFFER_TIMEOUT_MS) return false;
    offer->value = 0;
    if (offer == &remote->current_offer) remote->previous_offer.value = 0;
    return true;
}

static void expire(C620Remote *remote, uint32_t now, bool healthy, const int16_t rpm[4])
{
    if (remote->armed &&
        (!healthy || now - remote->last_command_ms >= COMMAND_TIMEOUT_MS ||
         !speeds_within(rpm, STOP_RPM - 1))) {
        remote->reason = !healthy ? 2 : !speeds_within(rpm, STOP_RPM - 1) ? 3 : 4;
        C620Remote_Disarm(remote);
    }
}

static void apply_command(C620Remote *remote, uint32_t now, bool healthy, const int16_t rpm[4])
{
    const uint8_t opcode = remote->frame[2];
    if (opcode == REMOTE_DISARM) {
        if (remote->armed) remote->reason = 1;
        C620Remote_Disarm(remote);
        return;
    }
    const uint32_t offer = (uint32_t)remote->frame[11] | (uint32_t)remote->frame[12] << 8 |
                           (uint32_t)remote->frame[13] << 16 | (uint32_t)remote->frame[14] << 24;
    if (!consume_offer(remote, offer, now)) return;
    if (opcode >= GAIN_OPCODE && opcode < GAIN_OPCODE + 4) {
        if (remote->armed || !speeds_within(rpm, 10)) return;
        const uint8_t *p = remote->frame + 3;
        MotorGains g = {p[0] | p[1]<<8, p[2] | p[3]<<8, p[4] | p[5]<<8, p[6], p[7]};
        if (g.kp >= 10 && g.kp <= 1000 && g.ki <= 3200 && g.kd <= 500 &&
            g.filter_ms <= 100 && g.ramp_ticks <= 200) {
            remote->gains[opcode-GAIN_OPCODE] = g;
        }
        return;
    }
    if (opcode == REMOTE_ARM && !remote->armed && healthy && speeds_within(rpm, ARM_MAX_RPM)) {
        for (unsigned i = 3; i < 11; ++i) {
            if (remote->frame[i] != 0) return;
        }
        remote->reason = 0;
        remote->armed = true;
        remote->arm_ack = offer;
        remote->last_command_ms = now;
    }
    if (opcode == REMOTE_SET_SPEED && remote->armed) {
        for (unsigned i = 0; i < 4; ++i) {
            const unsigned offset = 3 + 2 * i;
            const uint16_t raw = remote->frame[offset] | (uint16_t)remote->frame[offset + 1] << 8;
            const int32_t rpm_target = raw < 0x8000 ? raw : (int32_t)raw - 0x10000;
            const int16_t limited = (int16_t)clamp(rpm_target, TARGET_MAX_RPM);
            if (limited == 0 || (limited < 0) != (remote->target[i] < 0)) remote->integral[i] = 0;
            remote->target[i] = limited;
        }
        remote->last_command_ms = now;
    }
}

void C620Remote_Byte(C620Remote *remote, uint8_t byte, uint32_t now, bool healthy,
                     const int16_t rpm[4])
{
    expire(remote, now, healthy, rpm);
    if (remote->received < 2) {
        if (remote->received == 1 && byte == 0x20) {
            remote->frame[remote->received++] = byte;
        } else {
            remote->received = byte == 0xc6;
            remote->frame[0] = byte;
        }
        return;
    }
    remote->frame[remote->received++] = byte;
    if (remote->received == sizeof(remote->frame)) {
        const unsigned crc_index = sizeof(remote->frame) - 2;
        const uint16_t expected = remote->frame[crc_index] | (uint16_t)remote->frame[crc_index + 1] << 8;
        remote->received = 0;
        if (C620Remote_Crc(remote->frame, crc_index) == expected) {
            ++remote->commands_received;
            apply_command(remote, now, healthy, rpm);
        } else {
            // Preserve an overlapping header if one byte was lost or inserted.
            const unsigned last = sizeof(remote->frame) - 1;
            unsigned start = 1;
            while (start < last && (remote->frame[start] != 0xc6 || remote->frame[start + 1] != 0x20)) {
                ++start;
            }
            if (start < last || remote->frame[last] == 0xc6) {
                remote->received = (uint8_t)(sizeof(remote->frame) - start);
                memmove(remote->frame, remote->frame + start, remote->received);
            }
        }
    }
}

static MotorGains gains_for(const C620Remote *remote, unsigned i)
{
    if (remote->gains[i].kp) return remote->gains[i];
#ifdef M2006_CHASSIS
    // 300 rpm per 20 control ticks: 0 to 1800 rpm in 600 ms.
    return (MotorGains){200, 320, 0, 0, 20};
#else
    return (MotorGains){600, 1000, 0, 0, 0};
#endif
}

void C620Remote_Tick(C620Remote *remote, uint32_t now, bool healthy,
                     const int16_t rpm[4], int16_t current[4])
{
    expire(remote, now, healthy, rpm);
    for (unsigned i = 0; i < 4; ++i) {
        current[i] = 0;
        if (remote->target[i] == 0) {
            remote->reference[i] = 0;
            remote->filtered[i] = rpm[i]*256;
            continue;
        }

        const MotorGains g = gains_for(remote, i);
        // Filter and slew states use 1/256 rpm. Derivative acts on measurement.
        const int32_t change = (rpm[i]*256 - remote->filtered[i])*5 / (5 + g.filter_ms);
        remote->filtered[i] += change;
        const int32_t step = g.ramp_ticks ? 300*256 / g.ramp_ticks : 600*256;
        remote->reference[i] += clamp(remote->target[i]*256 - remote->reference[i], step);
        const int32_t error = (remote->reference[i] - remote->filtered[i])/256;
        const int32_t pd = (error*g.kp - change*g.kd/256)/100;
        const int32_t integral = clamp(remote->integral[i] + error*g.ki, MAX_CURRENT*32000);
        const int32_t candidate = pd + integral/32000;
        if (candidate == clamp(candidate, MAX_CURRENT) || (candidate > 0) != (error > 0)) {
            remote->integral[i] = integral;
        }
        current[i] = (int16_t)clamp(pd + remote->integral[i]/32000, MAX_CURRENT);
    }
}

void C620Remote_Can(const int16_t current[4], uint8_t data[8])
{
    for (unsigned i = 0; i < 4; ++i) {
        const uint16_t value = (uint16_t)current[i];
        data[2 * i] = (uint8_t)(value >> 8);
        data[2 * i + 1] = (uint8_t)value;
    }
}

static void put_le(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
}

void C620Remote_Gains(const C620Remote *remote, uint8_t data[40])
{
    data[0] = 0xc6;
    data[1] = 0x23;
    put_le(data+2, (uint16_t)remote->current_offer.value);
    put_le(data+4, (uint16_t)(remote->current_offer.value >> 16));
    for (unsigned i = 0; i < 4; ++i) {
        MotorGains g = gains_for(remote, i);
        uint8_t *p = data + 6 + 8*i;
        put_le(p, g.kp);
        put_le(p+2, g.ki);
        put_le(p+4, g.kd);
        p[6] = g.filter_ms;
        p[7] = g.ramp_ticks;
    }
    put_le(data+38, C620Remote_Crc(data, 38));
}

void C620Remote_Status(const C620Remote *remote, uint8_t online, bool healthy,
                       const int16_t rpm[4], uint8_t data[C620_REMOTE_STATUS_SIZE])
{
    data[0] = 0xc6;
    data[1] = 0x21;
    data[2] = remote->armed;
    data[3] = online;
    data[4] = healthy && speeds_within(rpm, ARM_MAX_RPM);
    for (unsigned i = 0; i < 4; ++i) {
        put_le(&data[5 + 2 * i], (uint16_t)remote->target[i]);
        put_le(&data[13 + 2 * i], (uint16_t)rpm[i]);
    }
    put_le(&data[21], remote->commands_received);
    put_le(&data[23], (uint16_t)remote->current_offer.value);
    put_le(&data[25], (uint16_t)(remote->current_offer.value >> 16));
    put_le(&data[27], (uint16_t)remote->arm_ack);
    put_le(&data[29], (uint16_t)(remote->arm_ack >> 16));
    put_le(&data[31], C620Remote_Crc(data, 31));
}
