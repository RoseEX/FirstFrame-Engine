#pragma once
#include "simulation/commands.hpp"

namespace firstframe {
enum class AbilityKind : std::uint8_t {
    Dash, Backdash, AirDash, AirBackdash, Run, Jump, SuperJump, Crouch, CrouchWalk,
    AirRecovery, FastFall, Flight, Teleport, WallJump, Custom
};
inline constexpr std::array<std::string_view, 15> ability_kind_names{
    "Dash", "Backdash", "Air dash", "Air backdash", "Run / sprint", "Extra jump", "Super jump", "Crouch",
    "Crouch walk", "Air recovery", "Fast fall", "Flight", "Teleport", "Wall jump", "Custom"};

struct ResourceGate {
    std::string id;
    int cost = 0;
    bool operator==(const ResourceGate&) const = default;
};

struct ResourceDefinition {
    std::string id, name = "Resource";
    int maximum = 100, initial = 0, on_hit = 0;
    bool gauge = true;
    bool operator==(const ResourceDefinition&) const = default;
};

struct MovementAbility {
    std::string id, name = "Movement ability";
    AbilityKind kind = AbilityKind::Dash;
    bool enabled = true, allow_attacks = false, preserve_momentum = false;
    int speed = 8, vertical = 0, acceleration = 64, deceleration = 64, distance = 0;
    int startup = 0, duration = 10, recovery = 0, cooldown = 0, uses = 0;
    int attack_start = 0, attack_ticks = 1800;
    int gravity = 100, invulnerable_start = 0, invulnerable_ticks = 0;
    std::uint8_t clip = 0;
    std::string animation;
    AttackContext context = AttackContext::Any;
    std::string required_state;
    ResourceGate resource;
    std::string lua_condition;
    int length() const { return startup + duration + recovery; }
    bool operator==(const MovementAbility&) const = default;
};

struct StateDefinition {
    std::string id, name = "State", moveset;
    bool operator==(const StateDefinition&) const = default;
};

struct MovesetDefinition {
    std::string id, name = "Moveset";
    bool operator==(const MovesetDefinition&) const = default;
};

struct StateTransition {
    std::string id, from, to, action;
    AttackContext context = AttackContext::Any;
    int maximum_health = 10000, minimum_age = 0, priority = 0;
    ResourceGate resource;
    std::string lua_condition;
    bool operator==(const StateTransition&) const = default;
};

struct GameplayDefinition {
    bool walk = true, jump = true, crouch = true;
    std::string initial_state;
    std::string intro_cue, outro_cue;
    std::vector<ResourceDefinition> resources;
    std::vector<MovementAbility> abilities;
    std::vector<StateDefinition> states;
    std::vector<MovesetDefinition> movesets;
    std::vector<StateTransition> transitions;
    bool operator==(const GameplayDefinition&) const = default;
};

struct AbilityUsage {
    std::uint16_t cooldown = 0, spent = 0;
    bool operator==(const AbilityUsage&) const = default;
};

struct GameplayState {
    MoveIndex state = no_attack, ability = no_attack;
    std::uint32_t state_age = 0;
    std::uint16_t ability_frame = 0;
    std::int32_t velocity = 0, distance = 0;
    std::vector<std::uint16_t> resources;
    std::vector<AbilityUsage> usage;
    bool operator==(const GameplayState&) const = default;
};

template<class Definition>
MoveIndex gameplay_index(const std::vector<Definition>& definitions, std::string_view id) {
    if (!id.empty()) {
        for (MoveIndex index = 0; index < definitions.size(); ++index) {
            if (definitions[index].id == id) return index;
        }
    }
    return no_attack;
}
}
