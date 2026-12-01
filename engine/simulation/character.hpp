#pragma once
#include "core/fixed.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace firstframe {

enum class Motion : std::uint8_t {
    Idle, Forward, Backward, Crouch, Jump, Fall, Land, Attacking, Blocking, Hitstun,
    Knockout, AttackL, AttackM, AttackH, AttackS, Count
};
inline constexpr std::array<std::string_view, static_cast<std::size_t>(Motion::Count)> motion_names{
    "Idle", "Forward", "Backward", "Crouch", "Jump", "Fall", "Land", "Attacking", "Blocking",
    "Hitstun", "Knockout", "Attack L", "Attack M", "Attack H", "Attack S"
};
inline constexpr std::array<std::string_view, 4> action_names{"L", "M", "H", "S"};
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

struct Attack {
    bool enabled = false;
    std::string name = "Attack";
    Motion clip = Motion::Attacking;
    int startup = 5, active = 3, recovery = 10;
    int damage = 70, hitstun = 15, blockstun = 8, hitstop = 4;
    int knockback = 5;
    bool frame_hitboxes = false;
    Rect hitbox{12, 24, 58, 44};
    int length() const { return startup + active + recovery; }
    bool operator==(const Attack&) const = default;
};
Attack starter_attack(std::size_t slot);

struct SpriteAppearance {
    static constexpr int min_scale = 1;
    static constexpr int max_scale = 400;
    int scale_percent = 100;
    bool flip_horizontal = false;
    bool operator==(const SpriteAppearance&) const = default;
};

struct Character {
    std::string id;
    std::string name = "New Character";
    Movement movement;
    std::array<Animation, motion_names.size()> animations{};
    int max_health = 1000;
    std::array<Attack, 4> attacks{};
    std::array<int, 4> attack_priority{0, 1, 2, 3};
    SpriteAppearance sprite_appearance;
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
