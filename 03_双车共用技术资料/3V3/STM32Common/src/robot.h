#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define NODES 14
#define HISTORY 16
#define FEEDBACK_MS 20u
#define TICK_MS 20u
#define RC_MS 500u
#define NEUTRAL_MS 250u
typedef enum { M_M3508, M_M2006, M_J4340P, M_MG4010, M_8009P, M_J4310, M_J8006 } Model;
typedef enum { DJI, DM, LK } Family;
typedef struct {
    Model model;
    Family family;
    uint8_t bus, id;
    uint16_t tx, rx, hz;
} Node;
typedef struct {
    const char *name;
    uint8_t count;
    Node nodes[NODES];
} Profile;
extern const Profile sentry, heavy;
typedef struct {
    uint16_t id;
    uint8_t bus, len, data[8];
} Frame;
typedef struct {
    uint16_t angle;
    int32_t speed, effort; // raw codes, not SI
    uint8_t state, temp, aux;
} Sample;
typedef struct {
    Sample sample;
    uint32_t last, good, bad, max_gap;
    bool seen, invalid, expired;
} Device;
enum Fault {
    CONFIG = 1,
    NO_RC = 2,
    ESTOP = 4,
    CAN_ERROR = 8,
    STALE = 16,
    BAD_FRAME = 32,
    MOTOR_ERROR = 64,
    LOOP_GAP = 128,
    STOP = 256,
    LINK_CHANGE = 512
};
typedef enum { LOCKED, WAIT_NEUTRAL, READY, PERMITTED } State;
typedef struct {
    uint32_t at;
    uint16_t faults, mask;
    State state;
} Event;
typedef struct {
    const Profile *p;
    Device d[NODES];
    uint32_t frames[2], unknown[2], bus_errors[2], last_tick, rc_at, neutral_at, sequence;
    uint16_t mask, faults, pending, pending_mask;
    uint8_t source, bus_fault;
    bool estop, rc_valid, stop, neutral, arm_edge, holding, ticked;
    State state;
    Event log[HISTORY];
} Robot;
bool robot_init(Robot *, const Profile *);
bool decode(const Node *, const Frame *, Sample *);
bool receive(Robot *, const Frame *, uint32_t);
void bus_status(Robot *, unsigned, bool);
void emergency(Robot *, bool);
void remote(Robot *, uint8_t, bool, bool, bool, uint32_t);
void tick(Robot *, uint32_t);
bool permitted(const Robot *, uint32_t);
const Event *history(const Robot *, unsigned);
bool pack_dji(const Robot *, uint32_t, unsigned, const int16_t *, const uint16_t *, Frame *);
bool pack_lk_query(const Node *, Frame *);
typedef struct {
    float p, v, t;
} DmRange;
bool dm_units(const Node *, const Sample *, DmRange, float out[3]);

// Offline only. No enable, calibration, ID change or direct bus write.
bool pack_dm(const Robot *, uint32_t, unsigned, float, DmRange, float, Frame *);
bool pack_lk(const Robot *, uint32_t, unsigned, int16_t, uint16_t, Frame *);
