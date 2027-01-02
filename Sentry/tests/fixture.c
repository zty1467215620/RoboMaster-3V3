#include "report.h"
#include <assert.h>
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void) {
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    Monitor m={0};
    uint8_t out[MAX_PACKET], raw[]={0,1,2,3,4,5,6,7};
    m.sequence=65535;
    capture(&m,1,0x201,8,raw,UINT32_MAX-4);
    capture(&m,2,0x201,3,raw,2);
    capture(&m,2,0x201,9,raw,3);
    m.imu.valid=1; m.imu.raw[1]=0x40; m.imu.raw[7]=0xc0;
    unsigned n=report(&m,5,out);
    assert(n==92);
    fwrite(out,1,n,stdout);
    for(unsigned i=0;i<CAP;i++) capture(&m,1,i,8,raw,50);
    assert(m.used==CAP && m.lost[0]==2);
    n=report(&m,70100,out);
    assert(n==MAX_PACKET);
    fwrite(out,1,n,stdout);
}
