#include "simulation/match.hpp"

#include <algorithm>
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
    const Stage& stage, bool locked) {
    const auto floor = Fixed::pixels(stage.ground);
    const auto ceiling = floor + ceiling_height;
    const auto input = fighter.input.held();
    const int horizontal = facing_horizontal(input, fighter.face_right, rules.horizontal);
    const int vertical = axis(input, Control::Down, Control::Up, rules.vertical);
    const auto& move = character.movement;
    const bool grounded = fighter.y == floor && fighter.vertical_speed <= zero;
    const bool launch = !locked && grounded && vertical > 0 &&
        fighter.input.pressed().has(Control::Up) && move.jump > zero;

    if (!locked && horizontal != 0 && (!grounded || vertical >= 0)) {
        const auto speed = horizontal > 0 ? move.forward : zero - move.backward;
        fighter.x = fighter.x + (fighter.face_right ? speed : zero - speed);
    }
    if (launch) {
        fighter.vertical_speed = move.jump;
    }
    if (!grounded || launch) {
        fighter.y = std::clamp(fighter.y + fighter.vertical_speed, floor, ceiling);
        fighter.vertical_speed = fighter.vertical_speed - move.gravity;
        if (fighter.y == ceiling) {
            fighter.vertical_speed = std::min(fighter.vertical_speed, zero);
        }
        if (fighter.y == floor) {
            fighter.vertical_speed = {};
            return Motion::Land;
        }
        return launch || fighter.vertical_speed > zero ? Motion::Jump : Motion::Fall;
    }
    if (vertical < 0) {
        return Motion::Crouch;
    }
    if (horizontal != 0) {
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
    return animation_for(character, actor.attack_slot == no_attack
        ? actor.motion : character.attacks[actor.attack_slot].clip);
}

constexpr std::uint8_t input_buffer_ticks = 6;

void sample_commands(FighterState& fighter, const Character& character, InputRules rules) {
    auto& history = fighter.commands;
    history.record(numpad_direction(fighter.input.held(), fighter.face_right, rules));
    const auto pressed = fighter.input.pressed();
    for (std::size_t button = 0; button < history.matches.size(); ++button) {
        if (pressed.has(default_action_priority[button])) {
            std::uint32_t matches = 0;
            for (std::size_t i = 0; i < std::min(character.commands.size(), max_commands); ++i) {
                const auto& command = character.commands[i];
                if (command.button == button && history.recognizes(command)) {
                    matches |= std::uint32_t{1} << i;
                }
            }
            history.matches[button] = matches;
        } else if (fighter.input.action_ages[button] >= input_buffer_ticks) {
            history.matches[button] = 0;
        }
    }
}

bool is_cancel(const FighterState& fighter, const Character& character) {
    return fighter.attack_slot != no_attack &&
        fighter.motion_tick < static_cast<unsigned>(character.attacks[fighter.attack_slot].length() - 1);
}

bool can_start(const FighterState& fighter, const Stage& stage) {
    return fighter.stun == 0 && fighter.down == 0 && fighter.wake == 0 &&
        fighter.y == Fixed::pixels(stage.ground) && fighter.vertical_speed <= zero &&
        !fighter.attack_fresh && fighter.attack_generation != std::numeric_limits<std::uint64_t>::max();
}

bool start_attack(FighterState& fighter, const Character& character, TickEvents& events, std::uint64_t tick,
    const ScriptResult& script) {
    const bool cancel = is_cancel(fighter, character);
    const auto permitted = [&](std::uint8_t slot) {
        const auto& attack = character.attacks[slot];
        if (!attack.enabled || fighter.meter < attack.advanced.meter_cost) {
            return false;
        }
        return !cancel || std::ranges::any_of(character.attacks[fighter.attack_slot].cancels,
            [&](const CancelRoute& route) { return route.allows(slot, fighter.motion_tick, fighter.confirm); });
    };

    const Command* chosen = nullptr;
    for (std::size_t i = 0; i < std::min(character.commands.size(), max_commands); ++i) {
        const auto& command = character.commands[i];
        if (command.button < fighter.commands.matches.size() && command.target < character.attacks.size() &&
            fighter.input.action_ages[command.button] < input_buffer_ticks &&
            (fighter.commands.matches[command.button] & (std::uint32_t{1} << i)) != 0 &&
            (!chosen || command.priority < chosen->priority) && permitted(command.target)) {
            chosen = &command;
        }
    }
    std::uint8_t button = no_attack, slot = no_attack;
    const bool scripted = script.attack_slot != no_script_attack && permitted(script.attack_slot);
    if (scripted) {
        chosen = nullptr;
        button = slot = script.attack_slot;
    } else if (chosen) {
        button = chosen->button;
        slot = chosen->target;
    } else if (character.button_fallback) {
        for (const auto candidate : character.attack_priority) {
            if (fighter.input.action_ages[candidate] < input_buffer_ticks &&
                permitted(static_cast<std::uint8_t>(candidate))) {
                button = slot = static_cast<std::uint8_t>(candidate);
                break;
            }
        }
    }
    if (slot == no_attack) {
        return false;
    }
    const auto& attack = character.attacks[slot];
    ++fighter.attack_generation;
    if (cancel) {
        const auto previous = fighter.attack_slot;
        events.items[events.count++] = {tick, fighter.id, EventKind::AttackCanceled, Motion::Attacking,
            static_cast<std::size_t>(fighter.motion_tick),
            std::string(action_names[previous]) + " -> " + std::string(action_names[slot]),
            slot, 0, fighter.attack_generation};
    }
    if (chosen) {
        events.items[events.count++] = {tick, fighter.id, EventKind::CommandMatched, Motion::Attacking,
            0, chosen->name, slot, 0, fighter.attack_generation};
    }
    fighter.input.consume(default_action_priority[button]);
    fighter.commands.matches[button] = 0;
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

void advance_fighter(FighterState& fighter, const Character& character, const Stage& stage,
    InputRules rules, bool first_tick) {
    if (fighter.attack_fresh) {
        fighter.attack_fresh = false;
        return;
    }
    if (!first_tick) {
        advance(fighter.motion_tick);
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
            return;
        }
        fighter.clear_attack();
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

RoundResult resolve_round(const MatchState& state, const std::array<Character, 2>& characters, const Stage& stage) {
    const auto a = state.fighters[0].health;
    const auto b = state.fighters[1].health;
    if (a == 0 || b == 0) {
        if (a == b) {
            return RoundResult::Draw;
        }
        return a > b ? RoundResult::Player1 : RoundResult::Player2;
    }
    if (stage.round_seconds == 0 || state.round_ticks < static_cast<unsigned>(stage.round_seconds * 60)) {
        return RoundResult::Fighting;
    }
    const auto score_a = std::int64_t(a) * characters[1].max_health;
    const auto score_b = std::int64_t(b) * characters[0].max_health;
    if (score_a == score_b) {
        return RoundResult::Draw;
    }
    return score_a > score_b ? RoundResult::Player1 : RoundResult::Player2;
}
}

Match::Match(std::array<Character, 2> characters, InputRules rules, std::uint32_t seed, Stage stage)
    : characters_(std::move(characters)), rules_(rules), stage_(std::move(stage)) {
    state_.rng = seed == 0 ? 1 : seed;
    for (std::size_t i = 0; i < state_.fighters.size(); ++i) {
        auto& fighter = state_.fighters[i];
        fighter.id = static_cast<std::uint32_t>(i + 1);
        fighter.x = Fixed::pixels(stage_.spawn[i]);
        fighter.y = Fixed::pixels(stage_.ground);
        fighter.face_right = (i == 0) == (stage_.spawn[0] <= stage_.spawn[1]);
        fighter.health = characters_[i].max_health;
        fighter.meter = characters_[i].meter_start;
    }
}

const AnimationFrame* Match::frame(std::size_t player) const {
    const auto& actor = state_.fighters.at(player);
    const auto& clip = current_clip(characters_.at(player), actor);
    return clip.frames.empty() ? nullptr : &clip.frames[sample(clip, actor.motion_tick).index];
}

const Attack* Match::active_attack(std::size_t player) const {
    const auto& fighter = state_.fighters.at(player);
    if (fighter.attack_slot == no_attack || fighter.attack_fresh) {
        return nullptr;
    }
    const auto& attack = characters_[player].attacks[fighter.attack_slot];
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
    const bool first_is_left = fighters[0].x == fighters[1].x
        ? fighters[0].face_right : fighters[0].x < fighters[1].x;
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        auto& actor = fighters[i];
        if (!frozen && actor.attack_slot == no_attack) {
            actor.face_right = (i == 0) == first_is_left;
        }
        actor.input.record(inputs[i], !frozen);
        sample_commands(actor, characters_[i], rules_);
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
        if (characters_[i].script.enabled && fighters[i].script.fault == ScriptFault::None) {
            script_requests[i] = run_character_script(i, ScriptEvent::Tick, events);
        }
    }
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        auto& actor = fighters[i];
        if (can_start(actor, stage_) && start_attack(actor, characters_[i], events, state_.tick, script_requests[i])) {
            const auto& move = characters_[i].attacks[actor.attack_slot].advanced;
            schedule_cue(i, actor.attack_slot, CueTrigger::Activation);
            if (move.super_freeze > 0) {
                state_.super_freeze = std::max(state_.super_freeze, move.super_freeze);
                events.items[events.count++] = {state_.tick, actor.id, EventKind::SuperStarted,
                    actor.motion, 0, {}, move.super_freeze, fighters[1 - i].id};
            }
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
        advance_fighter(actor, characters_[i], stage_, rules_, state_.tick == 0);
        bound_actor(actor, frame(i), stage_);
    }
    const std::size_t left = first_is_left ? 0 : 1;
    const std::size_t right = 1 - left;
    resolve_push(fighters[left], fighters[right], frame(left), frame(right), stage_);

    resolve_contacts(events);
    for (std::size_t i = 0; i < fighters.size(); ++i) {
        emit_animation(events, state_.tick, fighters[i], characters_[i], previous[i] != fighters[i].motion);
    }
    emit_cues(events);
    if (state_.round_ticks != std::numeric_limits<std::uint32_t>::max()) {
        ++state_.round_ticks;
    }
    state_.result = resolve_round(state_, characters_, stage_);
    if (state_.result != RoundResult::Fighting) {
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
        fighter.input.held(), fighter.input.pressed(), motion_names[static_cast<std::size_t>(fighter.motion)], cue};
    auto result = run_script(characters_[player].script, context, fighter.script, state_.rng);
    fighter.script = result.state;
    state_.rng = result.rng;
    if (fighter.script.fault != ScriptFault::None) {
        events.items[events.count++] = {state_.tick, fighter.id, EventKind::ScriptFault, fighter.motion, 0,
            std::string(script_fault_message(fighter.script.fault)), static_cast<int>(fighter.script.fault)};
    } else if (!script_name(result.cue).empty()) {
        queue_cue(player, no_attack, result.delay, result.cue);
    }
    return result;
}
}
