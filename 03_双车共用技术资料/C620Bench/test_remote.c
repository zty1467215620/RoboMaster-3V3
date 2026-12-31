#include "remote.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static const int16_t stopped[4] = {0};

static void send_command(C620Remote *remote, uint8_t opcode, const int16_t target[4],
                         bool healthy, uint32_t now, bool corrupt, uint32_t offer)
{
    uint8_t frame[17] = {0xc6, 0x20, opcode};
    for (unsigned i = 0; i < 4; ++i) {
        uint16_t speed = (uint16_t)target[i];
        frame[3 + 2 * i] = speed & 0xff;
        frame[4 + 2 * i] = speed >> 8;
    }
    for (unsigned i = 0; i < 4; ++i) frame[11 + i] = (uint8_t)(offer >> (8 * i));
    // Independent reference for CRC-16/CCITT-FALSE.
    uint16_t crc = 0xffff;
    for (unsigned i = 0; i < 15; ++i) {
        for (unsigned bit = 0x80; bit; bit >>= 1) {
            bool feedback = ((crc & 0x8000) != 0) != ((frame[i] & bit) != 0);
            crc = (uint16_t)(crc << 1);
            if (feedback) crc ^= 0x1021;
        }
    }
    frame[15] = (crc & 0xff) ^ corrupt;
    frame[16] = crc >> 8;
    for (unsigned i = 0; i < sizeof(frame); ++i) {
        C620Remote_Byte(remote, frame[i], now, healthy, stopped);
    }
}

static void command(C620Remote *remote, uint8_t opcode, const int16_t target[4],
                    bool healthy, uint32_t now, bool corrupt)
{
    const uint32_t offer = now + 0x100;
    C620Remote_Offer(remote, offer, now);
    send_command(remote, opcode, target, healthy, now, corrupt, offer);
}

static void assert_zero(const int16_t current[4])
{
    assert(memcmp(current, stopped, sizeof(stopped)) == 0);
}

