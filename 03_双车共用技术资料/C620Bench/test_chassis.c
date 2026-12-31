#include <assert.h>
#include "chassis.h"
int main(void)
{
    Chassis c = {0};
    int16_t rpm[4] = {0}, current[4];
    Dr16State rc = {.online=1,.channels={0,0,0,0,1,3}};
    for (unsigned t=0;t<=500;t+=10) {
        rc.last_ms=t;
        ChassisStep(&c,&rc,t,true,rpm,current);
        assert(!c.motor.armed);
    }
    rc.channels[5]=1;
    for(unsigned t=510;t<=850;t+=10) {
        rc.last_ms=t;
        ChassisStep(&c,&rc,t,true,rpm,current);
    }
    rc.channels[5]=3;
    rc.last_ms=860;
    ChassisStep(&c,&rc,860,true,rpm,current);
    assert(c.motor.armed);
    rc.channels[3]=660;
    rc.last_ms=870;
    ChassisStep(&c,&rc,870,true,rpm,current);
    const int forward[] = {600, -600, 600, -600};
    for (int i=0; i<4; ++i) {
        assert(c.motor.target[i] == forward[i]);
        assert(current[i]*forward[i] > 0 && current[i] >= -500 && current[i] <= 500);
    }
    rc.channels[3]=0;
    rc.channels[2]=-660;
    ChassisStep(&c,&rc,871,true,rpm,current);
    const int left[] = {-600, -600, 600, 600};
    for (int i=0; i<4; ++i) assert(c.motor.target[i] == left[i]);
    rc.channels[2]=0;
    rc.channels[0]=-660;
    ChassisStep(&c,&rc,872,true,rpm,current);
    for (int i=0; i<4; ++i) assert(c.motor.target[i] == -600);
    rc.channels[0]=0;
    rc.channels[3]=660;
    rc.channels[4]=2;
    rc.channels[2]=-660;
    ChassisStep(&c,&rc,875,true,rpm,current);
    assert(c.motor.target[0]==0 && c.motor.target[1]==-3600 && c.motor.target[2]==3600 && c.motor.target[3]==0);
    Chassis copy=c;
    Dr16State speed_rc=rc;
    speed_rc.channels[2]=0;
    speed_rc.channels[4]=3;
    ChassisStep(&copy,&speed_rc,880,true,rpm,current);
    assert(copy.motor.target[0]==1200);
    speed_rc.channels[4]=2;
    speed_rc.channels[2]=55;
    for (unsigned t=885;t<=2200;t+=5) {
        speed_rc.last_ms=t;
        ChassisStep(&copy,&speed_rc,t,true,rpm,current);
        assert(copy.motor.armed && copy.motor.target[0]==3600);
        assert(copy.motor.target[1]==-3600 && copy.motor.target[2]==3600 && copy.motor.target[3]==-3600);
        assert(current[0]<=500 && current[0]>=0);
    }
    assert(copy.motor.reference[0]==3600*256);
    assert(copy.forward.samples==0 && copy.pending.samples==4);
    Chassis log_test=copy;
    Dr16State stick=speed_rc;
    for (unsigned t=2205;t<=2700;t+=5) {
        stick.last_ms=t;
        ChassisStep(&log_test,&stick,t,true,rpm,current);
    }
    assert(log_test.forward.samples==104 && log_test.forward.lateral_sum==104*55);
    assert(log_test.forward.target_sum[1]==-3600*104);
    assert(log_test.forward.limited[1]==104);
    stick.channels[3]=-660;
    for (unsigned t=2705;t<=5700;t+=5) {
        stick.last_ms=t;
        ChassisStep(&log_test,&stick,t,true,rpm,current);
    }
    assert(log_test.reverse.samples==125);
    assert(log_test.reverse.target_sum[1]==3600*125);
    stick.channels[3]=660;
    stick.last_ms=5705;
    ChassisStep(&log_test,&stick,5705,true,rpm,current);
    assert(log_test.forward.samples==104 && log_test.reverse.samples==125);
    Chassis turning=copy;
    Dr16State yaw_rc=speed_rc;
    yaw_rc.channels[3]=yaw_rc.channels[2]=0;
    yaw_rc.channels[0]=-660;
    ChassisStep(&turning,&yaw_rc,2205,true,rpm,current);
    for (int i=0;i<4;i++) assert(turning.motor.target[i]==-1800);
    rpm[0]=3600;
    ChassisStep(&copy,&speed_rc,2205,true,rpm,current);
    assert(copy.motor.armed);
    rpm[0]=4500;
    ChassisStep(&copy,&speed_rc,2210,true,rpm,current);
    assert(!copy.motor.armed);
    for (int i=0;i<4;i++) assert(current[i]==0);
    rpm[0]=0;
    copy=c;
    ChassisStep(&copy,&rc,880,false,rpm,current);
    assert(!copy.motor.armed);
    copy=c;
    rc.channels[5]=2;
    ChassisStep(&copy,&rc,880,true,rpm,current);
    assert(!copy.motor.armed);
    rc.channels[5]=3;
    ChassisStep(&c,&rc,975,true,rpm,current);
    assert(!c.motor.armed);
    for(int i=0;i<4;i++) assert(current[i]==0);
    rc.last_ms=980;
    ChassisStep(&c,&rc,980,true,rpm,current);
    assert(!c.motor.armed);
}
