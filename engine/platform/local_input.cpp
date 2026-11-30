#include "platform/local_input.hpp"
#include <algorithm>

namespace firstframe {
namespace {
constexpr LocalInput::PadMap default_pad{
    SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
    SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_UP,
    SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_SOUTH
};
}

LocalInput::LocalInput(bool discover_pads)
    : keys{{{SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_S, SDL_SCANCODE_W,
            SDL_SCANCODE_F, SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_J},
           {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_DOWN, SDL_SCANCODE_UP,
            SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_3, SDL_SCANCODE_KP_4}}},
      buttons{default_pad, default_pad} {
    if (!discover_pads) {
        return;
    }
    int count = 0;
    SDL_JoystickID* devices = SDL_GetGamepads(&count);
    for (int i = 0; i < count; ++i) {
        attach(devices[i]);
    }
    SDL_free(devices);
}

LocalInput::~LocalInput() {
    for (auto* pad : pads_) {
        if (pad) {
            SDL_CloseGamepad(pad);
        }
    }
}

void LocalInput::attach(SDL_JoystickID device) {
    for (auto* pad : pads_) {
        if (pad && SDL_GetGamepadID(pad) == device) {
            return;
        }
    }
    const auto slot = std::find(pads_.begin(), pads_.end(), nullptr);
    if (slot != pads_.end()) {
        *slot = SDL_OpenGamepad(device);
    }
}

void LocalInput::clear() {
    held_keys_.fill(false);
    tapped_keys_.fill(false);
    for (auto& tapped : tapped_buttons_) {
        tapped.fill(false);
    }
}

void LocalInput::capture(std::size_t player, std::size_t control) {
    remap_ = Mapping{player, control};
}

void LocalInput::event(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        clear();
        remap_.reset();
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
        attach(event.gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        for (std::size_t i = 0; i < pads_.size(); ++i) {
            auto*& pad = pads_[i];
            if (pad && SDL_GetGamepadID(pad) == event.gdevice.which) {
                SDL_CloseGamepad(pad);
                pad = nullptr;
                tapped_buttons_[i].fill(false);
            }
        }
        // A third connected pad can now fill the available slot.
        {
            int count = 0;
            SDL_JoystickID* devices = SDL_GetGamepads(&count);
            for (int i = 0; i < count; ++i) {
                attach(devices[i]);
            }
            SDL_free(devices);
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (event.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT) {
            if (remap_) {
                buttons[remap_->player][remap_->control] = static_cast<SDL_GamepadButton>(event.gbutton.button);
                remap_.reset();
                break;
            }
            for (std::size_t i = 0; i < pads_.size(); ++i) {
                if (pads_[i] && SDL_GetGamepadID(pads_[i]) == event.gbutton.which) {
                    tapped_buttons_[i][event.gbutton.button] = true;
                }
            }
        }
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        const auto key = event.key.scancode;
        if (key <= SDL_SCANCODE_UNKNOWN || key >= SDL_SCANCODE_COUNT) {
            break;
        }
        const bool down = event.type == SDL_EVENT_KEY_DOWN;
        if (down && !event.key.repeat && remap_) {
            if (key != SDL_SCANCODE_ESCAPE) {
                keys[remap_->player][remap_->control] = key;
            }
            remap_.reset();
            break;
        }
        held_keys_[key] = down;
        if (down && !event.key.repeat) {
            tapped_keys_[key] = true;
        }
        break;
    }
    default:
        break;
    }
}

PlayerInputs LocalInput::take() {
    PlayerInputs inputs;
    for (std::size_t player = 0; player < inputs.size(); ++player) {
        auto* pad = pads_[player];
        for (std::size_t control = 0; control < keys[player].size(); ++control) {
            const auto key = keys[player][control];
            const auto button = buttons[player][control];
            const bool joy = pad && (SDL_GetGamepadButton(pad, button) || tapped_buttons_[player][button]);
            if (held_keys_[key] || tapped_keys_[key] || joy) {
                inputs[player].bits |= bit(static_cast<Control>(control));
            }
        }
        if (pad) {
            const auto x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
            const auto y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
            constexpr int deadzone = 16000;
            if (x < -deadzone) { inputs[player].bits |= bit(Control::Left); }
            if (x > deadzone) { inputs[player].bits |= bit(Control::Right); }
            if (y < -deadzone) { inputs[player].bits |= bit(Control::Up); }
            if (y > deadzone) { inputs[player].bits |= bit(Control::Down); }
        }
        tapped_buttons_[player].fill(false);
    }
    tapped_keys_.fill(false);
    return inputs;
}
}
