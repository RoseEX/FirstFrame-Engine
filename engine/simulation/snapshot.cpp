#include "simulation/match.hpp"

#include <algorithm>
#include <bit>
#include <cstdlib>

namespace firstframe {
namespace {
constexpr std::uint8_t version = 5;
constexpr std::uint8_t extended_version = 6;
constexpr std::uint8_t custom_rate_version = 7, custom_rate_extended_version = 8;
constexpr std::uint8_t tag_version = 9;
constexpr std::size_t extended_base = 8 + (3 + 7 * InputState::history_size + action_capacity - 4) * 2 +
    3 * (max_projectiles + max_cinematic_cues);
constexpr std::size_t script_attack_size = 6;
constexpr std::size_t script_state_size = max_script_name + 4 + 1 + max_script_resources * (max_script_name + 4);
std::size_t custom_state_size(const Character& character) {
    return character.commands.size() + 22 + 2 * character.gameplay.resources.size() +
        4 * character.gameplay.abilities.size();
}

std::uint64_t catalog_signature(const Match& match) {
    std::uint64_t value = 14695981039346656037ull;
    const auto add = [&](std::string_view text) {
        for (auto c : text) value = (value ^ static_cast<std::uint8_t>(c)) * 1099511628211ull;
        value = (value ^ 0xffu) * 1099511628211ull;
    };
    const auto& layout = match.layout();
    if (layout.empty()) {
        for (auto id : legacy_action_ids) add(id);
    } else {
        std::array<std::string_view, action_capacity> ids{};
        for (std::size_t i = 0; i < layout.size(); ++i) ids[i] = layout[i].id;
        std::ranges::sort(std::span(ids).first(layout.size()));
        for (auto id : std::span(ids).first(layout.size())) add(id);
    }
    const auto add_ids = [&](const auto& items) {
        add({});
        for (const auto& item : items) add(item.id);
    };
    if (match.tag_rules().enabled) add(match.tag_rules().action);
    const auto add_character = [&](const Character& character) {
        add(character.id);
        add_ids(character.attacks);
        add_ids(character.commands);
        add_ids(character.gameplay.abilities);
        add_ids(character.gameplay.states);
        add_ids(character.gameplay.resources);
        const auto& animations = character.custom_animations;
        std::vector<std::string_view> animation_ids;
        for (const auto& animation : animations) animation_ids.push_back(animation.id);
        std::ranges::sort(animation_ids);
        for (const auto id : animation_ids) add(id);
    };
    for (std::size_t player = 0; player < 2; ++player)
        for (std::size_t member = 0; member < match.team_size(); ++member)
            add_character(match.team_character(player, member));
    return value;
}
constexpr std::size_t snapshot_size = 1 + 8 + 4 + 4 + 2 + 1 +
    2 * (4 + 4 * 4 + 2 + 8 + 2 + 2 + 1 + 1 + 1 + InputState::history_size + 4 + 9) +
    2 * (CommandInput::capacity + 4 * 4 + 2 + 2 + 8 + 1 + 2 + 2 + 1) +
    2 * (script_state_size + script_attack_size) +
    2 + 8 + 8 + max_projectiles * (29 + script_attack_size) + max_cinematic_cues * (18 + max_script_name);

void write(std::vector<std::uint8_t>& bytes, std::uint64_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
    }
}

struct Reader {
    std::span<const std::uint8_t> bytes;
    bool valid = true;

    std::uint64_t read(unsigned width) {
        if (width > bytes.size()) {
            valid = false;
            return 0;
        }
        std::uint64_t value = 0;
        for (unsigned i = 0; i < width; ++i) {
            value |= std::uint64_t(bytes[i]) << (i * 8);
        }
        bytes = bytes.subspan(width);
        return value;
    }

    Fixed fixed() { return Fixed::raw(std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(read(4)))); }
};

void write_name(std::vector<std::uint8_t>& bytes, const ScriptName& name) {
    for (const auto c : name) {
        write(bytes, static_cast<std::uint8_t>(c), 1);
    }
}

