#include "simulation/character.hpp"

namespace firstframe {

const Animation& animation_for(const Character& character, Motion motion) {
    const auto& clip = character.animations[static_cast<std::size_t>(motion)];
    return clip.frames.empty() ? character.animations[0] : clip;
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
