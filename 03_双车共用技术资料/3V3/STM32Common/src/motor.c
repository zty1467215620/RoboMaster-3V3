#include "robot.h"
#include <math.h>
#include <string.h>

static uint16_t be(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint16_t le(const uint8_t *p) { return (uint16_t)((p[1] << 8) | p[0]); }
bool decode(const Node *n, const Frame *f, Sample *out) {
    if (f->bus != n->bus || f->id != n->rx || f->len != 8)
        return false;
    const uint8_t *p = f->data;
    Sample s = {0};
    switch (n->family) {
    case DJI:
        s.angle = be(p);
        if (s.angle >= 8192)
            return false;
        s.speed = (int16_t)be(p + 2);
        s.effort = (int16_t)be(p + 4);
        if (n->model == M_M3508)
            s.temp = p[6];
        else
            s.aux = p[7]; // C610 tail depends on firmware
        break;
    case DM:
        if ((p[0] & 15) != n->id)
            return false;
        s.state = p[0] >> 4;
        s.angle = be(p + 1);
        s.speed = (p[3] << 4) | (p[4] >> 4);
        s.effort = ((p[4] & 15) << 8) | p[5];
        s.temp = p[6];
        s.aux = p[7];
        break;
    case LK:
        if (p[0] != 0x9c && p[0] != 0xa1)
            return false;
        s.temp = p[1];
        s.effort = (int16_t)le(p + 2);
        s.speed = (int16_t)le(p + 4);
        s.angle = le(p + 6);
        break;
    default:
        return false;
    }
    *out = s;
    return true;
}
bool dm_units(const Node *n, const Sample *s, DmRange r, float out[3]) {
    if (n->family != DM || !isfinite(r.p) || !isfinite(r.v) || !isfinite(r.t) || r.p <= 0 ||
        r.v <= 0 || r.t <= 0)
        return false;
    out[0] = (2.f * s->angle / 65535.f - 1.f) * r.p;
    out[1] = (2.f * s->speed / 4095.f - 1.f) * r.v;
    out[2] = (2.f * s->effort / 4095.f - 1.f) * r.t;
    return true;
}
// Memory-only. Limits are per-slot raw caps supplied by the caller, zero disables a slot.
bool pack_dji(const Robot *r, uint32_t now, unsigned bus, const int16_t *raw, const uint16_t *caps,
              Frame *out) {
    memset(out, 0, sizeof *out);
    if (!permitted(r, now) || bus < 1 || bus > 2)
        return false;
    Frame f = {.bus = bus, .id = 0x200, .len = 8};
    unsigned used = 0;
    for (unsigned j = 0; j < r->p->count; j++) {
        Node n = r->p->nodes[j];
        if (n.bus != bus || n.family != DJI)
            continue;
        unsigned k = n.id - 1;
        int x = raw[k], cap = caps[k];
        if (x > cap || x < -cap || cap > 32767)
            return false;
        f.data[k * 2] = (uint16_t)x >> 8;
        f.data[k * 2 + 1] = (uint8_t)x;
        used++;
    }
    if (!used)
        return false;
    *out = f;
    return true;
}
bool pack_lk_query(const Node *n, Frame *out) {
    *out = (Frame){0};
    if (n->family != LK)
        return false;
    *out = (Frame){.bus = n->bus, .id = n->tx, .len = 8, .data = {0x9c}};
    return true;
}
// Bench serialization helpers only. A DM MIT torque-only candidate uses zero gains.
bool pack_dm(const Robot *r, uint32_t now, unsigned slot, float torque, DmRange range, float cap,
             Frame *out) {
    *out = (Frame){0};
    if (!permitted(r, now) || slot >= r->p->count)
        return false;
    Node n = r->p->nodes[slot];
    if (n.family != DM || !isfinite(torque) || !isfinite(cap) || !isfinite(range.t) ||
        !isfinite(range.p) || !isfinite(range.v) || range.p <= 0 || range.v <= 0 || cap <= 0 ||
        cap > range.t || torque > cap || torque < -cap)
        return false;
    uint16_t t = (uint16_t)((torque / range.t + 1.f) * 2047.5f + 0.5f);
    *out = (Frame){
        .bus = n.bus, .id = n.tx, .len = 8, .data = {0x80, 0, 0x80, 0, 0, 0, t >> 8, t & 255}};
    return true;
}
bool pack_lk(const Robot *r, uint32_t now, unsigned slot, int16_t raw, uint16_t cap, Frame *out) {
    *out = (Frame){0};
    if (!permitted(r, now) || slot >= r->p->count)
        return false;
    Node n = r->p->nodes[slot];
    if (n.family != LK || !cap || cap > 2048 || raw > cap || raw < -(int)cap)
        return false;
    *out = (Frame){.bus = n.bus,
                   .id = n.tx,
                   .len = 8,
                   .data = {0xa1, 0, 0, 0, (uint8_t)raw, (uint16_t)raw >> 8, 0, 0}};
    return true;
}
