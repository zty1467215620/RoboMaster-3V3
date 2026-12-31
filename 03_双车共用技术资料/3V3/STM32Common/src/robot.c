#include "robot.h"
#include <string.h>

static bool config_ok(const Profile *p) {
    if (!p || !p->count || p->count > NODES)
        return false;
    for (unsigned i = 0; i < p->count; i++) {
        const Node *n = p->nodes + i;
        if (n->bus < 1 || n->bus > 2 || !n->hz || !n->id || (unsigned)n->model > M_J8006)
            return false;
        Family expected = n->model <= M_M2006 ? DJI : n->model == M_MG4010 ? LK : DM;
        if (n->family != expected)
            return false;
        if (expected == DJI && (n->id > 4 || n->tx != 512 || n->rx != 512 + n->id))
            return false;
        if (expected == LK && (n->id > 4 || n->tx != 0x140 + n->id || n->rx != n->tx))
            return false;
        if (expected == DM && (n->id < 5 || n->id > 6 || n->tx != n->id || n->rx != 0x50 + n->id))
            return false;
        for (unsigned j = 0; j < i; j++)
            if (p->nodes[j].bus == n->bus && p->nodes[j].rx == n->rx)
                return false;
    }
    return true;
}
bool robot_init(Robot *r, const Profile *p) {
    memset(r, 0, sizeof *r);
    if (!config_ok(p)) {
        r->faults = CONFIG;
        return false;
    }
    r->p = p;
    r->faults = NO_RC | STALE;
    return true;
}
static bool motor_fault(const Node *n, const Sample *s) {
    return (n->family == DM && s->state != 1) || (n->model == M_M2006 && s->aux != 0);
}
bool receive(Robot *r, const Frame *f, uint32_t now) {
    if (!r->p || f->bus < 1 || f->bus > 2)
        return false;
    r->frames[f->bus - 1]++;
    for (unsigned i = 0; i < r->p->count; i++) {
        const Node *n = r->p->nodes + i;
        if (n->bus != f->bus || n->rx != f->id)
            continue;
        Device *d = r->d + i;
        Sample s;
        if (!decode(n, f, &s)) {
            d->bad++;
            d->invalid = true;
            r->pending |= BAD_FRAME;
            r->pending_mask |= 1u << i;
            return false;
        }
        if (d->seen) {
            uint32_t gap = now - d->last;
            if (gap > d->max_gap)
                d->max_gap = gap;
            if (gap > FEEDBACK_MS) {
                r->pending |= STALE;
                r->pending_mask |= 1u << i;
            }
        }
        if (motor_fault(n, &s)) {
            r->pending |= MOTOR_ERROR;
            r->pending_mask |= 1u << i;
        }
        d->sample = s;
        d->last = now;
        d->seen = true;
        d->good++;
        d->invalid = false;
        d->expired = false;
        return true;
    }
    r->unknown[f->bus - 1]++;
    return false;
}
void bus_status(Robot *r, unsigned bus, bool error) {
    if (bus < 1 || bus > 2) {
        r->pending |= CONFIG;
        return;
    }
    unsigned bit = 1u << (bus - 1);
    if (error) {
        if (!(r->bus_fault & bit))
            r->bus_errors[bus - 1]++;
        r->bus_fault |= bit;
        r->pending |= CAN_ERROR;
    } else
        r->bus_fault &= ~bit;
}
void emergency(Robot *r, bool active) {
    if (active)
        r->pending |= ESTOP;
    r->estop = active;
}
// Only a trusted, local receiver may call this. Never refresh from cached samples.
void remote(Robot *r, uint8_t source, bool stop, bool neutral, bool arm, uint32_t now) {
    bool changed = source != r->source;
    if (changed)
        r->pending |= LINK_CHANGE;
    if (!source || (r->rc_valid && now - r->rc_at > RC_MS))
        r->pending |= NO_RC;
    if (stop && !r->stop)
        r->pending |= STOP;
    r->arm_edge = r->holding && r->stop && !stop && arm && neutral && !changed && r->state == READY;
    if (!neutral || !stop)
        r->holding = false;
    r->stop = stop;
    r->neutral = neutral;
    r->source = source;
    r->rc_valid = source != 0;
    r->rc_at = now;
}
static uint16_t issues(const Robot *r, uint32_t now, uint16_t *mask) {
    uint16_t f = r->pending;
    *mask = r->pending_mask;
    if (!r->p)
        return CONFIG;
    if (!r->rc_valid || now - r->rc_at > RC_MS)
        f |= NO_RC;
    if (r->estop)
        f |= ESTOP;
    if (r->bus_fault)
        f |= CAN_ERROR;
    if (r->ticked && now - r->last_tick > TICK_MS)
        f |= LOOP_GAP;
    for (unsigned i = 0; i < r->p->count; i++) {
        const Device *d = r->d + i;
        uint16_t problem = 0;
        if (!d->seen || d->expired || now - d->last > FEEDBACK_MS)
            problem |= STALE;
        if (d->invalid)
            problem |= BAD_FRAME;
        if (d->seen && motor_fault(r->p->nodes + i, &d->sample))
            problem |= MOTOR_ERROR;
        if (problem)
            *mask |= 1u << i;
        f |= problem;
    }
    return f;
}
void tick(Robot *r, uint32_t now) {
    uint16_t mask, f = issues(r, now, &mask);
    State old = r->state;
    if (f) {
        r->holding = false;
        r->state = LOCKED;
        if (f & NO_RC && now - r->rc_at > RC_MS)
            r->rc_valid = false;
        if (r->p)
            for (unsigned i = 0; i < r->p->count; i++)
                if (now - r->d[i].last > FEEDBACK_MS)
                    r->d[i].expired = true;
    } else if (r->stop) {
        if (!r->neutral)
            r->holding = false;
        else if (!r->holding) {
            r->holding = true;
            r->neutral_at = now;
        }
        r->state = r->holding && now - r->neutral_at >= NEUTRAL_MS ? READY : WAIT_NEUTRAL;
    } else if (old != PERMITTED) {
        r->state = (old == READY && r->arm_edge && r->neutral) ? PERMITTED : WAIT_NEUTRAL;
    }
    if (old != r->state || f != r->faults || mask != r->mask) {
        r->log[r->sequence % HISTORY] = (Event){now, f, mask, r->state};
        r->sequence++;
    }
    r->mask = mask;
    r->faults = f;
    r->pending = 0;
    r->pending_mask = 0;
    r->last_tick = now;
    r->ticked = true;
    r->arm_edge = false;
}
bool permitted(const Robot *r, uint32_t now) {
    uint16_t mask;
    return r->state == PERMITTED && !r->stop && !issues(r, now, &mask);
}
const Event *history(const Robot *r, unsigned back) {
    if (back >= HISTORY || back >= r->sequence)
        return NULL;
    return &r->log[(r->sequence - 1 - back) % HISTORY];
}
