#include "simulation/match.hpp"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <limits>
#include <utility>

namespace firstframe {
namespace {
constexpr Fixed zero{}, ceiling_height = Fixed::pixels(4096);
constexpr Rect default_push{-12, 0, 24, 80};

void set_motion(FighterState& fighter, Motion motion) {
    if (fighter.motion != motion) {
        fighter.motion_tick = 0;
    }
    fighter.motion = motion;
}

void advance(std::uint64_t& tick) {
    if (tick != std::numeric_limits<std::uint64_t>::max()) {
        ++tick;
    }
}

WorldRect body(const AnimationFrame* frame, const FighterState& fighter) {
    WorldRect bounds{};
    bool authored = false;
    if (frame) {
        for (const auto& box : frame->boxes) {
            if (box.kind != BoxKind::Push) {
                continue;
            }
            const auto world = place_box(box.rect, fighter.x, fighter.y, fighter.face_right);
            if (!authored) {
                bounds = world;
                authored = true;
            } else {
                bounds.left = std::min(bounds.left, world.left);
                bounds.right = std::max(bounds.right, world.right);
                bounds.bottom = std::min(bounds.bottom, world.bottom);
                bounds.top = std::max(bounds.top, world.top);
            }
        }
    }
    return authored ? bounds : place_box(default_push, fighter.x, fighter.y, fighter.face_right);
}

Motion move_actor(FighterState& fighter, const Character& character, InputRules rules,
    const Stage& stage, bool locked, int gravity = 100) {
    const auto floor = Fixed::pixels(stage.ground);
    const auto ceiling = floor + ceiling_height;
    const auto input = fighter.input.held();
    const int horizontal = facing_horizontal(input, fighter.face_right, rules.horizontal);
    const int vertical = axis(input, Control::Down, Control::Up, rules.vertical);
    const auto& move = character.movement;
    const bool grounded = fighter.y == floor && fighter.vertical_speed <= zero;
    const bool launch = !locked && character.gameplay.jump && grounded && vertical > 0 &&
        fighter.input.pressed().has(Control::Up) && move.jump > zero;

    if (!locked && character.gameplay.walk && horizontal != 0 && (!grounded || vertical >= 0 || !character.gameplay.crouch)) {
        const auto speed = horizontal > 0 ? move.forward : zero - move.backward;
        fighter.x = fighter.x + (fighter.face_right ? speed : zero - speed);
    }
    if (launch) {
        fighter.vertical_speed = move.jump;
    }
    if (!grounded || launch) {
        fighter.y = std::clamp(fighter.y + fighter.vertical_speed, floor, ceiling);
        const auto gravity_step = Fixed::raw(static_cast<std::int32_t>(std::int64_t(move.gravity.bits()) * gravity / 100));
        fighter.vertical_speed = fighter.vertical_speed - gravity_step;
        if (fighter.y == ceiling) {
            fighter.vertical_speed = std::min(fighter.vertical_speed, zero);
        }
        if (fighter.y == floor) {
            fighter.vertical_speed = {};
            return Motion::Land;
        }
        return launch || fighter.vertical_speed > zero ? Motion::Jump : Motion::Fall;
    }
    if (vertical < 0 && character.gameplay.crouch) {
        return Motion::Crouch;
    }
    if (horizontal != 0 && character.gameplay.walk) {
        return horizontal > 0 ? Motion::Forward : Motion::Backward;
    }
    return Motion::Idle;
}

void bound_actor(FighterState& actor, const AnimationFrame* frame, const Stage& stage) {
    const auto box = body(frame, actor);
    const auto left = Fixed::pixels(stage.left);
    const auto right = Fixed::pixels(stage.right);
    const auto min = std::max(left, left - (box.left - actor.x));
    const auto max = std::min(right, right - (box.right - actor.x));
    actor.x = min <= max ? std::clamp(actor.x, min, max) : std::clamp(actor.x, left, right);
}

void resolve_push(FighterState& left, FighterState& right, const AnimationFrame* left_frame,
    const AnimationFrame* right_frame, const Stage& stage) {
    const auto a = body(left_frame, left);
    const auto b = body(right_frame, right);
    const auto overlap = a.right - b.left;
    if (overlap <= zero || a.bottom >= b.top || b.bottom >= a.top) {
        return;
    }
    const auto space_left = std::max(zero, std::min(a.left, left.x) - Fixed::pixels(stage.left));
    const auto space_right = std::max(zero, Fixed::pixels(stage.right) - std::max(b.right, right.x));
    auto move_left = std::min(space_left, Fixed::raw(overlap.bits() / 2));
    const auto move_right = std::min(space_right, overlap - move_left);
    move_left = std::min(space_left, overlap - move_right);
    left.x = left.x - move_left;
    right.x = right.x + move_right;
}

const Animation& current_clip(const Character& character, const FighterState& actor) {
    std::string_view custom;
    auto motion = actor.motion;
    if (actor.attack_slot != no_attack) {
        const auto& attack = character.attacks[actor.attack_slot];
        custom = attack.animation;
        motion = attack.clip;
    } else if (actor.gameplay.ability != no_attack) {
        const auto& ability = character.gameplay.abilities[actor.gameplay.ability];
        custom = ability.animation;
        motion = static_cast<Motion>(ability.clip);
    }
    const auto index = gameplay_index(character.custom_animations, custom);
    if (index != no_attack && !character.custom_animations[index].clip.frames.empty())
        return character.custom_animations[index].clip;
    return animation_for(character, motion);
}

constexpr std::uint8_t input_buffer_ticks = 6;

InputBits command_inputs(const Command& command, const InputLayout& layout) {
    if (command.actions.empty()) {
        if (command.button >= legacy_action_ids.size()) return 0;
        const auto control = find_action(layout, legacy_action_ids[command.button]);
        return control ? bit(*control) : 0;
    }
    InputBits mask = 0;
    for (const auto& action : command.actions) {
        const auto control = find_action(layout, action);
        if (!control) return 0;
        mask |= bit(*control);
    }
    return mask;
}

bool sequence_matches(const Command& command, const InputState& input, const InputLayout& layout) {
    auto age = 1u;
    for (auto action = command.sequence.rbegin(); action != command.sequence.rend(); ++action) {
        const auto control = find_action(layout, *action);
        if (!control) return false;
        const auto bitmask = bit(*control);
        while (age <= static_cast<unsigned>(command.sequence_ticks) &&
            (input.history[age].bits & ~input.history[age + 1].bits & bitmask) == 0) ++age;
        if (age > static_cast<unsigned>(command.sequence_ticks)) return false;
        ++age;
    }
    return true;
}

void sample_commands(FighterState& fighter, const Character& character, InputRules rules,
    const InputLayout& layout, bool actionable) {
    auto& history = fighter.commands;
    history.record(numpad_direction(fighter.input.held(), fighter.face_right, rules));
    const auto pressed = fighter.input.pressed();
    for (std::size_t button = 0; button < history.matches.size(); ++button) {
        if (pressed.has(default_action_priority[button])) {
            std::uint32_t matches = 0;
            for (std::size_t i = 0; i < std::min(character.commands.size(), max_commands); ++i) {
                const auto& command = character.commands[i];
                if (layout.empty() && !command.extended() && command.button == button && history.recognizes(command)) {
                    matches |= std::uint32_t{1} << i;
                }
            }
            history.matches[button] = matches;
        } else if (fighter.input.action_ages[button] >= input_buffer_ticks) {
            history.matches[button] = 0;
        }
    }
    for (std::size_t index = 0; index < history.buffered.size(); ++index) {
        const auto& command = character.commands[index];
        auto& remaining = history.buffered[index];
        if (actionable && remaining) --remaining;
        if (layout.empty() && index < max_commands && !command.extended()) continue;
        const auto inputs = command_inputs(command, layout);
        if ((pressed.bits & inputs) == 0 || (fighter.input.held().bits & inputs) != inputs) continue;
        InputBits edges = 0;
        for (int age = 0; age <= command.chord_ticks && age + 1 < InputState::history_size; ++age) {
            edges |= fighter.input.history[age].bits & ~fighter.input.history[age + 1].bits;
        }
        if ((edges & inputs) == inputs && history.recognizes(command) && sequence_matches(command, fighter.input, layout)) {
            remaining = static_cast<std::uint8_t>(command.buffer_ticks);
        }
    }
}

bool is_cancel(const FighterState& fighter, const Character& character) {
    return fighter.attack_slot != no_attack &&
        fighter.motion_tick < static_cast<unsigned>(character.attacks[fighter.attack_slot].length() - 1);
}

bool attack_context(const FighterState& fighter, const Character& character, const Stage& stage, AttackContext context) {
    const bool floor = fighter.y == Fixed::pixels(stage.ground) && fighter.vertical_speed <= zero;
    const bool duck = (fighter.commands.recent(0) >= 1 && fighter.commands.recent(0) <= 3) ||
        (fighter.gameplay.ability != no_attack && fighter.motion == Motion::Crouch);
    if (fighter.wake > 0) return context == AttackContext::WakeUp;
    switch (context) {
    case AttackContext::Legacy:
    case AttackContext::Grounded: return floor;
    case AttackContext::Standing: return floor && !duck;
    case AttackContext::Crouching: return floor && duck;
    case AttackContext::Airborne: return !floor;
    case AttackContext::Landing: return fighter.motion == Motion::Land;
    case AttackContext::WakeUp: return fighter.motion == Motion::WakeUp;
    case AttackContext::Wall: return fighter.x <= Fixed::pixels(stage.left + 12) ||
        fighter.x >= Fixed::pixels(stage.right - 12);
    case AttackContext::Any: return true;
    case AttackContext::Dash:
    case AttackContext::Run:
        if (fighter.gameplay.ability == no_attack) return false;
        const auto kind = character.gameplay.abilities[fighter.gameplay.ability].kind;
        return context == AttackContext::Run ? kind == AbilityKind::Run :
            kind == AbilityKind::Dash || kind == AbilityKind::Backdash ||
            kind == AbilityKind::AirDash || kind == AbilityKind::AirBackdash;
    }
    return false;
}

bool resource_available(const FighterState& fighter, const Character& character, const ResourceGate& gate) {
    if (gate.id.empty()) return true;
    const auto index = gameplay_index(character.gameplay.resources, gate.id);
    return index != no_attack && fighter.gameplay.resources[index] >= gate.cost;
}

void spend(FighterState& fighter, const Character& character, const ResourceGate& gate) {
    if (!gate.id.empty()) fighter.gameplay.resources[gameplay_index(character.gameplay.resources, gate.id)] -= gate.cost;
}

std::string_view current_state(const FighterState& fighter, const Character& character) {
    return fighter.gameplay.state == no_attack ? script_name(fighter.script.state) :
        std::string_view(character.gameplay.states[fighter.gameplay.state].id);
}

template<class Condition>
void transition_state(FighterState& fighter, const Character& character, const Stage& stage, const InputLayout& layout,
    const Condition& condition) {
    auto& state = fighter.gameplay;
    const StateTransition* chosen = nullptr;
    for (const auto& rule : character.gameplay.transitions) {
        const auto action = find_action(layout, rule.action);
        if ((!rule.action.empty() && (!action || !fighter.input.pressed().has(*action))) ||
            (!rule.from.empty() && rule.from != current_state(fighter, character)) ||
            rule.to == current_state(fighter, character) || fighter.health > rule.maximum_health ||
            state.state_age < static_cast<unsigned>(rule.minimum_age) ||
            !attack_context(fighter, character, stage, rule.context) ||
            !resource_available(fighter, character, rule.resource) || !condition(rule.lua_condition)) continue;
        if (!chosen || rule.priority < chosen->priority) chosen = &rule;
    }
    if (chosen) {
        state.state = gameplay_index(character.gameplay.states, chosen->to);
        state.state_age = 0;
        spend(fighter, character, chosen->resource);
    } else if (state.state != no_attack && state.state_age != std::numeric_limits<std::uint32_t>::max()) {
        ++state.state_age;
    }
}

void end_ability(GameplayState& state) {
    state.ability = no_attack;
    state.ability_frame = 0;
    state.velocity = state.distance = 0;
}

template<class Condition>
bool start_attack(FighterState& fighter, const Character& character, TickEvents& events, std::uint64_t tick,
    const ScriptResult& script, const Stage& stage, const InputLayout& layout, const Condition& condition, int combo,
    std::vector<CommandFeedback>& feedback) {
    feedback.clear();
    if (fighter.down || fighter.attack_fresh ||
        fighter.attack_generation == std::numeric_limits<std::uint64_t>::max()) return false;
    const bool cancel = is_cancel(fighter, character);
    const auto permitted = [&](MoveIndex slot) {
        if (slot >= character.attacks.size()) return false;
        const auto& attack = character.attacks[slot];
        const auto& state = fighter.gameplay;
        const auto allows_attack = [&] {
            if (state.ability == no_attack) return true;
            const auto& ability = character.gameplay.abilities[state.ability];
            const int frame = std::max(0, static_cast<int>(state.ability_frame) - 1);
            return ability.allow_attacks && frame >= ability.attack_start && frame - ability.attack_start < ability.attack_ticks;
        };
        if (fighter.stun || !attack.enabled || fighter.meter < attack.advanced.meter_cost ||
            combo < attack.minimum_combo || (attack.maximum_combo != 0 && combo > attack.maximum_combo) ||
            (attack.required_context != AttackContext::Any &&
                !attack_context(fighter, character, stage, attack.required_context)) ||
            (!attack.required_state.empty() && current_state(fighter, character) != attack.required_state) ||
            !resource_available(fighter, character, attack.resource) ||
            (!attack.moveset.empty() && (state.state == no_attack ||
                character.gameplay.states[state.state].moveset != attack.moveset)) ||
            !allows_attack() ||
            !condition(attack.lua_condition)) {
            return false;
        }
        return !cancel || std::ranges::any_of(character.attacks[fighter.attack_slot].cancels,
            [&](const CancelRoute& route) {
                if (!route.ability.empty()) return false;
                const auto destination = route.destination.empty() ? route.target : attack_index(character, route.destination);
                return destination == slot && route.allows(fighter.motion_tick, fighter.confirm) && condition(route.lua_condition);
            });
    };
    const auto permits_ability = [&](MoveIndex index) {
        if (index >= character.gameplay.abilities.size() || fighter.gameplay.ability != no_attack || fighter.wake) return false;
        const auto& ability = character.gameplay.abilities[index];
        const auto usage = fighter.gameplay.usage[index];
        if ((fighter.stun > 0 && ability.kind != AbilityKind::AirRecovery) ||
            !ability.enabled || usage.cooldown || (ability.uses && usage.spent >= ability.uses) ||
            !attack_context(fighter, character, stage, ability.context) ||
            (!ability.required_state.empty() && ability.required_state != current_state(fighter, character)) ||
            !resource_available(fighter, character, ability.resource) || !condition(ability.lua_condition)) return false;
        return !cancel || std::ranges::any_of(character.attacks[fighter.attack_slot].cancels, [&](const CancelRoute& route) {
            return route.ability == ability.id && route.allows(fighter.motion_tick, fighter.confirm) &&
                condition(route.lua_condition);
        });
    };

    const Command* chosen = nullptr;
    MoveIndex slot = no_attack, ability_index = no_attack;
    for (std::size_t i = 0; i < character.commands.size(); ++i) {
        const auto& command = character.commands[i];
        const bool legacy = layout.empty() && i < max_commands && !command.extended();
        const bool buffered = legacy ? i < max_commands && command.button < fighter.commands.matches.size() &&
            fighter.input.action_ages[command.button] < input_buffer_ticks &&
            (fighter.commands.matches[command.button] & (std::uint32_t{1} << i)) != 0 :
            i < fighter.commands.buffered.size() && fighter.commands.buffered[i] != 0;
        if (!buffered) continue;
        const auto target = !command.destination.empty() ? attack_index(character, command.destination) :
            command.target == no_command_target ? no_attack : static_cast<MoveIndex>(command.target);
        const auto ability = gameplay_index(character.gameplay.abilities, command.ability);
        std::string_view status;
        if (target == no_attack && command.ability.empty()) status = "No destination assigned";
        else if (chosen && command.priority >= chosen->priority) status = "Lower priority";
        else if (!attack_context(fighter, character, stage, command.context)) status = "Wrong movement context";
        else if (!command.required_state.empty() && current_state(fighter, character) != command.required_state)
            status = "Required character state is inactive";
        else if (!command.required_ability.empty() && (fighter.gameplay.ability == no_attack ||
            character.gameplay.abilities[fighter.gameplay.ability].id != command.required_ability))
            status = "Required movement ability is inactive";
        else if (!condition(command.lua_condition)) status = "Lua condition declined";
        else if (!(command.ability.empty() ? permitted(target) : permits_ability(ability)))
            status = "Unavailable move, resource, cooldown, or cancel window";
        else {
            status = "Eligible";
            chosen = &command;
            slot = target;
            ability_index = ability;
        }
        feedback.push_back({i, status});
    }
    InputBits consumed = 0;
    const bool scripted = script.attack_slot != no_script_attack && permitted(script.attack_slot) &&
        attack_context(fighter, character, stage,
            character.attacks[script.attack_slot].airborne_script ? AttackContext::Any : AttackContext::Legacy);
    if (scripted) {
        chosen = nullptr;
        ability_index = no_attack;
        slot = script.attack_slot;
        const auto button = find_action(layout, attack_id(character, slot));
        if (button) consumed = bit(*button);
    } else if (script.movement != no_attack && permits_ability(script.movement)) {
        chosen = nullptr;
        ability_index = script.movement;
        slot = no_attack;
    } else if (chosen) {
        consumed = command_inputs(*chosen, layout);
    } else if (character.button_fallback && attack_context(fighter, character, stage, AttackContext::Legacy)) {
        for (const auto candidate : character.attack_priority) {
            const auto button = find_action(layout, legacy_action_ids[candidate]);
            if (button && fighter.input.action_ages[static_cast<std::size_t>(*button) - direction_count] <
                input_buffer_ticks && permitted(static_cast<MoveIndex>(candidate))) {
                slot = static_cast<MoveIndex>(candidate);
                consumed = bit(*button);
                break;
            }
        }
    }
    if (slot == no_attack && ability_index == no_attack) {
        return false;
    }
    for (auto& entry : feedback) {
        if (&character.commands[entry.command] == chosen) entry.status = "Selected";
        else if (entry.status == "Eligible") entry.status = "Superseded";
    }
    if (cancel) {
        const auto previous = fighter.attack_slot;
        const auto target = ability_index == no_attack ? character.attacks[slot].name :
            character.gameplay.abilities[ability_index].name;
        events.items[events.count++] = {tick, fighter.id, EventKind::AttackCanceled, Motion::Attacking,
            static_cast<std::size_t>(fighter.motion_tick),
            ability_index == no_attack && slot < action_names.size() && previous < action_names.size() ?
                std::string(attack_id(character, previous)) + " -> " + std::string(attack_id(character, slot)) :
                character.attacks[previous].name + " -> " + target,
            ability_index == no_attack ? static_cast<int>(slot) : -1, 0,
            fighter.attack_generation + (ability_index == no_attack)};
    }
    if (chosen) {
        events.items[events.count++] = {tick, fighter.id, EventKind::CommandMatched, Motion::Attacking,
            0, chosen->name, ability_index == no_attack ? static_cast<int>(slot) : -1, 0,
            fighter.attack_generation + (ability_index == no_attack)};
    }
    for (std::size_t button = 0; button < action_capacity; ++button) {
        if ((consumed & bit(action_control(button))) == 0) continue;
        fighter.input.consume(action_control(button));
        if (button < fighter.commands.matches.size()) fighter.commands.matches[button] = 0;
    }
    for (std::size_t i = 0; i < fighter.commands.buffered.size(); ++i) {
        if (consumed & command_inputs(character.commands[i], layout)) fighter.commands.buffered[i] = 0;
    }
    if (ability_index != no_attack) {
        const auto& ability = character.gameplay.abilities[ability_index];
        auto& gameplay = fighter.gameplay;
        gameplay.ability = ability_index;
        gameplay.ability_frame = 0;
        auto& usage = gameplay.usage[ability_index];
        usage.cooldown = static_cast<std::uint16_t>(ability.cooldown);
        if (ability.uses) ++usage.spent;
        spend(fighter, character, ability.resource);
        if (!ability.preserve_momentum) {
            fighter.vertical_speed = {};
            gameplay.velocity = 0;
        }
        if (ability.kind == AbilityKind::AirRecovery) {
            fighter.stun = 0;
            fighter.knockback = {};
        }
        fighter.clear_attack();
        fighter.motion_tick = 0;
        fighter.motion = Motion::Forward;
        return false;
    }
    const auto& attack = character.attacks[slot];
    ++fighter.attack_generation;
    if (fighter.gameplay.ability != no_attack) {
        const bool carry = character.gameplay.abilities[fighter.gameplay.ability].preserve_momentum;
        const auto velocity = fighter.gameplay.velocity;
        if (!carry) fighter.vertical_speed = {};
        end_ability(fighter.gameplay);
        if (carry) fighter.gameplay.velocity = velocity;
    }
    spend(fighter, character, attack.resource);
    fighter.wake = 0;
    fighter.attack_slot = slot;
    fighter.attack_connected = false;
    fighter.attack_fresh = true;
    fighter.confirm = Confirm::None;
    fighter.scripted_attack = scripted ? std::optional{script.attack} : std::nullopt;
    fighter.armor = attack.advanced.armor_hits;
    fighter.meter -= attack.advanced.meter_cost;
    fighter.motion_tick = 0;
    set_motion(fighter, Motion::Attacking);
    return true;
}

void advance_ability(FighterState& fighter, const Character& character, const Stage& stage, InputRules rules) {
    auto& state = fighter.gameplay;
    const auto& ability = character.gameplay.abilities[state.ability];
    const int frame = state.ability_frame++;
    const bool active = frame >= ability.startup && frame < ability.startup + ability.duration;
    const bool first = frame == ability.startup;
    const bool back = ability.kind == AbilityKind::Backdash || ability.kind == AbilityKind::AirBackdash;
    const auto sign = (fighter.face_right != back) ? 1 : -1;
    const int desired = active ? ability.speed * sign : 0;
    const int acceleration = active ? ability.acceleration : ability.deceleration;
    const auto delta = std::clamp(Fixed::pixels(desired).bits() - state.velocity,
        -Fixed::pixels(acceleration).bits(), Fixed::pixels(acceleration).bits());
    state.velocity += delta;
    int step = state.velocity;
    if (ability.kind == AbilityKind::Teleport) step = first ? Fixed::pixels(ability.distance * sign).bits() : 0;
    else if (ability.distance != 0) {
        const int remaining = std::max(0, Fixed::pixels(ability.distance).bits() - state.distance);
        step = std::clamp(step, -remaining, remaining);
        state.distance += std::abs(step);
    }
    fighter.x = fighter.x + Fixed::raw(step);
    if (first || (active && ability.kind == AbilityKind::Flight)) {
        if (ability.vertical != 0) fighter.vertical_speed = Fixed::pixels(ability.vertical);
    }
    if (fighter.y == Fixed::pixels(stage.ground) && fighter.vertical_speed < zero) fighter.vertical_speed = {};
    const auto motion = move_actor(fighter, character, rules, stage, true, ability.gravity);
    if (motion == Motion::Jump || motion == Motion::Fall || motion == Motion::Land) fighter.motion = motion;
    else if (ability.kind == AbilityKind::Crouch || ability.kind == AbilityKind::CrouchWalk) fighter.motion = Motion::Crouch;
    else fighter.motion = back ? Motion::Backward : Motion::Forward;
}

void advance_fighter(FighterState& fighter, const Character& character, const Stage& stage,
    InputRules rules, bool first_tick) {
    if (fighter.attack_fresh) {
        fighter.attack_fresh = false;
        fighter.x = fighter.x + Fixed::raw(fighter.gameplay.velocity);
        if (fighter.y > Fixed::pixels(stage.ground) || fighter.vertical_speed > zero) {
            move_actor(fighter, character, rules, stage, true);
        }
        return;
    }
    if (!first_tick) {
        advance(fighter.motion_tick);
    }
    if (fighter.gameplay.ability != no_attack) {
        advance_ability(fighter, character, stage, rules);
        return;
    }
    if (fighter.down > 0) {
        set_motion(fighter, Motion::Knockdown);
        const bool grounded = fighter.y == Fixed::pixels(stage.ground) && fighter.vertical_speed <= zero;
        fighter.x = fighter.x + fighter.knockback;
        fighter.knockback = fighter.knockback * Fixed::raw(49152);
        move_actor(fighter, character, rules, stage, true);
        if (grounded && --fighter.down == 0) {
            fighter.knockback = {};
        }
        return;
    }
    if (fighter.wake > 0) {
        set_motion(fighter, Motion::WakeUp);
        --fighter.wake;
        return;
    }
    if (fighter.stun > 0) {
        --fighter.stun;
        fighter.x = fighter.x + fighter.knockback;
        fighter.knockback = fighter.stun == 0 ? zero
            : fighter.knockback * Fixed::raw(49152); // 3/4 velocity per tick.
        move_actor(fighter, character, rules, stage, true);
        return;
    }
    fighter.x = fighter.x + fighter.knockback; // A zero-stun hit can still displace its target.
    fighter.knockback = {};
    if (fighter.attack_slot != no_attack) {
        if (fighter.motion_tick < static_cast<unsigned>(character.attacks[fighter.attack_slot].length())) {
            fighter.x = fighter.x + Fixed::raw(fighter.gameplay.velocity);
            if (fighter.y > Fixed::pixels(stage.ground) || fighter.vertical_speed > zero) {
                move_actor(fighter, character, rules, stage, true);
            }
            return;
        }
        fighter.clear_attack();
        fighter.gameplay.velocity = 0;
    }
    set_motion(fighter, move_actor(fighter, character, rules, stage, false));
}

void emit_animation(TickEvents& events, std::uint64_t tick, const FighterState& actor,
    const Character& character, bool changed) {
    const auto& clip = current_clip(character, actor);
    const auto frame = sample(clip, actor.motion_tick);
    if (changed) {
        events.items[events.count++] = {tick, actor.id, EventKind::MotionChanged, actor.motion, frame.index, {}};
    }
    if (frame.entered && !clip.frames[frame.index].marker.empty()) {
        events.items[events.count++] = {tick, actor.id, EventKind::AnimationMarker,
            actor.motion, frame.index, clip.frames[frame.index].marker};
    }
}

RoundResult resolve_round(const MatchState& state, const std::array<Character, 2>& characters, const Stage& stage,
    unsigned tick_rate) {
    const auto a = state.fighters[0].health;
    const auto b = state.fighters[1].health;
    if (a == 0 || b == 0) {
        if (a == b) {
            return RoundResult::Draw;
        }
        return a > b ? RoundResult::Player1 : RoundResult::Player2;
    }
    if (stage.round_seconds == 0 || state.round_ticks < static_cast<unsigned>(stage.round_seconds) * tick_rate) {
        return RoundResult::Fighting;
    }
    const auto score_a = std::int64_t(a) * characters[1].max_health;
    const auto score_b = std::int64_t(b) * characters[0].max_health;
    if (score_a == score_b) {
        return RoundResult::Draw;
    }
    return score_a > score_b ? RoundResult::Player1 : RoundResult::Player2;
}

void prepare_character(Character& character) {
    auto& attacks = character.attacks;
    if (attacks.size() > action_names.size())
        std::ranges::sort(std::span(attacks).subspan(action_names.size()), {}, &Attack::id);
    auto& gameplay = character.gameplay;
    std::ranges::sort(gameplay.resources, {}, &ResourceDefinition::id);
    std::ranges::sort(gameplay.abilities, {}, &MovementAbility::id);
    std::ranges::sort(gameplay.states, {}, &StateDefinition::id);
    std::ranges::sort(gameplay.transitions, {}, &StateTransition::id);
}

GameplayState initial_gameplay(const Character& character) {
    const auto& gameplay = character.gameplay;
    GameplayState state;
    state.usage.resize(gameplay.abilities.size());
    state.state = gameplay_index(gameplay.states, gameplay.initial_state);
    for (const auto& resource : gameplay.resources) state.resources.push_back(resource.initial);
    return state;
}
}

Match::Match(std::array<Character, 2> characters, InputRules rules, std::uint32_t seed, Stage stage, InputLayout layout,
    unsigned tick_rate, TagRules tag, ReserveLineups reserves)
    : characters_(std::move(characters)), reserves_(std::move(reserves)), tag_(std::move(tag)),
      rules_(rules), stage_(std::move(stage)), layout_(std::move(layout)),
      tick_rate_(tick_rate) {
    if (tick_rate < min_tick_rate || tick_rate > max_tick_rate) throw std::invalid_argument("Unsupported tick rate.");
    if (layout_.size() > action_capacity) throw std::invalid_argument("Too many logical input actions.");
    if (tag_.enabled) {
        if (tag_.size < 2 || tag_.size > static_cast<int>(max_team_members) ||
            tag_.cooldown < 0 || tag_.cooldown > max_tag_cooldown ||
            std::ranges::any_of(reserves_, [&](const auto& side) { return side.size() + 1 != team_size(); }))
            throw std::invalid_argument("Invalid tag team configuration.");
        if (tag_.manual) {
            tag_control_ = find_action(layout_, tag_.action);
            if (!tag_control_) throw std::invalid_argument("The tag action is missing from the match input layout.");
        }
    }
    extended_ = tag_.enabled || !layout_.empty() || std::ranges::any_of(characters_, [](const Character& character) {
        return character.attacks.size() > action_names.size() || character.gameplay != GameplayDefinition{} ||
            character.commands.size() > max_commands || std::ranges::any_of(character.commands, &Command::extended) ||
            std::ranges::any_of(character.attacks, [](const Attack& attack) {
                return attack.airborne_script || !attack.animation.empty() || !attack.lua_condition.empty() ||
                    attack.minimum_combo || attack.maximum_combo;
            });
    });
    state_.rng = seed == 0 ? 1 : seed;
    for (std::size_t i = 0; i < state_.fighters.size(); ++i) {
        auto& fighter = state_.fighters[i];
        auto& lead = characters_[i];
        prepare_character(lead);
        meter_max_[i] = lead.meter_max;
        if (tag_.enabled) {
            for (std::size_t member = 1; member < team_size(); ++member) {
                auto& reserve = reserves_[i][member - 1];
                prepare_character(reserve);
                state_.teams[i].bench[member] = {reserve.max_health, {}, initial_gameplay(reserve)};
                meter_max_[i] = std::max(meter_max_[i], reserve.meter_max);
            }
        }
        fighter.id = static_cast<std::uint32_t>(i + 1);
        fighter.x = Fixed::pixels(stage_.spawn[i]);
        fighter.y = Fixed::pixels(stage_.ground);
        fighter.face_right = (i == 0) == (stage_.spawn[0] <= stage_.spawn[1]);
        fighter.health = characters_[i].max_health;
        fighter.meter = characters_[i].meter_start;
        const auto& gameplay = lead.gameplay;
        fighter.gameplay = initial_gameplay(lead);
        if (valid_script_name(gameplay.intro_cue)) {
            ScriptName name{};
            std::ranges::copy(gameplay.intro_cue, name.begin());
            queue_cue(i, no_attack, 0, name);
        }
        if (extended_) fighter.commands.buffered.resize(characters_[i].commands.size());
    }
}

const Character& Match::team_character(std::size_t player, std::size_t member) const {
    return member == 0 ? characters_.at(player) : reserves_.at(player).at(member - 1);
}

int Match::member_health(std::size_t player, std::size_t member) const {
    const auto& team = state_.teams.at(player);
    return member == team.active ? state_.fighters.at(player).health : team.bench.at(member).health;
}

bool Match::tag_ready(std::size_t player) const {
    if (!tag_control_ || state_.result != RoundResult::Fighting || state_.hitstop || state_.super_freeze)
        return false;
    const auto& team = state_.teams.at(player);
    const auto& actor = state_.fighters.at(player);
    return actor.health && !team.cooldown && actor.y == Fixed::pixels(stage_.ground) &&
        actor.vertical_speed == zero && !actor.stun && !actor.down && !actor.wake &&
        actor.attack_slot == no_attack && actor.gameplay.ability == no_attack &&
        std::ranges::any_of(team.bench, [](const ReserveFighter& member) { return member.health > 0; });
}

bool Match::tag_in(std::size_t player, bool knockout, TickEvents& events) {
    auto& team = state_.teams[player];
    auto& fighter = state_.fighters[player];
    for (std::size_t offset = 1; offset < team_size(); ++offset) {
        const auto member = (team.active + offset) % team_size();
        if (!team.bench[member].health) continue;
        auto incoming = std::exchange(team.bench[member], {});
        end_ability(fighter.gameplay);
        team.bench[team.active] = {fighter.health, fighter.script, std::move(fighter.gameplay)};
        const auto previous = team.active;
        team.active = static_cast<std::uint8_t>(member);
        team.cooldown = static_cast<std::uint16_t>(tag_.cooldown);
        team.arrival_tick = state_.tick + (knockout && state_.tick != std::numeric_limits<std::uint64_t>::max());
        FighterState replacement;
        replacement.id = fighter.id;
        replacement.x = fighter.x;
        replacement.y = Fixed::pixels(stage_.ground);
        replacement.face_right = fighter.face_right;
        replacement.health = incoming.health;
        replacement.meter = fighter.meter;
        replacement.script = incoming.script;
        replacement.gameplay = std::move(incoming.gameplay);
        replacement.commands.buffered.resize(character(player).commands.size());
        fighter = std::move(replacement);
        feedback_[player].clear();
        for (auto& projectile : state_.projectiles) if (projectile.id && projectile.owner == player) projectile = {};
        for (auto& cue : state_.cues) if (cue.id && cue.owner == player) cue = {};
        events.items[events.count++] = {state_.tick, fighter.id, EventKind::Tagged, Motion::Idle,
            previous, character(player).name, static_cast<int>(member)};
        return true;
    }
    return false;
}

RoundResult Match::tag_round_result() const {
    const auto& fighters = state_.fighters;
    if (!fighters[0].health || !fighters[1].health) {
        if (fighters[0].health == fighters[1].health) return RoundResult::Draw;
        return fighters[0].health ? RoundResult::Player1 : RoundResult::Player2;
    }
    if (!stage_.round_seconds || state_.round_ticks < static_cast<unsigned>(stage_.round_seconds) * tick_rate_)
        return RoundResult::Fighting;
    std::array<std::int64_t, 2> remaining{}, maximum{};
    for (std::size_t player = 0; player < fighters.size(); ++player) {
        for (std::size_t member = 0; member < team_size(); ++member) {
            remaining[player] += member_health(player, member);
            maximum[player] += team_character(player, member).max_health;
        }
    }
    const auto a = remaining[0] * maximum[1], b = remaining[1] * maximum[0];
    return a == b ? RoundResult::Draw : a > b ? RoundResult::Player1 : RoundResult::Player2;
}

const AnimationFrame* Match::frame(std::size_t player) const {
    const auto& actor = state_.fighters.at(player);
    const auto& clip = current_clip(character(player), actor);
    return clip.frames.empty() ? nullptr : &clip.frames[sample(clip, actor.motion_tick).index];
}

const Attack* Match::active_attack(std::size_t player) const {
    const auto& fighter = state_.fighters.at(player);
    if (fighter.attack_slot == no_attack || fighter.attack_fresh) {
        return nullptr;
    }
    const auto& attack = character(player).attacks[fighter.attack_slot];
    const auto tick = fighter.motion_tick;
    return tick >= static_cast<unsigned>(attack.startup) &&
        tick < static_cast<unsigned>(attack.startup + attack.active) ? &attack : nullptr;
}

std::vector<WorldRect> Match::collision_boxes(std::size_t player, BoxKind kind) const {
    const auto& actor = state_.fighters.at(player);
    const auto* animation_frame = frame(player);
    std::vector<WorldRect> result;
    auto add = [&](Rect rect) { result.push_back(place_box(rect, actor.x, actor.y, actor.face_right)); };
    if (kind == BoxKind::Hit || kind == BoxKind::Throw) {
        const auto* attack = active_attack(player);
        if (!attack || attack->advanced.kind == AttackKind::Projectile ||
            (kind == BoxKind::Throw) != (attack->advanced.kind == AttackKind::Throw)) {
            return result;
        }
        if (!attack->frame_hitboxes) {
            add(attack->hitbox);
            return result;
        }
    } else if (kind == BoxKind::Push) {
        result.push_back(body(animation_frame, actor));
        return result;
    }
    if (animation_frame) {
        for (const auto& box : animation_frame->boxes) {
            if (box.kind == kind) {
                add(box.rect);
            }
        }
    }
    if (result.empty() && kind == BoxKind::Hurt) {
        add({-12, 0, 24, actor.motion == Motion::Knockdown ? 24 : (actor.motion == Motion::Crouch ? 42 : 80)});
    }
    return result;
}

TickEvents Match::step(const PlayerInputs& inputs) {
    TickEvents events;
    if (state_.result != RoundResult::Fighting) {
        return events;
    }
    const bool frozen = state_.hitstop > 0 || state_.super_freeze > 0;
    auto& fighters = state_.fighters;
    std::array<bool, 2> tagged{};
    if (tag_.enabled) {
        for (std::size_t i = 0; i < fighters.size(); ++i) {
            auto& team = state_.teams[i];
            const bool held = tag_control_ && (inputs[i].bits & bit(*tag_control_));
            const bool was_held = std::exchange(team.tag_held, held);
            const bool pressed = held && !was_held;
            if (frozen) continue;
            if (team.cooldown) --team.cooldown;
            if (pressed && tag_ready(i))
                tagged[i] = tag_in(i, false, events);
        }
    }
    const bool first_is_left = fighters[0].x == fighters[1].x
        ? fighters[0].face_right : fighters[0].x < fighters[1].x;
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        auto& actor = fighters[i];
        if (!frozen && actor.attack_slot == no_attack && actor.gameplay.ability == no_attack) {
            actor.face_right = (i == 0) == first_is_left;
        }
        const auto gameplay_mask = input_mask(layout_) & ~(tag_control_ ? bit(*tag_control_) : InputBits{});
        const auto bits = tagged[i] ? InputBits{} : inputs[i].bits & gameplay_mask;
        actor.input.record({bits}, !frozen);
        sample_commands(actor, character(i), rules_, layout_, !frozen);
    }
    if (frozen) {
        if (state_.super_freeze > 0) {
            --state_.super_freeze;
        } else {
            --state_.hitstop;
        }
        advance(state_.tick);
        return events;
    }

