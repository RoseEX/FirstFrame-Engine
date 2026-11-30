#pragma once
#include "simulation/character.hpp"
#include "simulation/input.hpp"
#include "simulation/stage.hpp"

#include <array>
#include <span>

namespace firstframe {

using PlayerInputs = std::array<InputFrame, 2>;
enum class RoundResult : std::uint8_t { Fighting, Player1, Player2, Draw };
inline constexpr std::uint8_t no_attack = 255;

struct FighterState {
    std::uint32_t id = 0;
    Fixed x, y, vertical_speed;
    Motion motion = Motion::Idle;
    bool face_right = true;
    std::uint64_t motion_tick = 0;
    InputState input;
    int health = 1000, stun = 0;
    std::uint8_t attack_slot = no_attack;
    bool attack_connected = false;
    Fixed knockback;
    bool operator==(const FighterState&) const = default;
};

struct MatchState {
    std::uint64_t tick = 0;
    std::uint32_t rng = 1;
    std::array<FighterState, 2> fighters;
    std::uint32_t round_ticks = 0;
    int hitstop = 0;
    RoundResult result = RoundResult::Fighting;
    bool operator==(const MatchState&) const = default;
};

enum class EventKind { MotionChanged, AnimationMarker, Hit, Blocked, RoundEnded };
struct MatchEvent {
    std::uint64_t tick;
    std::uint32_t actor;
    EventKind kind;
    Motion motion;
    std::size_t frame;
    std::string marker;
    int value = 0;
    bool operator==(const MatchEvent&) const = default;
};

struct TickEvents {
    std::array<MatchEvent, 7> items{};
    std::size_t count = 0;
    std::span<const MatchEvent> entries() const { return {items.data(), count}; }
};

class Match {
public:
    static constexpr int stage_left = -480;
    static constexpr int stage_right = 480;

    explicit Match(std::array<Character, 2> characters, InputRules rules = {}, std::uint32_t seed = 1,
        Stage stage = {});
    const MatchState& state() const { return state_; }
    const Character& character(std::size_t player) const { return characters_.at(player); }
    const Stage& stage() const { return stage_; }
    const AnimationFrame* frame(std::size_t player) const;
    const Attack* active_attack(std::size_t player) const;
    std::vector<WorldRect> collision_boxes(std::size_t player, BoxKind kind) const;

    TickEvents step(const PlayerInputs& inputs);
    std::uint32_t next_random();

    std::vector<std::uint8_t> snapshot() const;
    bool restore(std::span<const std::uint8_t> bytes);
    std::uint64_t checksum() const;

private:
    std::array<Character, 2> characters_;
    InputRules rules_;
    Stage stage_;
    MatchState state_;
};
}
