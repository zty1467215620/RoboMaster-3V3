#include "debug.h"
#include <string.h>
uint16_t crc16(const uint8_t *p, unsigned n) {
    uint16_t c = 0xffff;
    while (n--) {
        c ^= (uint16_t)*p++ << 8;
        for (unsigned i = 0; i < 8; i++)
            c = (uint16_t)((c << 1) ^ ((c & 0x8000) ? 0x1021 : 0));
    }
    return c;
}
static void put(uint8_t *p, uint32_t x) {
    for (int i = 0; i < 4; i++)
        p[i] = (uint8_t)(x >> (8 * i));
}
bool debug_byte(Debug *d, const Robot *r, uint32_t now, uint8_t b, uint8_t out[REPLY_SIZE]) {
    if (now - d->at > 50)
        d->used = 0;
    d->at = now;
    if (!d->used && b != 0xa5)
        return false;
    d->buf[d->used++] = b;
    if (d->used < 6)
        return false;
    d->used = 0;
    uint8_t op = d->buf[1], idx = d->buf[2];
    if (crc16(d->buf, 4) != (uint16_t)(d->buf[4] | (d->buf[5] << 8))) {
        d->bad++;
        for (unsigned i = 1; i < 6; i++)
            if (d->buf[i] == 0xa5) {
                d->used = 6 - i;
                memmove(d->buf, d->buf + i, d->used);
                break;
            }
        return false;
    }
    memset(out, 0, REPLY_SIZE);
    out[0] = 0x5a;
    out[1] = op;
    out[2] = idx;
    out[3] = d->buf[3];
    put(out + 4, now);
    if (op == 1 && !idx) {
        out[8] = r->p ? r->p->count : 0;
        out[9] = r->state;
        put(out + 10, r->faults);
        put(out + 14, r->mask);
        put(out + 18, r->sequence);
        put(out + 22, d->bad);
        out[26] = r->source;
        out[27] = permitted(r, now);
        out[28] = r->bus_fault;
        out[29] = r->stop;
    } else if (op == 2 && r->p && idx < r->p->count) {
        Node n = r->p->nodes[idx];
        const Device *v = r->d + idx;
        out[8] = n.model;
        out[9] = n.bus;
        out[10] = n.rx;
        out[11] = n.rx >> 8;
        put(out + 12, v->seen ? now - v->last : UINT32_MAX);
        put(out + 16, v->good);
        put(out + 20, v->bad);
        put(out + 24, v->max_gap);
        out[28] = v->sample.angle;
        out[29] = v->sample.angle >> 8;
        out[30] = v->sample.speed;
        out[31] = (uint16_t)v->sample.speed >> 8;
        out[32] = v->sample.effort;
        out[33] = (uint16_t)v->sample.effort >> 8;
        out[34] = v->sample.state;
        out[35] = v->sample.temp;
        out[36] = v->sample.aux;
        out[37] = v->invalid;
    } else if (op == 3 && history(r, idx)) {
        const Event *e = history(r, idx);
        put(out + 8, e->at);
        put(out + 12, e->faults);
        put(out + 16, e->mask);
        out[20] = e->state;
    } else if (op == 4 && idx < 2) {
        put(out + 8, r->frames[idx]);
        put(out + 12, r->unknown[idx]);
        put(out + 16, r->bus_errors[idx]);
    } else {
        d->bad++;
        return false;
    }
    uint16_t c = crc16(out, 38);
    out[38] = c;
    out[39] = c >> 8;
    return true;
}
