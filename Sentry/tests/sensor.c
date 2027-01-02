#include "imu.h"
#include <assert.h>
#include <string.h>

static uint8_t regs[2][256]={{0x1e},{0x0f}};
static bool unplugged;
bool imu_io(unsigned g,uint8_t addr,uint8_t *data,unsigned len,bool read) {
    if (unplugged) return false;
    if (read) memcpy(data,regs[g]+addr,len);
    else memcpy(regs[g]+addr,data,len);
    return true;
}
int main(void) {
    Imu s={0};
    regs[0][0x12]=123;
    regs[1][0x07]=222;
    for(unsigned i=0;i<500;i++) imu_step(&s,i);
    assert(s.valid && s.samples>5 && s.raw[0]==123 && s.raw[11]==222);
    assert(regs[1][0x10]==0x87 && regs[0][0x41]==1);
    unplugged=true;
    imu_step(&s,510);
    assert(!s.valid && s.errors==1);
    unplugged=false;
    regs[0][0]=0;
    for(unsigned i=511;i<1800;i++) imu_step(&s,i);
    assert(!s.valid && s.errors==2);
    regs[0][0]=0x1e;
    for(unsigned i=1800;i<3200;i++) imu_step(&s,i);
    assert(s.valid && s.errors==2);
}
