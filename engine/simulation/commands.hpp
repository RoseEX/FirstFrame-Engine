#pragma once
#include "simulation/input.hpp"

#include <array>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace firstframe {

inline constexpr std::size_t max_commands = 32;
inline constexpr std::size_t max_project_commands = 4096;
inline constexpr std::size_t max_motion_steps = 8;
inline constexpr std::size_t max_cancel_routes = 16;
using MoveIndex = std::uint32_t;
inline constexpr MoveIndex no_attack = std::numeric_limits<MoveIndex>::max();
enum class AttackContext : std::uint8_t { Legacy, Grounded, Standing, Crouching, Airborne, Landing, WakeUp, Wall, Any, Dash, Run };
inline constexpr std::array<std::string_view, 11> attack_context_names{
    "Legacy", "Grounded", "Standing", "Crouching", "Airborne", "Landing", "Wake up", "Wall", "Any", "Dash", "Run"};

inline constexpr std::uint8_t no_command_target = 255;

struct Command {
    std::string id;
    std::string name = "New Command";
    std::uint8_t button = 0, target = 0;
    int priority = 0;
    std::vector<std::uint8_t> motion;
    int motion_ticks = 18, end_grace = 3;
    std::uint8_t charge_direction = 0;
    int charge_ticks = 45;
    bool permissive = false;
    std::vector<std::string> actions;
    std::vector<std::string> sequence;
    std::string destination;
    std::string ability;
    AttackContext context = AttackContext::Legacy;
    std::string required_state;
    std::string required_ability;
    int buffer_ticks = 6;
    int chord_ticks = 0;
    int sequence_ticks = 10;
    std::string lua_condition;
    bool extended() const {
        return target == no_command_target || !actions.empty() || !sequence.empty() || !destination.empty() || !ability.empty() ||
            context != AttackContext::Legacy || !required_state.empty() || !required_ability.empty() ||
            buffer_ticks != 6 || chord_ticks != 0 || permissive || !lua_condition.empty();
    }
    bool operator==(const Command&) const = default;
};

struct CommandInput {
    static constexpr std::size_t capacity = 256;
    std::array<std::uint8_t, capacity> directions{};
    std::array<std::uint32_t, 4> matches{};
    std::vector<std::uint8_t> buffered;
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
    std::string destination;
    std::string ability;
    std::string lua_condition;
    bool allows(std::uint64_t frame, Confirm confirm) const;
    bool operator==(const CancelRoute&) const = default;
};
}
