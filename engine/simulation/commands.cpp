#include "simulation/commands.hpp"

#include <algorithm>

namespace firstframe {
namespace {
bool held_charge(std::uint8_t sampled, std::uint8_t required) {
    if (sampled == 0) {
        return false;
    }
    if (sampled == required) {
        return true;
    }
    const int horizontal = (sampled - 1) % 3 - 1;
    const int vertical = (sampled - 1) / 3 - 1;
    return (required == 4 && horizontal < 0) || (required == 6 && horizontal > 0) ||
        (required == 2 && vertical < 0) || (required == 8 && vertical > 0);
}
}

void CommandInput::record(std::uint8_t direction) {
    directions[cursor] = direction;
    cursor = static_cast<std::uint16_t>((cursor + 1) % capacity);
    size = std::min<std::uint16_t>(size + 1, capacity);
}

std::uint8_t CommandInput::recent(std::size_t age) const {
    return age < size ? directions[(cursor + capacity - 1 - age) % capacity] : 0;
}

bool CommandInput::recognizes(const Command& command) const {
    std::size_t age = 0;
    const auto window = static_cast<std::size_t>(command.motion_ticks);
    if (!command.motion.empty()) {
        const auto grace = static_cast<std::size_t>(command.end_grace);
        while (age < grace && recent(age) == 5 && command.motion.back() != 5) {
            ++age;
        }
        for (auto step = command.motion.rbegin(); step != command.motion.rend(); ++step) {
            const auto matches = [&](std::uint8_t direction) {
                return command.permissive ? held_charge(direction, *step) : direction == *step;
            };
            if (age >= window || !matches(recent(age))) {
                return false;
            }
            const auto next = step + 1;
            if (next != command.motion.rend() || command.charge_direction != 0) {
                // Consume a held input as one transition. A second occurrence needs a release.
                ++age;
                while (age < window && matches(recent(age)) &&
                    (recent(age) == *step || next == command.motion.rend() || recent(age) != *next)) {
                    ++age;
                }
                if (next == command.motion.rend() || *next != 5) {
                    while (age < window && recent(age) == 5) {
                        ++age;
                    }
                }
                if (age >= window) {
                    return false;
                }
            }
        }
    }
    for (int tick = 0; command.charge_direction != 0 && tick < command.charge_ticks; ++tick) {
        if (!held_charge(recent(age + tick), command.charge_direction)) {
            return false;
        }
    }
    return true;
}

std::uint8_t numpad_direction(InputFrame input, bool face_right, InputRules rules) {
    return static_cast<std::uint8_t>(5 + facing_horizontal(input, face_right, rules.horizontal) +
        axis(input, Control::Down, Control::Up, rules.vertical) * 3);
}

bool CancelRoute::allows(std::uint64_t frame, Confirm confirm) const {
    if (frame < static_cast<unsigned>(first) || frame - first >= static_cast<unsigned>(ticks)) {
        return false;
    }
    return condition == CancelCondition::Any ||
        (confirm == Confirm::Hit && condition != CancelCondition::Block) ||
        (confirm == Confirm::Block && condition != CancelCondition::Hit);
}
}
