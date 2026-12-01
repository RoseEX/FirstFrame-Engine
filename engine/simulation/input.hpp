#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace firstframe {

enum class Control : std::uint8_t { Left, Right, Down, Up, Light, Medium, Heavy, Special };
inline constexpr std::array default_action_priority{
    Control::Light, Control::Medium, Control::Heavy, Control::Special
};
using InputBits = std::uint64_t;
inline constexpr std::size_t direction_count = 4;
inline constexpr std::size_t action_capacity = 64 - direction_count;
constexpr InputBits bit(Control control) { return InputBits{1} << static_cast<unsigned>(control); }
constexpr Control action_control(std::size_t action) { return static_cast<Control>(direction_count + action); }

struct InputAction {
    std::string id, name;
    std::array<std::string, 2> keys;
    std::string button;
    bool operator==(const InputAction&) const = default;
};

inline constexpr std::array<std::string_view, 4> legacy_action_ids{"L", "M", "H", "S"};
using InputLayout = std::vector<InputAction>;
std::optional<Control> find_action(const InputLayout& layout, std::string_view id);
InputBits input_mask(const InputLayout& layout);

struct InputFrame {
    InputBits bits = 0;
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
    std::array<std::uint8_t, action_capacity> action_ages = [] {
        std::array<std::uint8_t, action_capacity> ages{};
        ages.fill(expired);
        return ages;
    }();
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
