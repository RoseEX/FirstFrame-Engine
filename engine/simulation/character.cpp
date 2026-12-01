#include "simulation/character.hpp"

namespace firstframe {
std::string_view attack_id(const Character& character, MoveIndex attack) {
    if (attack < action_names.size()) return action_names[attack];
    if (attack < character.attacks.size()) return character.attacks[attack].id;
    return {};
}

MoveIndex attack_index(const Character& character, std::string_view id) {
    if (id.empty()) return no_attack;
    for (MoveIndex index = 0; index < character.attacks.size(); ++index) {
        if (attack_id(character, index) == id) return index;
    }
    return no_attack;
}


Attack starter_attack(std::size_t slot) {
    constexpr std::array names{"Quick Jab", "Step Kick", "Hammer Strike", "Pulse"};
    constexpr std::array startup{3, 6, 9, 12};
    constexpr std::array active{3, 4, 5, 6};
    constexpr std::array recovery{7, 12, 19, 22};
    constexpr std::array damage{65, 95, 155, 125};
    constexpr std::array range{45, 70, 84, 116};
    Attack attack;
    attack.enabled = true;
    attack.name = names.at(slot);
    attack.clip = static_cast<Motion>(static_cast<std::size_t>(Motion::AttackL) + slot);
    attack.startup = startup.at(slot);
    attack.active = active.at(slot);
    attack.recovery = recovery.at(slot);
    attack.damage = damage.at(slot);
    attack.hitstun = 10 + static_cast<int>(slot) * 5;
    attack.blockstun = 5 + static_cast<int>(slot) * 2;
    attack.hitstop = 3 + static_cast<int>(slot);
    attack.knockback = 3 + static_cast<int>(slot) * 2;
    attack.hitbox.width = range.at(slot);
    return attack;
}

const Animation& animation_for(const Character& character, Motion motion) {
    const auto& clip = character.animations[static_cast<std::size_t>(motion)];
    if (!clip.frames.empty()) {
        return clip;
    }
    if (motion == Motion::Knockdown || motion == Motion::WakeUp) {
        const auto fallback = motion == Motion::Knockdown ? Motion::Knockout : Motion::Land;
        const auto& reaction = character.animations[static_cast<std::size_t>(fallback)];
        if (!reaction.frames.empty()) {
            return reaction;
        }
    }
    return character.animations[0];
}

AnimationSample sample(const Animation& animation, std::uint64_t tick) {
    if (animation.frames.empty()) {
        return {};
    }
    if (animation.loop) {
        std::uint64_t length = 0;
        for (const auto& frame : animation.frames) {
            length += frame.ticks > 0 ? frame.ticks : 1;
        }
        tick %= length;
    }
    for (std::size_t i = 0; i < animation.frames.size(); ++i) {
        const auto duration = static_cast<std::uint64_t>(
            animation.frames[i].ticks > 0 ? animation.frames[i].ticks : 1);
        if (tick < duration) {
            return {i, tick == 0};
        }
        tick -= duration;
    }
    return {animation.frames.size() - 1, false};
}

WorldRect place_box(Rect local, Fixed x, Fixed y, bool face_right) {
    const auto offset = Fixed::pixels(local.x);
    const auto width = Fixed::pixels(local.width);
    const auto bottom = y + Fixed::pixels(local.y);
    const auto left = face_right ? x + offset : x - offset - width;
    return {left, bottom, left + width, bottom + Fixed::pixels(local.height)};
}

bool overlaps(WorldRect first, WorldRect second) {
    return first.left < second.right && second.left < first.right &&
        first.bottom < second.top && second.bottom < first.top;
}
}