bool read_name(Reader& reader, ScriptName& name) {
    for (auto& c : name) {
        const auto value = reader.read(1);
        if (value > 127) {
            return false;
        }
        c = static_cast<char>(value);
    }
    const auto text = script_name(name);
    return (text.empty() || valid_script_name(text)) &&
        std::ranges::all_of(std::span(name).subspan(text.size()), [](char c) { return c == 0; });
}

void write_script(std::vector<std::uint8_t>& bytes, const ScriptState& state) {
    write_name(bytes, state.state);
    write(bytes, state.age, 4);
    write(bytes, static_cast<std::uint8_t>(state.fault), 1);
    for (const auto& resource : state.resources) {
        write_name(bytes, resource.name);
        write(bytes, static_cast<std::uint32_t>(resource.value), 4);
    }
}

bool read_script(Reader& reader, ScriptState& state, std::uint64_t tick) {
    if (!read_name(reader, state.state)) {
        return false;
    }
    state.age = static_cast<std::uint32_t>(reader.read(4));
    const auto fault = reader.read(1);
    if (fault > static_cast<unsigned>(ScriptFault::Unavailable) || state.age > tick ||
        (state.state == ScriptName{} && state.age != 0)) {
        return false;
    }
    state.fault = static_cast<ScriptFault>(fault);
    ScriptName previous{};
    for (auto& resource : state.resources) {
        if (!read_name(reader, resource.name)) {
            return false;
        }
        resource.value = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(reader.read(4)));
        const bool named = resource.name != ScriptName{};
        if (named != (resource.value != 0) || resource.name < previous ||
            (named && resource.name == previous)) {
            return false;
        }
        previous = resource.name;
    }
    return true;
}

void write_script_attack(std::vector<std::uint8_t>& bytes, const std::optional<ScriptAttack>& attack) {
    const auto stats = attack.value_or(ScriptAttack{});
    write(bytes, attack.has_value(), 1);
    write(bytes, stats.damage, 2);
    write(bytes, stats.stun, 2);
    write(bytes, stats.knockback, 1);
}

bool read_script_attack(Reader& reader, std::optional<ScriptAttack>& attack) {
    const auto present = reader.read(1);
    const ScriptAttack stats{static_cast<int>(reader.read(2)), static_cast<int>(reader.read(2)),
        static_cast<int>(reader.read(1))};
    if (present > 1 || stats.damage > 10000 || stats.stun > 600 || stats.knockback > 64 ||
        (present == 0 && stats != ScriptAttack{})) {
        return false;
    }
    if (present == 1) {
        attack = stats;
    }
    return true;
}

void write_reserve(std::vector<std::uint8_t>& bytes, const ReserveFighter& fighter) {
    write(bytes, fighter.health, 2);
    write_script(bytes, fighter.script);
    write(bytes, fighter.gameplay.state, 4);
    write(bytes, fighter.gameplay.state_age, 4);
    for (auto value : fighter.gameplay.resources) write(bytes, value, 2);
    for (const auto& usage : fighter.gameplay.usage) {
        write(bytes, usage.cooldown, 2);
        write(bytes, usage.spent, 2);
    }
}

bool read_reserve(Reader& reader, ReserveFighter& fighter, const Character& character, std::uint64_t tick) {
    fighter.health = static_cast<int>(reader.read(2));
    if (fighter.health > character.max_health || !read_script(reader, fighter.script, tick) ||
        (!character.script.enabled && fighter.script != ScriptState{})) return false;
    auto& gameplay = fighter.gameplay;
    gameplay.state = static_cast<MoveIndex>(reader.read(4));
    gameplay.state_age = static_cast<std::uint32_t>(reader.read(4));
    const auto& definition = character.gameplay;
    if ((gameplay.state == no_attack ? gameplay.state_age != 0 : gameplay.state >= definition.states.size()) ||
        gameplay.state_age > tick) return false;
    for (const auto& resource : definition.resources) {
        const auto value = reader.read(2);
        if (value > static_cast<unsigned>(resource.maximum)) return false;
        gameplay.resources.push_back(static_cast<std::uint16_t>(value));
    }
    for (const auto& ability : definition.abilities) {
        const auto cooldown = reader.read(2), spent = reader.read(2);
        if (cooldown > static_cast<unsigned>(ability.cooldown) || spent > static_cast<unsigned>(ability.uses))
            return false;
        gameplay.usage.push_back({static_cast<std::uint16_t>(cooldown), static_cast<std::uint16_t>(spent)});
    }
    return reader.valid;
}
}

