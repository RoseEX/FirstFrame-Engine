#include "simulation/match.hpp"

#include <algorithm>
#include <bit>

namespace firstframe {
namespace {
constexpr std::uint8_t version = 4;
constexpr std::size_t snapshot_size = 1 + 8 + 4 + 4 + 2 + 1 +
    2 * (4 + 4 * 4 + 2 + 8 + 2 + 2 + 1 + 1 + 1 + InputState::history_size + 4 + 9) +
    2 * (CommandInput::capacity + 4 * 4 + 2 + 2 + 8 + 1 + 2 + 2 + 1) +
    2 + 8 + 8 + max_projectiles * 29 + max_cinematic_cues * 18;

void write(std::vector<std::uint8_t>& bytes, std::uint64_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
    }
}

struct Reader {
    std::span<const std::uint8_t> bytes;

    std::uint64_t read(unsigned width) {
        std::uint64_t value = 0;
        for (unsigned i = 0; i < width; ++i) {
            value |= std::uint64_t(bytes[i]) << (i * 8);
        }
        bytes = bytes.subspan(width);
        return value;
    }

    Fixed fixed() { return Fixed::raw(std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(read(4)))); }
};
}

std::vector<std::uint8_t> Match::snapshot() const {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(snapshot_size);
    write(bytes, version, 1);
    write(bytes, state_.tick, 8);
    write(bytes, state_.rng, 4);
    write(bytes, state_.round_ticks, 4);
    write(bytes, state_.hitstop, 2);
    write(bytes, static_cast<std::uint8_t>(state_.result), 1);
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
        write(bytes, actor.attack_slot, 1);
        write(bytes, actor.attack_connected, 1);
        write(bytes, actor.input.count, 1);
        for (auto frame : actor.input.history) {
            write(bytes, frame.bits, 1);
        }
        for (auto age : actor.input.action_ages) {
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
        write(bytes, actor.attack_generation, 8);
        write(bytes, static_cast<std::uint8_t>(actor.confirm), 1);
        write(bytes, actor.combo_hits, 2);
        write(bytes, actor.combo_damage, 2);
        write(bytes, actor.combo_scale, 1);
    }
    write(bytes, state_.super_freeze, 2);
    write(bytes, state_.next_projectile_id, 8);
    write(bytes, state_.next_cue_id, 8);
    for (const auto& shot : state_.projectiles) {
        write(bytes, shot.id, 8);
        write(bytes, static_cast<std::uint32_t>(shot.x.bits()), 4);
        write(bytes, static_cast<std::uint32_t>(shot.y.bits()), 4);
        write(bytes, shot.owner, 1);
        write(bytes, shot.attack_slot, 1);
        write(bytes, shot.remaining, 2);
        write(bytes, shot.face_right, 1);
        write(bytes, shot.attack_generation, 8);
    }
    for (const auto& cue : state_.cues) {
        write(bytes, cue.id, 8);
        write(bytes, cue.due, 8);
        write(bytes, cue.owner, 1);
        write(bytes, cue.attack_slot, 1);
    }
    return bytes;
}

