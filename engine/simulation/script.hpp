#pragma once
#include "simulation/input.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace firstframe {

inline constexpr int script_api_version = 1;
inline constexpr std::size_t max_script_source = 16384;
inline constexpr std::size_t max_script_name = 32;
inline constexpr std::size_t max_script_resources = 8;
struct Character;
struct GameplayState;
inline constexpr auto no_script_attack = std::uint32_t{0xffffffffu};
using ScriptName = std::array<char, max_script_name>;

std::string_view script_name(const ScriptName& name);
bool valid_script_name(std::string_view name);

struct ScriptDefinition {
    bool enabled = false, attacks = false, cinematics = false;
    std::string source;
    bool gameplay = false;
    bool operator==(const ScriptDefinition&) const = default;
};

enum class ScriptFault : std::uint8_t { None, InvalidSource, Runtime, Instructions, Memory, Unavailable };
std::string_view script_fault_message(ScriptFault fault);

struct ScriptResource {
    ScriptName name{};
    std::int32_t value = 0;
    bool operator==(const ScriptResource&) const = default;
};

struct ScriptState {
    ScriptName state{};
    std::uint32_t age = 0;
    std::array<ScriptResource, max_script_resources> resources{};
    ScriptFault fault = ScriptFault::None;
    bool operator==(const ScriptState&) const = default;
};

struct ScriptAttack {
    int damage = 0, stun = 0, knockback = 0;
    bool operator==(const ScriptAttack&) const = default;
};

enum class ScriptEvent { Tick, CinematicCondition, Cinematic, GameplayCondition, Movement };

struct ScriptContext {
    ScriptEvent event = ScriptEvent::Tick;
    std::uint32_t gameplay_tick = 0;
    std::uint32_t actor = 0, target = 0;
    int health = 0, opponent_health = 0, meter = 0;
    std::uint8_t direction = 5;
    InputFrame held, pressed;
    std::string_view motion, cue;
    const InputLayout* layout = nullptr;
    const Character* character = nullptr;
    const GameplayState* gameplay = nullptr;
};

struct ScriptResult {
    ScriptState state;
    std::uint32_t rng;
    std::uint32_t attack_slot = no_script_attack;
    ScriptAttack attack;
    ScriptName cue{};
    int delay = 0;
    bool condition = true;
    std::uint32_t movement = no_script_attack, state_change = no_script_attack, resource = no_script_attack;
    int resource_value = 0;
};

bool scripting_available();
std::string validate_script(std::string_view source);
ScriptResult run_script(const ScriptDefinition& definition, const ScriptContext& context,
    const ScriptState& initial, std::uint32_t rng);
std::uint32_t advance_rng(std::uint32_t value);

}
