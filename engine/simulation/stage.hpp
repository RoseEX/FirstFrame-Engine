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
    int camera_zoom = 100, camera_offset = 0, parallax = 100;
    std::string foreground, music;
    std::array<std::uint8_t, 3> clear_color{22, 32, 50};
    bool operator==(const Stage&) const = default;
};
}