    const std::array previous{fighters[0].motion, fighters[1].motion};
    std::array<ScriptResult, 2> script_requests{};
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        if (character(i).script.enabled && fighters[i].script.fault == ScriptFault::None) {
            script_requests[i] = run_character_script(i, ScriptEvent::Tick, events);
        }
    }
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        auto& actor = fighters[i];
        unsigned evaluations = 0;
        const auto condition = [&](std::string_view name) {
            if (name.empty()) return true;
            if (!character(i).script.enabled || !character(i).script.gameplay ||
                actor.script.fault != ScriptFault::None || evaluations >= 16) return false;
            ++evaluations;
            const auto checked = run_character_script(i, ScriptEvent::GameplayCondition, events, name);
            return checked.state.fault == ScriptFault::None && checked.condition;
        };
        for (auto& usage : actor.gameplay.usage) if (usage.cooldown) --usage.cooldown;
        transition_state(actor, character(i), stage_, layout_, condition);
        const auto& opponent = fighters[1 - i];
        const int combo = opponent.stun || opponent.down || opponent.wake ? opponent.combo_hits : 0;
        const auto previous_ability = actor.gameplay.ability;
        if (start_attack(actor, character(i), events, state_.tick, script_requests[i], stage_, layout_, condition,
                combo, feedback_[i])) {
            const auto& move = character(i).attacks[actor.attack_slot].advanced;
            schedule_cue(i, actor.attack_slot, CueTrigger::Activation);
            if (move.super_freeze > 0) {
                state_.super_freeze = std::max(state_.super_freeze, move.super_freeze);
                events.items[events.count++] = {state_.tick, actor.id, EventKind::SuperStarted,
                    actor.motion, 0, {}, move.super_freeze, fighters[1 - i].id};
            }
        }
        if (actor.gameplay.ability != previous_ability && actor.gameplay.ability != no_attack &&
            character(i).script.enabled && character(i).script.gameplay && actor.script.fault == ScriptFault::None) {
            run_character_script(i, ScriptEvent::Movement, events);
        }
    }
    if (state_.super_freeze > 0) {
        --state_.super_freeze;
        for (std::size_t i = 0; i < fighters.size(); ++i) {
            if (previous[i] != fighters[i].motion) {
                events.items[events.count++] = {state_.tick, fighters[i].id, EventKind::MotionChanged,
                    fighters[i].motion, 0, {}};
            }
        }
        advance(state_.tick);
        return events;
    }
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        auto& actor = fighters[i];
        if (actor.stun == 0 && actor.down == 0 && actor.wake == 0) {
            actor.combo_hits = actor.combo_damage = 0;
            actor.combo_scale = 100;
        }
        const bool was_airborne = actor.y > Fixed::pixels(stage_.ground) || actor.vertical_speed > zero;
        advance_fighter(actor, character(i), stage_, rules_, state_.tick == 0);
        if (was_airborne && actor.y == Fixed::pixels(stage_.ground) && actor.vertical_speed <= zero)
            for (auto& usage : actor.gameplay.usage) usage.spent = 0;
        bound_actor(actor, frame(i), stage_);
    }
    const std::size_t left = first_is_left ? 0 : 1;
    const std::size_t right = 1 - left;
    resolve_push(fighters[left], fighters[right], frame(left), frame(right), stage_);

    resolve_contacts(events);
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        emit_animation(events, state_.tick, fighters[i], character(i), previous[i] != fighters[i].motion);
        auto& gameplay = fighters[i].gameplay;
        if (gameplay.ability != no_attack &&
            gameplay.ability_frame >= character(i).gameplay.abilities[gameplay.ability].length()) {
            end_ability(gameplay);
        }
    }
    emit_cues(events);
    if (state_.round_ticks != std::numeric_limits<std::uint32_t>::max()) {
        ++state_.round_ticks;
    }
    if (tag_.enabled && tag_.replace_on_ko) {
        for (std::size_t i = 0; i < fighters.size(); ++i)
            if (!fighters[i].health) tag_in(i, true, events);
    }
    state_.result = tag_.enabled ? tag_round_result() : resolve_round(state_, characters_, stage_, tick_rate_);
    if (state_.result != RoundResult::Fighting) {
        state_.cues = {};
        for (std::size_t i = 0; i < fighters.size(); ++i) {
            const auto& cue = character(i).gameplay.outro_cue;
            if (valid_script_name(cue)) {
                ScriptName name{};
                std::ranges::copy(cue, name.begin());
                queue_cue(i, no_attack, 0, name);
            }
        }
        emit_cues(events);
        state_.cues = {};
        events.items[events.count++] = {state_.tick, 0, EventKind::RoundEnded,
            Motion::Idle, 0, {}, static_cast<int>(state_.result)};
    }
    advance(state_.tick);
    return events;
}

