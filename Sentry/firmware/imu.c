#include "imu.h"
#include <string.h>

// Separate transactions across main-loop iterations. Allow power-up and write settling.
typedef struct { uint8_t gyro, reg, value, wait_ms; } Setting;
static const Setting config[]={
    {0,0x7d,4,60}, {0,0x7c,0,60}, {0,0x40,0xa8,5}, {0,0x41,1,5},
    {1,0x11,0,60}, {1,0x0f,0,5}, {1,0x10,0x87,50}
};
#define SETTINGS (sizeof(config)/sizeof(*config))
#define RUN (4+SETTINGS*2)
static bool identity(void) {
    uint8_t a=0,g=0;
    return imu_io(0,0,&a,1,true) && a==0x1e && imu_io(1,0,&g,1,true) && g==0x0f;
}
void imu_step(Imu *s,uint32_t now) {
    if ((int32_t)(now-s->due)<0) return;
    uint8_t v=0,raw[12];
    unsigned k=s->stage;
    if (!k) {s->due=now+100; s->stage=1; return;}
    if (k==1) { // first accelerometer read selects SPI
        if (!imu_io(0,0,&v,1,true)) goto fail;
    } else if (k==2) {
        if (!identity()) goto fail;
    } else if (k<3+2*SETTINGS) {
        Setting c=config[(k-3)%SETTINGS];
        bool verify=k>=3+SETTINGS;
        v=verify?0:c.value;
        if (!imu_io(c.gyro,c.reg,&v,1,verify) || v!=c.value) goto fail;
        s->due=now+(verify?1:c.wait_ms);
        s->stage++;
        return;
    } else if (k==RUN) {
        if (!identity() || !imu_io(0,0x12,raw,6,true) ||
            !imu_io(1,0x02,raw+6,6,true)) goto fail;
        memcpy(s->raw,raw,12);
        s->samples++; s->stamp=now; s->valid=1; s->due=now+10;
        return;
    }
    s->stage++; s->due=now+2;
    return;
fail:
    s->valid=0; s->errors++; s->stage=0; s->due=now+1000;
}
