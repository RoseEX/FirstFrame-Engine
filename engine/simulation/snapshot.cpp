#include "simulation/match.hpp"

#include <algorithm>
#include <bit>

namespace firstframe {
namespace {
constexpr std::uint8_t version = 2;
constexpr std::size_t snapshot_size = 1 + 8 + 4 + 4 + 2 + 1 +
    2 * (4 + 4 * 4 + 2 + 8 + 2 + 2 + 1 + 1 + 1 + InputState::history_size + 4);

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
        if (actor.id != i + 1 || motion > static_cast<unsigned>(Motion::Knockout) || facing > 1 ||
            actor.x < Fixed::pixels(stage_.left) || actor.x > Fixed::pixels(stage_.right) ||
            actor.y < floor || actor.y > floor + Fixed::pixels(4096) ||
            (actor.y == floor && actor.vertical_speed != Fixed{}) || actor.health > characters_[i].max_health ||
            actor.stun > 600 || connected > 1 || actor.motion_tick > restored.tick ||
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
