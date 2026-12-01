#pragma once
#include "simulation/input.hpp"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace firstframe {

inline constexpr std::size_t max_commands = 32;
inline constexpr std::size_t max_motion_steps = 8;
inline constexpr std::size_t max_cancel_routes = 16;

struct Command {
    std::string id;
    std::string name = "New Command";
    std::uint8_t button = 0, target = 0;
    int priority = 0;
    std::vector<std::uint8_t> motion;
    int motion_ticks = 18, end_grace = 3;
    std::uint8_t charge_direction = 0;
    int charge_ticks = 45;
    bool operator==(const Command&) const = default;
};

struct CommandInput {
    static constexpr std::size_t capacity = 256;
    std::array<std::uint8_t, capacity> directions{};
    std::array<std::uint32_t, 4> matches{};
    std::uint16_t size = 0, cursor = 0;
    void record(std::uint8_t direction);
    std::uint8_t recent(std::size_t age) const;
    bool recognizes(const Command& command) const;
    bool operator==(const CommandInput&) const = default;
};

std::uint8_t numpad_direction(InputFrame input, bool face_right, InputRules rules);

enum class Confirm : std::uint8_t { None, Hit, Block };
enum class CancelCondition : std::uint8_t { Any, Hit, Block, HitOrBlock };
inline constexpr std::array<std::string_view, 4> cancel_condition_names{"Any", "Hit", "Block", "Hit or Block"};

struct CancelRoute {
    std::string id;
    std::uint8_t target = 1;
    int first = 0, ticks = 8;
    CancelCondition condition = CancelCondition::Hit;
    bool allows(std::uint8_t destination, std::uint64_t frame, Confirm confirm) const;
    bool operator==(const CancelRoute&) const = default;
};
}
