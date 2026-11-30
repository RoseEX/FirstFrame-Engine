#pragma once
#include "core/fixed.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace firstframe {

enum class Motion : std::uint8_t { Idle, Forward, Backward, Crouch, Jump, Fall, Land, Count };
inline constexpr std::array<std::string_view, 7> motion_names{
    "Idle", "Forward", "Backward", "Crouch", "Jump", "Fall", "Land"
};
enum class BoxKind : std::uint8_t { Hit, Hurt, Push };

struct Rect {
    int x = 0, y = 0, width = 24, height = 80;
    bool operator==(const Rect&) const = default;
};

struct CollisionBox {
    std::string id;
    BoxKind kind = BoxKind::Hurt;
    Rect rect{};
    bool operator==(const CollisionBox&) const = default;
};

struct AnimationFrame {
    std::string id;
    std::string sprite;
    Rect source{0, 0, 0, 0}; // Zero size selects the entire image.
    int origin_x = 0, origin_y = 0; // Image coordinates, measured from its top left.
    int ticks = 6;
    std::string marker;
    std::vector<CollisionBox> boxes;
    bool operator==(const AnimationFrame&) const = default;
};

struct Animation {
    bool loop = true;
    std::vector<AnimationFrame> frames;
    bool operator==(const Animation&) const = default;
};

struct Movement {
    Fixed forward = Fixed::pixels(4);
    Fixed backward = Fixed::pixels(3);
    Fixed jump = Fixed::pixels(11);
    Fixed gravity = Fixed::raw(39322);
    bool operator==(const Movement&) const = default;
};

struct Character {
    std::string id;
    std::string name = "New Character";
    Movement movement;
    std::array<Animation, motion_names.size()> animations{};
    bool operator==(const Character&) const = default;
};

struct AnimationSample {
    std::size_t index = 0;
    bool entered = false;
};

const Animation& animation_for(const Character& character, Motion motion);
AnimationSample sample(const Animation& animation, std::uint64_t tick);

struct WorldRect {
    Fixed left, bottom, right, top;
};

WorldRect place_box(Rect local, Fixed x, Fixed y, bool face_right);
bool overlaps(WorldRect first, WorldRect second);
}
