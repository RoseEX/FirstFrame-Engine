#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace firstframe {

enum class Control : std::uint8_t { Left, Right, Down, Up, Light, Medium, Heavy, Special };
inline constexpr std::array default_action_priority{
    Control::Light, Control::Medium, Control::Heavy, Control::Special
};
constexpr std::uint8_t bit(Control control) { return 1u << static_cast<unsigned>(control); }

struct InputFrame {
    std::uint8_t bits = 0;
    constexpr bool has(Control control) const { return (bits & bit(control)) != 0; }
    bool operator==(const InputFrame&) const = default;
};

enum class Opposites { Neutral, Negative, Positive };
struct InputRules {
    Opposites horizontal = Opposites::Neutral;
    Opposites vertical = Opposites::Neutral;
};

struct InputState {
    static constexpr std::uint8_t history_size = 12;
    static constexpr std::uint8_t expired = history_size;
    std::array<InputFrame, history_size> history{}; // Newest sample first.
    std::array<std::uint8_t, 4> action_ages{expired, expired, expired, expired};
    std::uint8_t count = 0;
    InputFrame held() const { return history[0]; }
    InputFrame pressed() const;
    InputFrame released() const;
    std::optional<Control> buffered(std::span<const Control> priority, unsigned ticks) const;
    void consume(Control action);
    void record(InputFrame frame, bool advance_buffer = true);
    bool operator==(const InputState&) const = default;
};

int axis(InputFrame input, Control negative, Control positive, Opposites policy);
int facing_horizontal(InputFrame input, bool face_right, Opposites policy);
}
