#include "simulation/match.hpp"

#include <algorithm>
#include <bit>
#include <limits>
#include <utility>

namespace firstframe {
namespace {
constexpr Fixed floor{}, ceiling = Fixed::pixels(4096);
constexpr Fixed stage_min = Fixed::pixels(Match::stage_left);
constexpr Fixed stage_max = Fixed::pixels(Match::stage_right);
constexpr Rect default_push{-12, 0, 24, 80};

WorldRect body(const Character& character, const FighterState& fighter) {
    const auto& animation = animation_for(character, fighter.motion);
    WorldRect bounds{};
    bool authored = false;
    if (!animation.frames.empty()) {
        for (const auto& box : animation.frames[sample(animation, fighter.motion_tick).index].boxes) {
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

Motion move_actor(FighterState& fighter, const Character& character, InputRules rules) {
    const auto input = fighter.input.held();
    const int horizontal = facing_horizontal(input, fighter.face_right, rules.horizontal);
    const int vertical = axis(input, Control::Down, Control::Up, rules.vertical);
    const auto& move = character.movement;
    const bool started_grounded = fighter.y == floor;
    const bool launch = started_grounded && vertical > 0 &&
        fighter.input.pressed().has(Control::Up) && move.jump > floor;
    if (!started_grounded || vertical >= 0) {
        const auto speed = horizontal > 0 ? move.forward : floor - move.backward;
        if (horizontal != 0) {
            const auto dx = fighter.face_right ? speed : floor - speed;
            fighter.x = std::clamp(fighter.x + dx, stage_min, stage_max);
        }
    }

    if (launch) {
        fighter.vertical_speed = move.jump;
    }
    if (!started_grounded || launch) {
        fighter.y = std::clamp(fighter.y + fighter.vertical_speed, floor, ceiling);
        fighter.vertical_speed = fighter.vertical_speed - move.gravity;
        if (fighter.y == ceiling) {
            fighter.vertical_speed = std::min(fighter.vertical_speed, floor);
        }
        if (fighter.y == floor) {
            fighter.vertical_speed = {};
            return Motion::Land;
        }
        return launch || fighter.vertical_speed > floor ? Motion::Jump : Motion::Fall;
    }
    if (vertical < 0) {
        return Motion::Crouch;
    }
    if (horizontal != 0) {
        return horizontal > 0 ? Motion::Forward : Motion::Backward;
    }
    return Motion::Idle;
}

void bound_actor(FighterState& actor, const Character& definition) {
    const auto box = body(definition, actor);
    const auto min = std::max(stage_min, stage_min - (box.left - actor.x));
    const auto max = std::min(stage_max, stage_max - (box.right - actor.x));
    if (min <= max) {
        actor.x = std::clamp(actor.x, min, max);
    }
}

void resolve_push(FighterState& left, FighterState& right,
    const Character& left_character, const Character& right_character) {
    const auto a = body(left_character, left);
    const auto b = body(right_character, right);
    const auto overlap = a.right - b.left;
    if (overlap <= floor || a.bottom >= b.top || b.bottom >= a.top) {
        return;
    }
    const auto space_left = std::min(a.left, left.x) - stage_min;
    const auto space_right = stage_max - std::max(b.right, right.x);
    auto move_left = std::min(space_left, Fixed::raw(overlap.bits() / 2));
    const auto move_right = std::min(space_right, overlap - move_left);
    move_left = std::min(space_left, overlap - move_right);
    left.x = left.x - move_left;
    right.x = right.x + move_right;
}

void emit(TickEvents& events, std::uint64_t tick, const FighterState& actor, const Character& character,
    bool changed) {
    const auto& clip = animation_for(character, actor.motion);
    const auto frame = sample(clip, actor.motion_tick);
    if (changed) {
        events.items[events.count++] = {tick, actor.id, EventKind::MotionChanged, actor.motion, frame.index, {}};
    }
    if (frame.entered && !clip.frames[frame.index].marker.empty()) {
        events.items[events.count++] = {tick, actor.id, EventKind::AnimationMarker,
            actor.motion, frame.index, clip.frames[frame.index].marker};
    }
}

void encode(std::vector<std::uint8_t>& bytes, std::uint64_t value, unsigned width) {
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
constexpr std::size_t snapshot_size = 1 + 8 + 4 + 2 * (4 + 3 * 4 + 2 + 8 + 1 + InputState::history_size + 4);
}

Match::Match(std::array<Character, 2> characters, InputRules rules, std::uint32_t seed)
    : characters_(std::move(characters)), rules_(rules) {
    state_.rng = seed == 0 ? 1 : seed;
    state_.fighters[0].id = 1;
    state_.fighters[0].x = Fixed::pixels(-144);
    state_.fighters[1].id = 2;
    state_.fighters[1].x = Fixed::pixels(144);
    state_.fighters[1].face_right = false;
}

TickEvents Match::step(const PlayerInputs& inputs) {
    const bool first_is_left = state_.fighters[0].x == state_.fighters[1].x
        ? state_.fighters[0].face_right : state_.fighters[0].x < state_.fighters[1].x;
    TickEvents events;
    for (std::size_t i = 0; i < state_.fighters.size(); ++i) {
        auto& actor = state_.fighters[i];
        actor.face_right = (i == 0) == first_is_left;
        actor.input.record(inputs[i]);
        const auto next = move_actor(actor, characters_[i], rules_);
        const bool changed = next != actor.motion;
        actor.motion = next;
        if (changed || state_.tick == 0) {
            actor.motion_tick = 0;
        } else if (actor.motion_tick < std::numeric_limits<std::uint64_t>::max()) {
            ++actor.motion_tick;
        }
        bound_actor(actor, characters_[i]);
        emit(events, state_.tick, actor, characters_[i], changed);
    }
    const std::size_t left = first_is_left ? 0 : 1;
    const std::size_t right = 1 - left;
    resolve_push(state_.fighters[left], state_.fighters[right], characters_[left], characters_[right]);
    if (state_.tick < std::numeric_limits<std::uint64_t>::max()) {
        ++state_.tick;
    }
    return events;
}

std::uint32_t Match::next_random() {
    auto& value = state_.rng;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    return value;
}

std::vector<std::uint8_t> Match::snapshot() const {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(snapshot_size);
    encode(bytes, 1, 1);
    encode(bytes, state_.tick, 8);
    encode(bytes, state_.rng, 4);
    for (const auto& actor : state_.fighters) {
        encode(bytes, actor.id, 4);
        for (const auto fixed : {actor.x, actor.y, actor.vertical_speed}) {
            encode(bytes, static_cast<std::uint32_t>(fixed.bits()), 4);
        }
        encode(bytes, static_cast<std::uint8_t>(actor.motion), 1);
        encode(bytes, actor.face_right, 1);
        encode(bytes, actor.motion_tick, 8);
        encode(bytes, actor.input.count, 1);
        for (auto frame : actor.input.history) {
            encode(bytes, frame.bits, 1);
        }
        for (auto age : actor.input.action_ages) {
            encode(bytes, age, 1);
        }
    }
    return bytes;
}

bool Match::restore(std::span<const std::uint8_t> bytes) {
    if (bytes.size() != snapshot_size || bytes.front() != 1) {
        return false;
    }
    Reader reader{bytes.subspan(1)};
    MatchState restored;
    restored.tick = reader.read(8);
    restored.rng = static_cast<std::uint32_t>(reader.read(4));
    if (restored.rng == 0) {
        return false;
    }
    for (std::size_t i = 0; i < restored.fighters.size(); ++i) {
        auto& actor = restored.fighters[i];
        actor.id = static_cast<std::uint32_t>(reader.read(4));
        actor.x = reader.fixed();
        actor.y = reader.fixed();
        actor.vertical_speed = reader.fixed();
        const auto motion = reader.read(1);
        const auto facing = reader.read(1);
        actor.motion_tick = reader.read(8);
        const auto count = reader.read(1);
        if (actor.id != i + 1 || motion >= static_cast<unsigned>(Motion::Count) || facing > 1 ||
            actor.x < stage_min || actor.x > stage_max || actor.y < floor || actor.y > ceiling ||
            (actor.y == floor && actor.vertical_speed != floor) ||
            actor.motion_tick > restored.tick || count != std::min<std::uint64_t>(
                restored.tick, InputState::history_size)) {
            return false;
        }
        actor.motion = static_cast<Motion>(motion);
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