bool Match::restore(std::span<const std::uint8_t> bytes) {
    if (bytes.size() != snapshot_size || bytes.front() != version) {
        return false;
    }
    Reader reader{bytes.subspan(1)};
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
    for (std::size_t i = 0; i < restored.fighters.size(); ++i) {
        auto& actor = restored.fighters[i];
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
        actor.attack_slot = static_cast<std::uint8_t>(reader.read(1));
        const auto connected = reader.read(1);
        const auto count = reader.read(1);
        const auto floor = Fixed::pixels(stage_.ground);
        if (actor.id != i + 1 || motion >= static_cast<unsigned>(Motion::Count) ||
            (motion >= static_cast<unsigned>(Motion::AttackL) && motion <= static_cast<unsigned>(Motion::AttackS)) ||
            facing > 1 ||
            actor.x < Fixed::pixels(stage_.left) || actor.x > Fixed::pixels(stage_.right) ||
            actor.y < floor || actor.y > floor + Fixed::pixels(4096) ||
            (actor.y == floor && actor.vertical_speed < Fixed{}) || actor.health > characters_[i].max_health ||
            actor.stun > 1200 || connected > 1 || actor.motion_tick > restored.tick ||
            count != std::min<std::uint64_t>(restored.tick, InputState::history_size)) {
            return false;
        }
        actor.motion = static_cast<Motion>(motion);
        if (actor.attack_slot == no_attack) {
            if (connected != 0 || actor.motion == Motion::Attacking) {
                return false;
            }
        } else if (actor.attack_slot >= characters_[i].attacks.size() ||
            !characters_[i].attacks[actor.attack_slot].enabled || actor.motion != Motion::Attacking ||
            actor.motion_tick >= static_cast<unsigned>(characters_[i].attacks[actor.attack_slot].length())) {
            return false;
        }
        actor.attack_connected = connected != 0;
        actor.face_right = facing != 0;
        actor.input.count = static_cast<std::uint8_t>(count);
        for (auto& frame : actor.input.history) {
            frame.bits = static_cast<std::uint8_t>(reader.read(1));
        }
        for (auto& age : actor.input.action_ages) {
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
        if (fresh > 1 || actor.meter > characters_[i].meter_max || actor.down > 600 ||
            actor.wake > characters_[i].wake_up ||
            (actor.attack_slot == no_attack && (actor.armor != 0 || fresh != 0)) ||
            (actor.attack_slot != no_attack && actor.armor > characters_[i].attacks[actor.attack_slot].advanced.armor_hits) ||
            (fresh != 0 && (connected != 0 || actor.motion_tick != 0))) {
            return false;
        }
        actor.attack_fresh = fresh != 0;
        actor.commands.size = static_cast<std::uint16_t>(reader.read(2));
        actor.commands.cursor = static_cast<std::uint16_t>(reader.read(2));
        if (actor.commands.size != std::min<std::uint64_t>(restored.tick, CommandInput::capacity) ||
            actor.commands.cursor != restored.tick % CommandInput::capacity) {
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
                const auto& commands = characters_[i].commands;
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
        actor.attack_generation = reader.read(8);
        const auto confirm = reader.read(1);
        actor.combo_hits = static_cast<int>(reader.read(2));
        actor.combo_damage = static_cast<int>(reader.read(2));
        actor.combo_scale = static_cast<int>(reader.read(1));
        if (confirm > static_cast<unsigned>(Confirm::Block) || actor.attack_generation > restored.tick ||
            (actor.attack_slot != no_attack && actor.attack_generation == 0) ||
            ((actor.attack_slot == no_attack || actor.attack_fresh) && confirm != 0) ||
            actor.combo_damage > characters_[i].max_health - actor.health ||
            actor.combo_scale < 1 || actor.combo_scale > 100 ||
            (actor.combo_hits == 0 && (actor.combo_damage != 0 || actor.combo_scale != 100))) {
            return false;
        }
        actor.confirm = static_cast<Confirm>(confirm);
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
        shot.attack_slot = static_cast<std::uint8_t>(reader.read(1));
        shot.remaining = static_cast<int>(reader.read(2));
        const auto facing = reader.read(1);
        shot.face_right = facing != 0;
        shot.attack_generation = reader.read(8);
        if (shot.id == 0) {
            if (shot != ProjectileState{}) {
                return false;
            }
        } else {
            if (shot.id >= restored.next_projectile_id || shot.owner >= characters_.size() ||
                shot.attack_slot >= default_action_priority.size() || facing > 1 || shot.remaining < 1 ||
                shot.x < Fixed::pixels(stage_.left - 256) || shot.x > Fixed::pixels(stage_.right + 256) ||
                shot.y != Fixed::pixels(stage_.ground) || shot.attack_generation == 0 ||
                shot.attack_generation > restored.fighters[shot.owner].attack_generation) {
                return false;
            }
            const auto& attack = characters_[shot.owner].attacks[shot.attack_slot];
            if (!attack.enabled || attack.advanced.kind != AttackKind::Projectile ||
                shot.remaining > attack.advanced.projectile_lifetime) {
                return false;
            }
        }
    }
    for (auto& cue : restored.cues) {
        cue.id = reader.read(8);
        cue.due = reader.read(8);
        cue.owner = static_cast<std::uint8_t>(reader.read(1));
        cue.attack_slot = static_cast<std::uint8_t>(reader.read(1));
        if (cue.id == 0) {
            if (cue != ScheduledCue{}) {
                return false;
            }
        } else if (cue.id >= restored.next_cue_id || cue.owner >= characters_.size() ||
            cue.attack_slot >= default_action_priority.size() ||
            cue.due < restored.round_ticks || cue.due > std::uint64_t(restored.round_ticks) + 1800 ||
            !characters_[cue.owner].attacks[cue.attack_slot].enabled ||
            characters_[cue.owner].attacks[cue.attack_slot].advanced.cue.trigger == CueTrigger::Off) {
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
    if (!unique_ids(restored.projectiles) || !unique_ids(restored.cues)) {
        return false;
    }
    state_ = restored;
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
