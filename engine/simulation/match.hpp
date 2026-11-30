#pragma once
#include "simulation/character.hpp"
#include "simulation/input.hpp"

#include <array>
#include <span>

namespace firstframe {

using PlayerInputs = std::array<InputFrame, 2>;

struct FighterState {
    std::uint32_t id = 0;
    Fixed x, y, vertical_speed;
    Motion motion = Motion::Idle;
    bool face_right = true;
    std::uint64_t motion_tick = 0;
    InputState input;
    bool operator==(const FighterState&) const = default;
};

struct MatchState {
    std::uint64_t tick = 0;
    std::uint32_t rng = 1;
    std::array<FighterState, 2> fighters;
    bool operator==(const MatchState&) const = default;
};

enum class EventKind { MotionChanged, AnimationMarker };
struct MatchEvent {
    std::uint64_t tick;
    std::uint32_t actor;
    EventKind kind;
    Motion motion;
    std::size_t frame;
    std::string marker;
    bool operator==(const MatchEvent&) const = default;
};

struct TickEvents {
    std::array<MatchEvent, 4> items{};
    std::size_t count = 0;
    std::span<const MatchEvent> entries() const { return {items.data(), count}; }
};

class Match {
public:
    static constexpr int stage_left = -480;
    static constexpr int stage_right = 480;

    explicit Match(std::array<Character, 2> characters, InputRules rules = {}, std::uint32_t seed = 1);
    const MatchState& state() const { return state_; }
    const Character& character(std::size_t player) const { return characters_.at(player); }

    TickEvents step(const PlayerInputs& inputs);
    std::uint32_t next_random();

    std::vector<std::uint8_t> snapshot() const;
    bool restore(std::span<const std::uint8_t> bytes);
    std::uint64_t checksum() const;

private:
    std::array<Character, 2> characters_;
    InputRules rules_;
    MatchState state_;
};
}
