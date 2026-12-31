#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstddef>

namespace rmcs_core::hardware::device {
using GuardTime = std::int64_t;
inline GuardTime guard_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// One producer per bus. A gap must survive the first recovery packet.
class ChassisFeedback {
public:
    static constexpr GuardTime timeout = 20; // provisional bench limit, milliseconds
    static bool acceptable(bool joint, const std::byte* data, std::size_t n) {
        if (n != 8) return false;
        const auto first = std::to_integer<unsigned>(data[0]);
        if (!joint) return first < 32; // big-endian DJI encoder, 0..8191
        return first == 0x9c || first == 0xa1;
    }
    void mark(unsigned channel, GuardTime now) {
        const auto last = stamp_[channel].exchange(now, std::memory_order_acq_rel);
        if (last && (now < last || now-last > timeout)) gap_.store(true);
    }
    bool fresh(unsigned channel, GuardTime now) const {
        auto t = stamp_[channel].load(std::memory_order_acquire);
        // A concurrent receive can be newer than the caller's time sample.
        return t != 0 && now-t <= timeout;
    }
    // Check again at transmit time. Latch faults until the next control update.
    bool can_send(GuardTime sampled, GuardTime now) {
        bool ok = now >= sampled && now-sampled <= timeout && !gap_.load();
        for (unsigned i=0; i<8; ++i) ok = ok && fresh(i,now);
        if (!ok) gap_.store(true);
        return ok;
    }
    bool sample(GuardTime now) {
        bool ok = !gap_.exchange(false);
        for (unsigned i=0; i<8; ++i) ok = fresh(i,now) && ok;
        return ok;
    }
private:
    std::array<std::atomic<GuardTime>,8> stamp_{};
    std::atomic<bool> gap_{false};
};

class Reentry {
public:
    enum class Source { none, dr16, vt13 };
    bool step(GuardTime now, bool healthy, Source source, bool stop, bool neutral) {
        if (!healthy || source==Source::none || source!=source_ ||
            now<last_ || now-last_>ChassisFeedback::timeout) {
            ready_=false;
            since_=-1;
        }
        last_=now;
        source_=source;
        if (!healthy || source==Source::none) return false;
        if (stop) {
            if (!neutral) since_=-1;
            else if (since_<0) since_=now;
            ready_=since_>=0 && now-since_>=250;
            return false;
        }
        if (since_>=0 && !neutral) ready_=false;
        since_=-1;
        return ready_;
    }
private:
    GuardTime last_=0, since_=-1;
    Source source_=Source::none;
    bool ready_=false;
};
} // namespace rmcs_core::hardware::device
