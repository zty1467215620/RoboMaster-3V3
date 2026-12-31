#include <cassert>
#include <thread>
#include <iostream>
#include "hardware/device/remote_control.hpp"
using namespace rmcs_core::hardware::device;
using namespace std::chrono_literals;
std::string rmcs_executor::Component::initializing_component_name="fixture";
struct Fixture final : rmcs_executor::Component { void update() override {} };
int main(){
    Fixture f;
    Dr16 d; Vt13 v; RemoteControl remote(f);
    remote.register_dr16(&d); remote.register_vt13(&v);
    auto send_dr=[&](unsigned sw){
        std::array<std::byte,18> bytes{};
        uint64_t channels=(uint64_t(sw)<<44)|(uint64_t(sw)<<46);
        for(int i=0;i<4;i++)channels|=uint64_t(1024)<<(11*i);
        memcpy(bytes.data(),&channels,6);
        bytes[17]=std::byte{4};
        d.store_status(bytes.data(),bytes.size());
        d.update_status();
        assert(d.valid());
    };
    auto send_vt=[&](unsigned mode){
        std::array<std::byte,21> bytes{};
        bytes[0]=std::byte{0xa9}; bytes[1]=std::byte{0x53};
        uint64_t channels=uint64_t(mode)<<44;
        for(int i=0;i<4;i++)channels|=uint64_t(1024)<<(11*i);
        memcpy(bytes.data()+2,&channels,8);
        rmcs_utility::dji_crc::append_crc16(bytes.data(),bytes.size());
        v.store_status(bytes);v.update_status();
        assert(v.valid());
    };
    auto cycle=[&](bool vt){
        for(int i=0;i<65;i++){
            if(vt)send_vt(0);else send_dr(2);
            assert(!remote.update_guarded(true));
            std::this_thread::sleep_for(5ms);
        }
        if(vt)send_vt(2);else send_dr(3);
        assert(remote.update_guarded(true));
        assert(!remote.update_guarded(false));
        assert(!remote.update_guarded(true));
        std::this_thread::sleep_for(520ms);
        d.update_status();v.update_status();
        assert(!d.valid()&&!v.valid()&&!remote.update_guarded(true));
    };
    std::array<std::byte,18> invalid{};
    d.store_status(invalid.data(),invalid.size());d.update_status();assert(!d.valid());
    send_dr(3);assert(!remote.update_guarded(true));
    cycle(false);cycle(true);
    std::cout<<"PASS: real DR16 and VT13 frames, startup, neutral, release, loss and timeout\n";
}