std::vector<std::uint8_t> Match::snapshot() const {
    std::vector<std::uint8_t> bytes;
    const unsigned move_width = extended_ ? 4 : 1;
    const unsigned input_width = extended_ ? 8 : 1;
    const std::size_t action_count = extended_ ? action_capacity : 4;
    bytes.reserve(snapshot_size + (extended_ ? extended_base +
        custom_state_size(character(0)) + custom_state_size(character(1)) : 0) +
        (tick_rate_ == simulation_hz ? 0 : 2));
    write(bytes, tag_.enabled ? tag_version : tick_rate_ == simulation_hz ? (extended_ ? extended_version : version) :
        (extended_ ? custom_rate_extended_version : custom_rate_version), 1);
    if (tag_.enabled || tick_rate_ != simulation_hz) write(bytes, tick_rate_, 2);
    if (tag_.enabled) {
        write(bytes, team_size(), 1);
        write(bytes, tag_.cooldown, 2);
        write(bytes, tag_.manual | (tag_.replace_on_ko << 1), 1);
    }
    if (extended_) write(bytes, catalog_signature(*this), 8);
    write(bytes, state_.tick, 8);
    write(bytes, state_.rng, 4);
    write(bytes, state_.round_ticks, 4);
    write(bytes, state_.hitstop, 2);
    write(bytes, static_cast<std::uint8_t>(state_.result), 1);
    if (tag_.enabled) {
        for (const auto& team : state_.teams) {
            write(bytes, team.active, 1);
            write(bytes, team.cooldown, 2);
            write(bytes, team.arrival_tick, 8);
            write(bytes, team.tag_held, 1);
            for (std::size_t member = 0; member < team_size(); ++member)
                if (member != team.active) write_reserve(bytes, team.bench[member]);
        }
    }
    for (const auto& actor : state_.fighters) {
        write(bytes, actor.id, 4);
        for (const auto fixed : {actor.x, actor.y, actor.vertical_speed, actor.knockback}) {
            write(bytes, static_cast<std::uint32_t>(fixed.bits()), 4);
        }
        write(bytes, static_cast<std::uint8_t>(actor.motion), 1);
        write(bytes, actor.face_right, 1);
        write(bytes, actor.motion_tick, 8);
        write(bytes, actor.health, 2);
        write(bytes, actor.stun, 2);
        write(bytes, actor.attack_slot, move_width);
        write(bytes, actor.attack_connected, 1);
        write(bytes, actor.input.count, 1);
        for (auto frame : actor.input.history) {
            write(bytes, frame.bits, input_width);
        }
        for (auto age : std::span(actor.input.action_ages).first(action_count)) {
            write(bytes, age, 1);
        }
        write(bytes, actor.meter, 2);
        write(bytes, actor.armor, 2);
        write(bytes, actor.down, 2);
        write(bytes, actor.wake, 2);
        write(bytes, actor.attack_fresh, 1);
        write(bytes, actor.commands.size, 2);
        write(bytes, actor.commands.cursor, 2);
        for (auto direction : actor.commands.directions) {
            write(bytes, direction, 1);
        }
        for (auto matches : actor.commands.matches) {
            write(bytes, matches, 4);
        }
        for (auto age : actor.commands.buffered) write(bytes, age, 1);
        write(bytes, actor.attack_generation, 8);
        write(bytes, static_cast<std::uint8_t>(actor.confirm), 1);
        write(bytes, actor.combo_hits, 2);
        write(bytes, actor.combo_damage, 2);
        write(bytes, actor.combo_scale, 1);
        write_script(bytes, actor.script);
        write_script_attack(bytes, actor.scripted_attack);
        if (extended_) {
            const auto& gameplay = actor.gameplay;
            write(bytes, gameplay.state, 4);
            write(bytes, gameplay.ability, 4);
            write(bytes, gameplay.state_age, 4);
            write(bytes, gameplay.ability_frame, 2);
            write(bytes, static_cast<std::uint32_t>(gameplay.velocity), 4);
            write(bytes, static_cast<std::uint32_t>(gameplay.distance), 4);
            for (auto value : gameplay.resources) write(bytes, value, 2);
            for (const auto& usage : gameplay.usage) {
                write(bytes, usage.cooldown, 2);
                write(bytes, usage.spent, 2);
            }
        }
    }
    write(bytes, state_.super_freeze, 2);
    write(bytes, state_.next_projectile_id, 8);
    write(bytes, state_.next_cue_id, 8);
    for (const auto& shot : state_.projectiles) {
        write(bytes, shot.id, 8);
        write(bytes, static_cast<std::uint32_t>(shot.x.bits()), 4);
        write(bytes, static_cast<std::uint32_t>(shot.y.bits()), 4);
        write(bytes, shot.owner, 1);
        write(bytes, shot.attack_slot, move_width);
        write(bytes, shot.remaining, 2);
        write(bytes, shot.face_right, 1);
        write(bytes, shot.attack_generation, 8);
        write_script_attack(bytes, shot.scripted_attack);
    }
    for (const auto& cue : state_.cues) {
        write(bytes, cue.id, 8);
        write(bytes, cue.due, 8);
        write(bytes, cue.owner, 1);
        write(bytes, cue.attack_slot, move_width);
        write_name(bytes, cue.script_name);
    }
    return bytes;
}

