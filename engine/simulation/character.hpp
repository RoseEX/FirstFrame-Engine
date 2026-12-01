#pragma once
#include "core/fixed.hpp"
#include "simulation/commands.hpp"
#include "simulation/gameplay.hpp"
#include "simulation/script.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace firstframe {

enum class Motion : std::uint8_t {
    Idle, Forward, Backward, Crouch, Jump, Fall, Land, Attacking, Blocking, Hitstun,
    Knockout, AttackL, AttackM, AttackH, AttackS, Knockdown, WakeUp, Count
};
inline constexpr std::array<std::string_view, static_cast<std::size_t>(Motion::Count)> motion_names{
    "Idle", "Forward", "Backward", "Crouch", "Jump", "Fall", "Land", "Attacking", "Blocking",
    "Hitstun", "Knockout", "Attack L", "Attack M", "Attack H", "Attack S", "Knockdown", "Wake Up"
};
inline constexpr std::size_t legacy_motion_count = static_cast<std::size_t>(Motion::Knockdown);
inline constexpr std::array<std::string_view, 4> action_names{"L", "M", "H", "S"};
enum class BoxKind : std::uint8_t { Hit, Hurt, Push, Throw };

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

struct NamedAnimation {
    std::string id, name = "Animation";
    Animation clip;
    bool operator==(const NamedAnimation&) const = default;
};

struct Movement {
    Fixed forward = Fixed::pixels(4);
    Fixed backward = Fixed::pixels(3);
    Fixed jump = Fixed::pixels(11);
    Fixed gravity = Fixed::raw(39322);
    bool operator==(const Movement&) const = default;
};

enum class AttackKind : std::uint8_t { Strike, Throw, Projectile };
enum class GuardLevel : std::uint8_t { Mid, High, Low };
enum class CueTrigger : std::uint8_t { Off, Activation, Hit };
inline constexpr std::array<std::string_view, 3> attack_kind_names{"Strike", "Throw", "Projectile"};
inline constexpr std::array<std::string_view, 3> guard_level_names{"Mid", "High", "Low"};
inline constexpr std::array<std::string_view, 3> cue_trigger_names{"Off", "Activation", "Hit"};

struct FrameWindow {
    int start = 0, ticks = 0;
    bool contains(std::uint64_t frame) const {
        return frame >= static_cast<unsigned>(start) && frame - start < static_cast<unsigned>(ticks);
    }
    bool operator==(const FrameWindow&) const = default;
};

struct CinematicCue {
    CueTrigger trigger = CueTrigger::Off;
    int delay = 0;
    std::string name;
    bool operator==(const CinematicCue&) const = default;
};

struct AdvancedAttack {
    AttackKind kind = AttackKind::Strike;
    GuardLevel guard = GuardLevel::Mid;
    int launch = 0, knockdown = 0;
    int counter_damage = 0, counter_stun = 0;
    FrameWindow invulnerable;
    FrameWindow armor;
    int armor_hits = 0;
    int projectile_speed = 12, projectile_lifetime = 60;
    int meter_cost = 0, meter_gain = 0, super_freeze = 0;
    CinematicCue cue;
    bool operator==(const AdvancedAttack&) const = default;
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
    AdvancedAttack advanced;
    std::vector<CancelRoute> cancels;
    std::string id;
    std::string moveset;
    std::string animation;
    ResourceGate resource;
    bool airborne_script = false;
    int minimum_combo = 0, maximum_combo = 0;
    AttackContext required_context = AttackContext::Any;
    std::string required_state;
    std::string lua_condition;
    bool operator==(const Attack&) const = default;
    int length() const { return startup + active + recovery; }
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
    std::vector<Attack> attacks = std::vector<Attack>(action_names.size());
    std::array<int, 4> attack_priority{0, 1, 2, 3};
    SpriteAppearance sprite_appearance;
    int meter_max = 0, meter_start = 0, wake_up = 0;
    std::vector<Command> commands;
    bool button_fallback = true;
    int combo_decay = 0, combo_minimum = 20;
    ScriptDefinition script;
    GameplayDefinition gameplay;
    std::vector<NamedAnimation> custom_animations;
    std::string portrait;
    bool operator==(const Character&) const = default;
};

std::string_view attack_id(const Character& character, MoveIndex attack);
MoveIndex attack_index(const Character& character, std::string_view id);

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
