#include "report.h"
#include <string.h>

// Key includes the physical bus. Never infer a motor from a bare CAN ID.
void capture(Monitor *m, unsigned bus, unsigned id, unsigned dlc, const uint8_t *data, uint32_t now) {
    if (bus<1 || bus>2) return;
    m->rx[bus-1]++;
    unsigned i=0;
    while (i<m->used && (m->slots[i].bus!=bus || m->slots[i].id!=id)) i++;
    if (id>2047 || dlc>8 || i==CAP) { m->lost[bus-1]++; return; }
    if (i==m->used) m->used++;
    Slot *s=&m->slots[i];
    s->id=id; s->bus=bus; s->last=now; s->count++; s->len=dlc;
    memset(s->data,0,8);
    memcpy(s->data,data,dlc);
}
static void put(uint8_t *p,uint32_t x,int bytes) {
    for (int i=0;i<bytes;i++,x>>=8) p[i]=(uint8_t)x;
}
unsigned report(Monitor *m,uint32_t now,uint8_t *p) {
    unsigned n=56+18*m->used;
    p[0]='R'; p[1]='M'; p[2]=2; p[3]=m->used;
    put(p+4,n,2); put(p+6,m->sequence++,2); put(p+8,now,4);
    for (int b=0;b<2;b++) {
        put(p+12+b*4,m->rx[b],4); put(p+20+b*4,m->lost[b],4);
    }
    p[28]=m->errors; p[29]=0;
    for (unsigned i=0;i<m->used;i++) {
        Slot *s=&m->slots[i]; uint8_t *q=p+30+i*18;
        uint32_t age=now-s->last;
        q[0]=s->bus; q[1]=s->len; put(q+2,s->id,2);
        put(q+4,age>65535?65535:age,2); put(q+6,s->count,4);
        memcpy(q+10,s->data,8);
    }
    uint8_t *tail=p+n-26;
    const Imu *im=&m->imu;
    tail[0]=im->valid; tail[1]=im->stage;
    put(tail+2,im->errors,2);
    put(tail+4,im->samples,4);
    put(tail+8,im->valid?now-im->stamp:UINT32_MAX,4);
    memcpy(tail+12,im->raw,12);
    uint16_t crc=0xffff;
    for (unsigned i=0;i<n-2;i++) {
        crc^=(uint16_t)p[i]<<8;
        for(int j=0;j<8;j++) crc=(crc<<1)^((crc&0x8000)?0x1021:0);
    }
    put(p+n-2,crc,2);
    return n;
}
