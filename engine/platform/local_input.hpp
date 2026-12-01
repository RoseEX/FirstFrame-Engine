#pragma once
#include "simulation/match.hpp"

#include <SDL3/SDL.h>
#include <optional>

namespace firstframe {

inline constexpr std::array<const char*, 8> control_names{"Left", "Right", "Down", "Up", "L", "M", "H", "S"};

class LocalInput {
public:
    using KeyMap = std::array<SDL_Scancode, direction_count + action_capacity>;
    using PadMap = std::array<SDL_GamepadButton, direction_count + action_capacity>;
    std::array<KeyMap, 2> keys;
    std::array<PadMap, 2> buttons;

    explicit LocalInput(bool discover_pads = true);
    ~LocalInput();
    LocalInput(const LocalInput&) = delete;
    LocalInput& operator=(const LocalInput&) = delete;

    void event(const SDL_Event& event);
    void clear();
    void configure(const InputLayout& layout);
    PlayerInputs take();
    void capture(std::size_t player, std::size_t control);
    bool capturing() const { return remap_.has_value(); }

private:
    struct Mapping { std::size_t player, control; };
    std::optional<Mapping> remap_;
    InputLayout layout_;
    std::array<SDL_Gamepad*, 2> pads_{};
    std::array<bool, SDL_SCANCODE_COUNT> held_keys_{};
    std::array<bool, SDL_SCANCODE_COUNT> tapped_keys_{};
    std::array<std::array<bool, SDL_GAMEPAD_BUTTON_COUNT>, 2> tapped_buttons_{};

    void attach(SDL_JoystickID device);
};
}
