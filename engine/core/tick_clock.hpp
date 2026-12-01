#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>

namespace firstframe {

inline constexpr unsigned simulation_hz = 60;
inline constexpr unsigned min_tick_rate = 15, max_tick_rate = 240;

// Desktop timing adapter. Simulation receives whole input ticks only.
class TickClock {
public:
    void reset() { scaled_remainder_ = 0; }
    void set_rate(unsigned rate) {
        rate = std::clamp(rate, min_tick_rate, max_tick_rate);
        if (rate == rate_) return;
        rate_ = rate;
        reset();
    }
    unsigned advance(std::chrono::nanoseconds elapsed) {
        const auto bounded = std::clamp<std::int64_t>(elapsed.count(), 0, 250000000);
        scaled_remainder_ += bounded * rate_;
        const auto ticks = static_cast<unsigned>(scaled_remainder_ / 1000000000);
        scaled_remainder_ %= 1000000000;
        return ticks;
    }

private:
    std::int64_t scaled_remainder_ = 0;
    unsigned rate_ = simulation_hz;
};
}
