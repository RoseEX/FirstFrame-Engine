#include "simulation/input.hpp"

#include <algorithm>

namespace firstframe {

InputFrame InputState::pressed() const {
    return {static_cast<std::uint8_t>(history[0].bits & ~history[1].bits)};
}
InputFrame InputState::released() const {
    return {static_cast<std::uint8_t>(history[1].bits & ~history[0].bits)};
}

void InputState::record(InputFrame frame, bool advance_buffer) {
    std::move_backward(history.begin(), history.end() - 1, history.end());
    history.front() = frame;
    count = std::min<std::uint8_t>(count + 1, history_size);
    for (std::size_t i = 0; i < action_ages.size(); ++i) {
        auto& age = action_ages[i];
        if (pressed().has(default_action_priority[i])) {
            age = 0;
        } else if (advance_buffer && age < expired) {
            ++age;
        }
    }
}

std::optional<Control> InputState::buffered(std::span<const Control> priority, unsigned ticks) const {
    for (auto action : priority) {
        const unsigned index = static_cast<unsigned>(action) - static_cast<unsigned>(Control::Light);
        if (index < action_ages.size() && action_ages[index] < std::min<unsigned>(ticks, expired)) {
            return action;
        }
    }
    return std::nullopt;
}

void InputState::consume(Control action) {
    const unsigned index = static_cast<unsigned>(action) - static_cast<unsigned>(Control::Light);
    if (index < action_ages.size()) {
        action_ages[index] = expired;
    }
}

int axis(InputFrame input, Control negative, Control positive, Opposites policy) {
    if (input.has(negative) && input.has(positive)) {
        if (policy == Opposites::Negative) {
            return -1;
        }
        if (policy == Opposites::Positive) {
            return 1;
        }
        return 0;
    }
    return static_cast<int>(input.has(positive)) - static_cast<int>(input.has(negative));
}

int facing_horizontal(InputFrame input, bool face_right, Opposites policy) {
    const auto direction = axis(input, Control::Left, Control::Right, policy);
    return face_right ? direction : -direction;
}
}
