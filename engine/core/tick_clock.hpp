#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>

namespace firstframe {

inline constexpr unsigned simulation_hz = 60;

// Desktop timing adapter. Simulation receives whole input ticks only.
class TickClock {
public:
    void reset() { scaled_remainder_ = 0; }
    unsigned advance(std::chrono::nanoseconds elapsed) {
        const auto bounded = std::clamp<std::int64_t>(elapsed.count(), 0, 250000000);
        scaled_remainder_ += bounded * simulation_hz;
        const auto ticks = static_cast<unsigned>(scaled_remainder_ / 1000000000);
        scaled_remainder_ %= 1000000000;
        return ticks;
    }

private:
    std::int64_t scaled_remainder_ = 0;
};
}