std::uint32_t Match::next_random() {
    state_.rng = advance_rng(state_.rng);
    return state_.rng;
}

ScriptResult Match::run_character_script(std::size_t player, ScriptEvent event, TickEvents& events, std::string_view cue) {
    auto& fighter = state_.fighters[player];
    const auto& opponent = state_.fighters[1 - player];
    const ScriptContext context{event, state_.round_ticks, fighter.id, opponent.id,
        fighter.health, opponent.health, fighter.meter, fighter.commands.recent(0),
        fighter.input.held(), fighter.input.pressed(), motion_names[static_cast<std::size_t>(fighter.motion)], cue,
        &layout_, &character(player), &fighter.gameplay};
    auto result = run_script(character(player).script, context, fighter.script, state_.rng);
    fighter.script = result.state;
    state_.rng = result.rng;
    if (fighter.script.fault != ScriptFault::None) {
        events.items[events.count++] = {state_.tick, fighter.id, EventKind::ScriptFault, fighter.motion, 0,
            std::string(script_fault_message(fighter.script.fault)), static_cast<int>(fighter.script.fault)};
    } else if (!script_name(result.cue).empty()) {
        queue_cue(player, no_attack, result.delay, result.cue);
    }
    if (result.state_change != no_attack && result.state_change != fighter.gameplay.state) {
        fighter.gameplay.state = result.state_change;
        fighter.gameplay.state_age = 0;
    }
    if (result.resource != no_attack) fighter.gameplay.resources[result.resource] = static_cast<std::uint16_t>(result.resource_value);
    return result;
}
}
