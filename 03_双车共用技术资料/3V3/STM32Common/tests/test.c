#include "debug.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
static Robot r;
static Frame packet(unsigned i) {
    Node n = r.p->nodes[i];
    Frame f = {.bus = n.bus, .id = n.rx, .len = 8, .data = {0x01, 2, 0xff, 0xfe, 0xff, 0xfc, 1, 0}};
    if (n.family == DM)
        f.data[0] = 0x10 | n.id;
    if (n.family == LK)
        f.data[0] = 0xa1;
    return f;
}
static void feed(uint32_t now, int skip) {
    for (int i = 0; i < r.p->count; i++)
        if (i != skip) {
            Frame f = packet(i);
            assert(receive(&r, &f, now));
        }
}
static void start(const Profile *p, uint32_t t) {
    assert(robot_init(&r, p));
    assert(!permitted(&r, t));
    for (unsigned k = 0; k <= 260; k += 10) {
        feed(t + k, -1);
        remote(&r, 1, true, true, false, t + k);
        tick(&r, t + k);
        assert(!permitted(&r, t + k));
    }
    assert(r.state == READY);
    remote(&r, 1, false, true, true, t + 261);
    tick(&r, t + 261);
    assert(permitted(&r, t + 261));
}
static void test(const Profile *p) {
    const uint32_t t = 261;
    Profile clash = *p;
    clash.nodes[1] = clash.nodes[0];
    assert(!robot_init(&r, &clash));
    tick(&r, 0);
    assert(r.faults & CONFIG);
    start(p, UINT32_MAX - 130);
    Frame bad = packet(0);
    bad.data[0] = 0x20;
    assert(!receive(&r, &bad, 132));
    feed(132, -1);
    tick(&r, 132);
    assert(r.state == LOCKED && (r.faults & BAD_FRAME) && r.mask == 1);
    bad.id = 0x777;
    assert(!receive(&r, &bad, 132) && r.unknown[0] == 1);
    start(p, 0);
    remote(&r, 1, true, true, false, t);
    remote(&r, 1, false, true, true, t);
    tick(&r, t);
    assert(!permitted(&r, t));

    for (int i = 0; i < p->count; i++) {
        start(p, 0);
        Frame f = packet(i);
        uint32_t count = r.d[i].good;
        f.len = 7;
        assert(!receive(&r, &f, t));
        assert(r.d[i].good == count && !permitted(&r, t));
        tick(&r, t);
        assert(r.mask == (1u << i));
        feed(t + 1, -1);
        tick(&r, t + 1);
        assert(!permitted(&r, t + 1));
        start(p, 0);
        feed(t + 9, i);
        tick(&r, t + 9);
        feed(t + 19, i);
        tick(&r, t + 19);
        assert(permitted(&r, t + 19) && !permitted(&r, t + 20));
        tick(&r, t + 20);
        assert(r.mask == (1u << i));
        start(p, 0);
        feed(t + 10, i);
        tick(&r, t + 10);
        feed(t + 20, -1);
        tick(&r, t + 20);
        assert(!permitted(&r, t + 20) && r.faults & STALE);
        assert(r.mask == (1u << i));
    }
    start(p, 0);
    Frame out;
    int16_t raw[4] = {-2, 0, 10, 9};
    uint16_t caps[4] = {10, 10, 10, 10};
    assert(pack_dji(&r, t, 2, raw, caps, &out) && out.data[0] == 255 && out.data[1] == 254);
    assert(out.data[7] == (p == &heavy ? 0 : 9));
    raw[0] = 11;
    assert(!pack_dji(&r, t, 2, raw, caps, &out) && !out.len);
    assert(!pack_dji(&r, t + 21, 1, raw, caps, &out));
    DmRange range = {1, 2, 3};
    float result[3];
    assert(pack_dm(&r, t, 4, 0, range, 1, &out) && out.data[6] == 8);
    assert(!pack_dm(&r, t, 4, NAN, range, 1, &out));
    assert(!pack_dm(&r, t, 4, 2, range, 1, &out));
    assert(dm_units(&p->nodes[4], &r.d[4].sample, range, result));
    assert(!dm_units(&p->nodes[4], &r.d[4].sample, (DmRange){0}, result));
    if (p == &sentry) {
        assert(pack_lk_query(&p->nodes[6], &out) && out.data[0] == 0x9c);
        assert(pack_lk(&r, t, 6, -2, 4, &out) && out.data[4] == 254 && out.data[5] == 255);
        assert(r.d[6].sample.speed == -769);
        Frame q = packet(6);
        q.data[0] = 0x80;
        assert(!receive(&r, &q, t));
    }
    start(p, 0);
    Frame dm = packet(4);
    dm.data[0] = 0x16;
    assert(!receive(&r, &dm, t));
    dm.data[0] = 0x85;
    assert(receive(&r, &dm, t));
    tick(&r, t);
    assert(r.faults & MOTOR_ERROR);
    start(p, 0);
    remote(&r, 1, true, true, false, t);
    for (unsigned j = 0; j <= 260; j += 10) {
        feed(t + j, -1);
        tick(&r, t + j);
    }
    assert(r.state == READY);
    remote(&r, 1, true, false, false, t + 261);
    remote(&r, 1, false, true, true, t + 261);
    tick(&r, t + 261);
    assert(!permitted(&r, t + 261));
    start(p, 0);
    emergency(&r, true);
    emergency(&r, false);
    assert(!permitted(&r, t));
    tick(&r, t);
    assert(r.faults & ESTOP);
    start(p, 0);
    bus_status(&r, 1, true);
    bus_status(&r, 1, false);
    tick(&r, t);
    assert((r.faults & CAN_ERROR) && !permitted(&r, t));
    start(p, 0);
    remote(&r, 2, false, true, true, t);
    tick(&r, t);
    assert(r.faults & LINK_CHANGE);
    start(p, 0);
    tick(&r, t + 21);
    assert(r.faults & LOOP_GAP);
    start(p, 0);
    for (unsigned i = 10; i <= 510; i += 10) {
        feed(t + i, -1);
        tick(&r, t + i);
    }
    assert(r.faults & NO_RC);
    for (unsigned i = 0; i < 40; i++) {
        emergency(&r, i % 2);
        tick(&r, t + 511 + i);
    }
    assert(history(&r, 15) && !history(&r, 16));
    printf("PASS %s: %u devices\n", p->name, p->count);
}
int main(int argc, char **argv) {
    test(&sentry);
    test(&heavy);
    assert(crc16((const uint8_t *)"123456789", 9) == 0x29b1);
    if (argc == 2) {
        start(!strcmp(argv[1], "heavy") ? &heavy : &sentry, 0);
        Debug d = {0};
        uint8_t buf[40];
        int b;
        FILE *in = fopen("build/query.bin", "rb"), *out = fopen("build/reply.bin", "wb");
        assert(in && out);
        while ((b = fgetc(in)) != EOF)
            if (debug_byte(&d, &r, 261, (uint8_t)b, buf))
                fwrite(buf, 1, 40, out);
        fclose(in);
        fclose(out);
    }
}
