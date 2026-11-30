#pragma once
#include <array>
#include <string>

namespace firstframe {

struct Stage {
    std::string id;
    std::string name = "Training Stage";
    std::string background;
    int left = -480, right = 480, ground = 0;
    std::array<int, 2> spawn{-144, 144};
    int camera_left = -480, camera_right = 480;
    int round_seconds = 99; // Zero disables the timer.
    bool operator==(const Stage&) const = default;
};
}
