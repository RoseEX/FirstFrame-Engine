#include "platform/local_input.hpp"
#include "platform/sprites.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <memory>
#include <stdexcept>

using namespace firstframe;

TEST_CASE("Scaled and flipped sprites preserve their actor origin in either facing") {
    AnimationFrame frame;
    frame.origin_x = 20;
    frame.origin_y = 72;
    const SDL_FRect source{128, 0, 100, 80};
    const SpriteAppearance appearance{25, true};
    const auto right = place_sprite(frame, appearance, source, 50, 10, true);
    CHECK(right.flipped);
    CHECK(right.left == 30);
    CHECK(right.top == 28);
    CHECK(right.width == 25);
    CHECK(right.height == 20);
    const auto left = place_sprite(frame, appearance, source, 50, 10, false);
    CHECK_FALSE(left.flipped);
    CHECK(left.left == 45);
    CHECK(left.top == right.top);
    const auto original = place_sprite(frame, {}, source, 50, 10, true);
    CHECK_FALSE(original.flipped);
    CHECK(original.left == 30);
    CHECK(original.height == 80);
}

namespace {
struct GamepadSession {
    GamepadSession() {
        if (!SDL_Init(SDL_INIT_GAMEPAD)) {
            throw std::runtime_error(SDL_GetError());
        }
    }
    ~GamepadSession() { SDL_Quit(); }
};

void key(LocalInput& input, SDL_Scancode code, Uint32 type) {
    SDL_Event event{};
    event.type = type;
    event.key.scancode = code;
    input.event(event);
}

void pump(LocalInput& input) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        input.event(event);
    }
}
}

TEST_CASE("Desktop keyboard taps survive a render frame and can be remapped") {
    const GamepadSession session;
    LocalInput input(false);
    key(input, SDL_SCANCODE_F, SDL_EVENT_KEY_DOWN);
    key(input, SDL_SCANCODE_F, SDL_EVENT_KEY_UP);
    CHECK(input.take()[0].has(Control::Light));
    CHECK_FALSE(input.take()[0].has(Control::Light));

    input.capture(1, static_cast<unsigned>(Control::Special));
    key(input, SDL_SCANCODE_K, SDL_EVENT_KEY_DOWN);
    CHECK_FALSE(input.capturing());
    CHECK_FALSE(input.take()[1].has(Control::Special));
    key(input, SDL_SCANCODE_K, SDL_EVENT_KEY_UP);
    key(input, SDL_SCANCODE_K, SDL_EVENT_KEY_DOWN);
    CHECK(input.take()[1].has(Control::Special));
    CHECK(input.take()[1].has(Control::Special));
}

TEST_CASE("Custom physical remaps preserve action identity when the project reorders its actions") {
    const GamepadSession session;
    LocalInput input(false);
    InputLayout layout{{"z", "Sixth", {"K", "Keypad 6"}, "rightshoulder"},
        {"a", "One"}, {"b", "Two"}, {"c", "Three"}, {"d", "Four"}, {"e", "Five"}};
    input.configure(layout);
    const auto custom = find_action(layout, "z").value();
    key(input, SDL_SCANCODE_K, SDL_EVENT_KEY_DOWN);
    key(input, SDL_SCANCODE_K, SDL_EVENT_KEY_UP);
    CHECK(input.take()[0].has(custom));
    input.capture(0, static_cast<std::size_t>(custom));
    key(input, SDL_SCANCODE_P, SDL_EVENT_KEY_DOWN);
    std::ranges::reverse(layout);
    input.configure(layout);
    CHECK(find_action(layout, "z") == custom);
    CHECK(layout.back().keys[0] == "K");
    key(input, SDL_SCANCODE_P, SDL_EVENT_KEY_DOWN);
    key(input, SDL_SCANCODE_P, SDL_EVENT_KEY_UP);
    CHECK(input.take()[0].has(custom));
}

TEST_CASE("A virtual SDL gamepad maps axes and remappable buttons to logical controls") {
    const GamepadSession session;
    LocalInput input(false);
    SDL_VirtualJoystickDesc description;
    SDL_INIT_INTERFACE(&description);
    description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    description.naxes = 1;
    description.axis_mask = 1u << SDL_GAMEPAD_AXIS_LEFTX;
    description.nbuttons = 2;
    description.button_mask = (1u << SDL_GAMEPAD_BUTTON_SOUTH) | (1u << SDL_GAMEPAD_BUTTON_WEST);
    const auto id = SDL_AttachVirtualJoystick(&description);
    INFO(SDL_GetError());
    REQUIRE(id != 0);

    const std::unique_ptr<SDL_Joystick, decltype(&SDL_CloseJoystick)> joystick(
        SDL_OpenJoystick(id), SDL_CloseJoystick);
    REQUIRE(joystick);
    SDL_Event added{};
    added.type = SDL_EVENT_GAMEPAD_ADDED;
    added.gdevice.which = id;
    input.event(added);
    REQUIRE(SDL_SetJoystickVirtualAxis(joystick.get(), 0, 24500));
    REQUIRE(SDL_SetJoystickVirtualButton(joystick.get(), 0, true));
    SDL_UpdateJoysticks();
    pump(input);
    CHECK(input.take()[0].has(Control::Right));
    CHECK(input.take()[0].has(Control::Special));

    input.capture(0, static_cast<unsigned>(Control::Heavy));
    REQUIRE(SDL_SetJoystickVirtualButton(joystick.get(), 1, true));
    SDL_UpdateJoysticks();
    pump(input);
    CHECK_FALSE(input.capturing());
    CHECK(input.take()[0].has(Control::Heavy));

    REQUIRE(SDL_DetachVirtualJoystick(id));
    pump(input);
    CHECK_FALSE(input.take()[0].has(Control::Right));
}