bool Match::restore(std::span<const std::uint8_t> bytes) {
    const unsigned move_width = extended_ ? 4 : 1;
    const unsigned input_width = extended_ ? 8 : 1;
    const std::size_t action_count = extended_ ? action_capacity : 4;
    const auto size = snapshot_size + (extended_ ? extended_base +
        custom_state_size(characters_[0]) + custom_state_size(characters_[1]) : 0) +
        (tick_rate_ == simulation_hz ? 0 : 2);
    const auto expected = tag_.enabled ? tag_version : tick_rate_ == simulation_hz ? (extended_ ? extended_version : version) :
        (extended_ ? custom_rate_extended_version : custom_rate_version);
    if (bytes.empty() || (!tag_.enabled && bytes.size() != size) || bytes.front() != expected) {
        return false;
    }
    Reader reader{bytes.subspan(1)};
    if ((tag_.enabled || tick_rate_ != simulation_hz) && reader.read(2) != tick_rate_) return false;
    if (tag_.enabled && (reader.read(1) != team_size() || reader.read(2) != static_cast<unsigned>(tag_.cooldown) ||
        reader.read(1) != static_cast<unsigned>(tag_.manual | (tag_.replace_on_ko << 1)))) return false;
    if (extended_ && reader.read(8) != catalog_signature(*this)) return false;
    const auto read_move = [&] {
        const auto index = static_cast<MoveIndex>(reader.read(move_width));
        return !extended_ && index == 255 ? no_attack : index;
    };
    MatchState restored;
    restored.tick = reader.read(8);
    restored.rng = static_cast<std::uint32_t>(reader.read(4));
    restored.round_ticks = static_cast<std::uint32_t>(reader.read(4));
    restored.hitstop = static_cast<int>(reader.read(2));
    const auto result = reader.read(1);
    if (restored.rng == 0 || restored.round_ticks > restored.tick || restored.hitstop > 600 ||
        result > static_cast<unsigned>(RoundResult::Draw)) {
        return false;
    }
    restored.result = static_cast<RoundResult>(result);
    if (tag_.enabled) {
        for (std::size_t side = 0; side < restored.teams.size(); ++side) {
            auto& team = restored.teams[side];
            team.active = static_cast<std::uint8_t>(reader.read(1));
            team.cooldown = static_cast<std::uint16_t>(reader.read(2));
            team.arrival_tick = reader.read(8);
            const auto held = reader.read(1);
            if (team.active >= team_size() || team.cooldown > tag_.cooldown || team.arrival_tick > restored.tick ||
                held > 1 || (held && !tag_.manual)) return false;
            team.tag_held = held != 0;
            for (std::size_t member = 0; member < team_size(); ++member) {
                if (member != team.active &&
                    !read_reserve(reader, team.bench[member], team_character(side, member), restored.tick)) return false;
            }
        }
    }
    for (std::size_t i = 0; i < restored.fighters.size(); ++i) {
        auto& actor = restored.fighters[i];
        const auto& definition_character = team_character(i, restored.teams[i].active);
        const auto history_ticks = restored.tick - restored.teams[i].arrival_tick;
        actor.id = static_cast<std::uint32_t>(reader.read(4));
        actor.x = reader.fixed();
        actor.y = reader.fixed();
        actor.vertical_speed = reader.fixed();
        actor.knockback = reader.fixed();
        const auto motion = reader.read(1);
        const auto facing = reader.read(1);
        actor.motion_tick = reader.read(8);
        actor.health = static_cast<int>(reader.read(2));
        actor.stun = static_cast<int>(reader.read(2));
        actor.attack_slot = read_move();
        const auto connected = reader.read(1);
        const auto count = reader.read(1);
        const auto floor = Fixed::pixels(stage_.ground);
        if (actor.id != i + 1 || motion >= static_cast<unsigned>(Motion::Count) ||
            (motion >= static_cast<unsigned>(Motion::AttackL) && motion <= static_cast<unsigned>(Motion::AttackS)) ||
            facing > 1 ||
            actor.x < Fixed::pixels(stage_.left) || actor.x > Fixed::pixels(stage_.right) ||
            actor.y < floor || actor.y > floor + Fixed::pixels(4096) ||
            (actor.y == floor && actor.vertical_speed < Fixed{}) || actor.health > definition_character.max_health ||
            actor.stun > 1200 || connected > 1 || actor.motion_tick > restored.tick ||
            count != std::min<std::uint64_t>(history_ticks, InputState::history_size)) {
            return false;
        }
        actor.motion = static_cast<Motion>(motion);
        if (actor.attack_slot == no_attack) {
            if (connected != 0 || actor.motion == Motion::Attacking) {
                return false;
            }
        } else if (actor.attack_slot >= definition_character.attacks.size() ||
            !definition_character.attacks[actor.attack_slot].enabled || actor.motion != Motion::Attacking ||
            actor.motion_tick >= static_cast<unsigned>(definition_character.attacks[actor.attack_slot].length())) {
            return false;
        }
        actor.attack_connected = connected != 0;
        actor.face_right = facing != 0;
        actor.input.count = static_cast<std::uint8_t>(count);
        for (auto& frame : actor.input.history) {
            frame.bits = reader.read(input_width);
            if ((frame.bits & ~input_mask(layout_)) != 0) return false;
        }
        for (auto& age : std::span(actor.input.action_ages).first(action_count)) {
            age = static_cast<std::uint8_t>(reader.read(1));
            if (age > InputState::expired) {
                return false;
            }
        }
        actor.meter = static_cast<int>(reader.read(2));
        actor.armor = static_cast<int>(reader.read(2));
        actor.down = static_cast<int>(reader.read(2));
        actor.wake = static_cast<int>(reader.read(2));
        const auto fresh = reader.read(1);
        if (fresh > 1 || actor.meter > meter_max(i) || actor.down > 600 ||
            actor.wake > definition_character.wake_up ||
            (actor.attack_slot == no_attack && (actor.armor != 0 || fresh != 0)) ||
            (actor.attack_slot != no_attack && actor.armor > definition_character.attacks[actor.attack_slot].advanced.armor_hits) ||
            (fresh != 0 && (connected != 0 || actor.motion_tick != 0))) {
            return false;
        }
        actor.attack_fresh = fresh != 0;
        actor.commands.size = static_cast<std::uint16_t>(reader.read(2));
        actor.commands.cursor = static_cast<std::uint16_t>(reader.read(2));
        if (actor.commands.size != std::min<std::uint64_t>(history_ticks, CommandInput::capacity) ||
            actor.commands.cursor != history_ticks % CommandInput::capacity) {
            return false;
        }
        for (std::size_t index = 0; index < actor.commands.directions.size(); ++index) {
            const auto direction = reader.read(1);
            if (index < actor.commands.size ? (direction < 1 || direction > 9) : direction != 0) {
                return false;
            }
            actor.commands.directions[index] = static_cast<std::uint8_t>(direction);
        }
        for (std::size_t button = 0; button < actor.commands.matches.size(); ++button) {
            auto& matches = actor.commands.matches[button];
            matches = static_cast<std::uint32_t>(reader.read(4));
            std::uint32_t allowed = 0;
            if (actor.input.action_ages[button] != InputState::expired) {
                const auto& commands = definition_character.commands;
                for (std::size_t command = 0; command < std::min(commands.size(), max_commands); ++command) {
                    if (commands[command].button == button) {
                        allowed |= std::uint32_t{1} << command;
                    }
                }
            }
            if ((matches & ~allowed) != 0) {
                return false;
            }
        }
        if (extended_) {
            for (const auto& command : definition_character.commands) {
                const auto age = reader.read(1);
                if (age > static_cast<unsigned>(command.buffer_ticks) ||
                    (age && layout_.empty() && actor.commands.buffered.size() < max_commands && !command.extended()))
                    return false;
                actor.commands.buffered.push_back(static_cast<std::uint8_t>(age));
            }
        }
        actor.attack_generation = reader.read(8);
        const auto confirm = reader.read(1);
        actor.combo_hits = static_cast<int>(reader.read(2));
        actor.combo_damage = static_cast<int>(reader.read(2));
        actor.combo_scale = static_cast<int>(reader.read(1));
        if (confirm > static_cast<unsigned>(Confirm::Block) || actor.attack_generation > restored.tick ||
            (actor.attack_slot != no_attack && actor.attack_generation == 0) ||
            ((actor.attack_slot == no_attack || actor.attack_fresh) && confirm != 0) ||
            actor.combo_damage > definition_character.max_health - actor.health ||
            actor.combo_scale < 1 || actor.combo_scale > 100 ||
            (actor.combo_hits == 0 && (actor.combo_damage != 0 || actor.combo_scale != 100))) {
            return false;
        }
        actor.confirm = static_cast<Confirm>(confirm);
        const auto& script = definition_character.script;
        if (!read_script(reader, actor.script, restored.tick) ||
            !read_script_attack(reader, actor.scripted_attack) ||
            (!script.enabled && actor.script != ScriptState{}) ||
            (actor.scripted_attack && (actor.attack_slot == no_attack || !script.enabled || !script.attacks))) {
            return false;
        }
        if (extended_) {
            auto& gameplay = actor.gameplay;
            const auto& definition = definition_character.gameplay;
            gameplay.state = static_cast<MoveIndex>(reader.read(4));
            gameplay.ability = static_cast<MoveIndex>(reader.read(4));
            gameplay.state_age = static_cast<std::uint32_t>(reader.read(4));
            gameplay.ability_frame = static_cast<std::uint16_t>(reader.read(2));
            gameplay.velocity = reader.fixed().bits();
            gameplay.distance = reader.fixed().bits();
            const bool inactive = gameplay.ability == no_attack;
            if ((gameplay.state == no_attack ? gameplay.state_age != 0 : gameplay.state >= definition.states.size()) ||
                gameplay.state_age > restored.tick || (inactive ?
                    ((gameplay.velocity != 0 && actor.attack_slot == no_attack) ||
                        gameplay.distance != 0 || gameplay.ability_frame != 0) :
                    (gameplay.ability >= definition.abilities.size() || actor.attack_slot != no_attack ||
                    gameplay.ability_frame >= definition.abilities[gameplay.ability].length())) ||
                std::abs(std::int64_t(gameplay.velocity)) > Fixed::pixels(64).bits() ||
                gameplay.distance < 0 || gameplay.distance > Fixed::pixels(4096).bits()) return false;
            for (const auto& resource : definition.resources) {
                const auto amount = reader.read(2);
                if (amount > static_cast<unsigned>(resource.maximum)) return false;
                gameplay.resources.push_back(static_cast<std::uint16_t>(amount));
            }
            for (const auto& ability : definition.abilities) {
                const auto cooldown = reader.read(2), spent = reader.read(2);
                if (cooldown > static_cast<unsigned>(ability.cooldown) || spent > static_cast<unsigned>(ability.uses))
                    return false;
                gameplay.usage.push_back({static_cast<std::uint16_t>(cooldown), static_cast<std::uint16_t>(spent)});
            }
        }
    }
    restored.super_freeze = static_cast<int>(reader.read(2));
    restored.next_projectile_id = reader.read(8);
    restored.next_cue_id = reader.read(8);
    if (restored.super_freeze > 600 || restored.next_projectile_id == 0 || restored.next_cue_id == 0) {
        return false;
    }
    for (auto& shot : restored.projectiles) {
        shot.id = reader.read(8);
        shot.x = reader.fixed();
        shot.y = reader.fixed();
        shot.owner = static_cast<std::uint8_t>(reader.read(1));
        shot.attack_slot = read_move();
        shot.remaining = static_cast<int>(reader.read(2));
        const auto facing = reader.read(1);
        shot.face_right = facing != 0;
        shot.attack_generation = reader.read(8);
        if (!read_script_attack(reader, shot.scripted_attack)) {
            return false;
        }
        if (shot.id == 0) {
            if (shot != ProjectileState{}) {
                return false;
            }
        } else {
            if (shot.id >= restored.next_projectile_id || shot.owner >= characters_.size() ||
                shot.attack_slot >= team_character(shot.owner, restored.teams[shot.owner].active).attacks.size() || facing > 1 || shot.remaining < 1 ||
                shot.x < Fixed::pixels(stage_.left - 256) || shot.x > Fixed::pixels(stage_.right + 256) ||
                shot.y < Fixed::pixels(stage_.ground) || shot.y > Fixed::pixels(stage_.ground + (extended_ ? 4096 : 0)) ||
                shot.attack_generation == 0 ||
                shot.attack_generation > restored.fighters[shot.owner].attack_generation) {
                return false;
            }
            const auto& attack = team_character(shot.owner, restored.teams[shot.owner].active).attacks[shot.attack_slot];
            const auto& script = team_character(shot.owner, restored.teams[shot.owner].active).script;
            if (!attack.enabled || attack.advanced.kind != AttackKind::Projectile ||
                shot.remaining > attack.advanced.projectile_lifetime ||
                (shot.scripted_attack && (!script.enabled || !script.attacks))) {
                return false;
            }
        }
    }
    for (auto& cue : restored.cues) {
        cue.id = reader.read(8);
        cue.due = reader.read(8);
        cue.owner = static_cast<std::uint8_t>(reader.read(1));
        cue.attack_slot = read_move();
        if (!read_name(reader, cue.script_name)) {
            return false;
        }
        if (cue.id == 0) {
            if (cue != ScheduledCue{}) {
                return false;
            }
            continue;
        }
        if (cue.id >= restored.next_cue_id || cue.owner >= characters_.size() ||
            cue.due < restored.round_ticks || cue.due > std::uint64_t(restored.round_ticks) + 1800) {
            return false;
        }
        const auto& character = team_character(cue.owner, restored.teams[cue.owner].active);
        if (cue.attack_slot == no_attack) {
            const auto label = script_name(cue.script_name);
            if (label.empty() || ((!character.script.enabled || !character.script.cinematics) &&
                (label != character.gameplay.intro_cue || cue.due != 0))) {
                return false;
            }
        } else if (cue.attack_slot >= character.attacks.size() || cue.script_name != ScriptName{} ||
            !character.attacks[cue.attack_slot].enabled ||
            character.attacks[cue.attack_slot].advanced.cue.trigger == CueTrigger::Off) {
            return false;
        }
    }
    // Stable identifiers may not refer to two active entries in the same pool.
    const auto unique_ids = [](const auto& entries) {
        for (auto i = entries.begin(); i != entries.end(); ++i) {
            if (i->id != 0 && std::any_of(entries.begin(), i, [&](const auto& prior) { return prior.id == i->id; })) {
                return false;
            }
        }
        return true;
    };
    if (!reader.valid || !reader.bytes.empty() || !unique_ids(restored.projectiles) || !unique_ids(restored.cues)) {
        return false;
    }
    state_ = restored;
    for (auto& entries : feedback_) entries.clear();
    return true;
}

std::uint64_t Match::checksum() const {
    std::uint64_t hash = 14695981039346656037ull;
    for (auto byte : snapshot()) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    return hash;
}
}