int main(void)
{
    C620Remote remote = {0};
    int16_t current[4];
    C620Remote trial = {0};
    const int16_t gains[4] = {300, 500, 0, 0};
    command(&trial, 16, gains, true, 1, false);
    assert(trial.gains[0].kp == 300);
    command(&trial, 1, stopped, true, 2, false);
    command(&trial, 17, gains, true, 3, false);
    assert(trial.gains[1].kp == 0);
    const int16_t pair[4] = {100,100,0,0};
    command(&trial, 2, pair, true, 4, false);
    C620Remote_Tick(&trial, 5, true, stopped, current);
    assert(current[0] == 301 && current[1] == 603);
    command(&trial, 3, stopped, true, 6, false);
    assert(trial.gains[0].kp == 300);
    const int16_t invalid[4] = {1001, 500, 0, 0};
    command(&trial, 16, invalid, true, 7, false);
    assert(trial.gains[0].kp == 300);
    const int16_t ramped[4] = {300, 0, 0, 20*256+5};
    command(&trial, 16, ramped, true, 8, false);
    uint8_t reply[40];
    C620Remote_Gains(&trial, reply);
    assert(reply[1] == 0x23 && reply[12] == 5 && reply[13] == 20);
    assert(C620Remote_Crc(reply, 38) == (reply[38] | reply[39]<<8));
    command(&trial, 1, stopped, true, 9, false);
    command(&trial, 2, pair, true, 10, false);
    C620Remote_Tick(&trial, 15, true, stopped, current);
    assert(current[0] == 45);
    C620Remote_Tick(&trial, 20, true, pair, current);
    assert(current[0] == -60);
    command(&trial, 2, stopped, true, 21, false);
    C620Remote_Tick(&trial, 25, true, pair, current);
    assert_zero(current);
    const int16_t requested[4] = {INT16_MAX, -200, 0, 100};
    const int16_t measured[4] = {-599, 500, 0, 0};
    const int16_t excessive[4] = {0, 0, INT16_MIN, 0};

    command(&remote, 2, requested, true, 5, false);
    C620Remote_Tick(&remote, 5, true, stopped, current);
    assert_zero(current);
    command(&remote, 1, stopped, false, 10, false);
    assert(!remote.armed);
    command(&remote, 1, stopped, true, 15, true);
    assert(!remote.armed);
    command(&remote, 1, stopped, true, 20, false);
    assert(remote.armed);
    command(&remote, 2, requested, true, 25, false);
    C620Remote_Tick(&remote, 25, true, measured, current);
    assert(remote.target[0] == 300 && remote.target[1] == -200);
    assert(current[0] == 1200 && current[1] == -1200 && current[2] == 0);
    assert(current[3] >= 600 && current[3] < 1200);
    {
        uint8_t frame[8];
        const int16_t known[4] = {400, -400, 0, 1};
        const uint8_t expected[8] = {0x01, 0x90, 0xfe, 0x70, 0, 0, 0, 1};
        C620Remote_Can(known, frame);
        assert(memcmp(frame, expected, sizeof(frame)) == 0);
    }
    command(&remote, 2, stopped, true, 30, false);
    C620Remote_Tick(&remote, 30, true, measured, current);
    assert_zero(current);
    assert(remote.armed);
    command(&remote, 2, requested, true, 40, false);
    C620Remote_Tick(&remote, 45, false, stopped, current);
    assert_zero(current);
    command(&remote, 2, requested, true, 46, false);
    assert(!remote.armed);

    command(&remote, 1, stopped, true, 50, false);
    command(&remote, 2, requested, true, 55, false);
    command(&remote, 2, requested, true, 150, true);
    C620Remote_Tick(&remote, 204, true, stopped, current);
    assert(remote.armed);
    C620Remote_Tick(&remote, 205, true, stopped, current);
    assert(!remote.armed);
    assert_zero(current);

    command(&remote, 1, stopped, true, 210, false);
    command(&remote, 2, requested, true, 215, false);
    C620Remote_Tick(&remote, 215, true, excessive, current);
    assert(!remote.armed);
    assert_zero(current);

    command(&remote, 1, stopped, true, UINT32_MAX - 20, false);
    C620Remote_Tick(&remote, 20, true, stopped, current);
    assert(remote.armed);
    command(&remote, 3, stopped, true, 25, false);
    assert(!remote.armed);
    assert_zero(remote.target);
    uint8_t status[C620_REMOTE_STATUS_SIZE];
    C620Remote_Status(&remote, 0x0f, true, stopped, status);
    assert(sizeof(status) == 33 && status[21] == 13 && status[22] == 0);

    C620Remote_Offer(&remote, 100, 500);
    send_command(&remote, 1, stopped, true, 500, false, 100);
    assert(remote.armed);
    C620Remote_Offer(&remote, 101, 550);
    send_command(&remote, 2, requested, true, 550, false, 101);
    send_command(&remote, 2, requested, true, 690, false, 101);
    C620Remote_Tick(&remote, 700, true, stopped, current);
    assert(!remote.armed);
    C620Remote_Offer(&remote, 102, 710);
    send_command(&remote, 1, stopped, true, 710, false, 100);
    assert(!remote.armed);
    send_command(&remote, 1, stopped, true, 830, false, 102);
    assert(!remote.armed);
    assert_zero(current);

    C620Remote_Offer(&remote, 103, 1000);
    send_command(&remote, 1, stopped, true, 1005, false, 103);
    C620Remote_Offer(&remote, 104, 1050);
    C620Remote_Offer(&remote, 105, 1100);
    send_command(&remote, 2, stopped, true, 1105, false, 105);
    send_command(&remote, 2, requested, true, 1110, false, 104);
    C620Remote_Tick(&remote, 1110, true, stopped, current);
    assert(remote.armed);
    assert_zero(current);
    puts("Remote safety, framing and CAN encoding passed.");
    return 0;
}
