#include "hardware/device/chassis_feedback.hpp"
#include <cassert>
#include <iostream>
using namespace rmcs_core::hardware::device;
using S = Reentry::Source;

int main() {
    std::byte bytes[8]{};
    for(unsigned opcode=0;opcode<256;opcode++){
        bytes[0]=std::byte(opcode);
        assert(ChassisFeedback::acceptable(false,bytes,8)==(opcode<32));
        assert(ChassisFeedback::acceptable(true,bytes,8)==(opcode==0xa1||opcode==0x9c));
        assert(!ChassisFeedback::acceptable(true,bytes,7));
        assert(!ChassisFeedback::acceptable(false,bytes,0));
    }
    for(unsigned lost=0; lost<8; ++lost){
        ChassisFeedback f;
        assert(!f.sample(100));
        for(unsigned i=0;i<8;i++) f.mark(i,100);
        assert(f.sample(120));
        assert(f.can_send(118,120));
        for(unsigned i=0;i<8;i++) if(i!=lost) f.mark(i,120);
        assert(!f.can_send(120,121));
        assert(!f.sample(121));
        f.mark(lost,122);
        assert(!f.sample(122));
        assert(f.sample(123));
        assert(!f.can_send(100,123)); // delayed command, all inputs still fresh
        assert(!f.sample(124));
        assert(f.sample(125));
        for(unsigned i=0;i<8;i++) f.mark(i,200);
        assert(!f.sample(200));
    }
    for(S src:{S::dr16,S::vt13}){
        Reentry r;
        assert(!r.step(1,true,src,false,true));
        for(int i=2;i<=252;i++) assert(!r.step(i,true,src,true,true));
        assert(r.step(253,true,src,false,true));
        assert(r.step(254,true,src,false,false));
        assert(!r.step(255,false,src,false,true));
        assert(!r.step(256,true,src,false,true));
        for(int i=257;i<=507;i++) r.step(i,true,src,true,true);
        assert(!r.step(508,true,src,false,false));
        for(int i=510;i<=760;i++) r.step(i,true,src,true,true);
        assert(r.step(761,true,src,false,true));
        assert(!r.step(762,true,src==S::dr16?S::vt13:S::dr16,false,true));
        for(int i=770;i<=1020;i++) r.step(i,true,src,true,true);
        assert(!r.step(1050,true,src,false,true));
    }
    std::cout<<"PASS: frame validation / 8 streams / gap / reentry / source transfer\n";
}
