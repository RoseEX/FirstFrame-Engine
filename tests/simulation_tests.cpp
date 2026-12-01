#include "core/tick_clock.hpp"
#include "simulation/match.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <chrono>
#include <limits>

using namespace firstframe;

namespace {
InputFrame input(std::initializer_list<Control> controls) {
    InputFrame frame;
    for (auto control : controls) {
        frame.bits |= bit(control);
    }
    return frame;
}

std::array<Character, 2> fighters() {
    return {Character{}, Character{}};
}
}

TEST_CASE("Fixed arithmetic saturates and defines negative rounding") {
    const auto min = std::numeric_limits<std::int32_t>::min();
    const auto max = std::numeric_limits<std::int32_t>::max();
    CHECK((Fixed::raw(max) + Fixed::pixels(1)).bits() == max);
    CHECK((Fixed::raw(min) - Fixed::pixels(1)).bits() == min);
    CHECK((Fixed::raw(-3) * Fixed::raw(32768)).bits() == -1);
    CHECK((Fixed::pixels(-3) * Fixed::pixels(4)).bits() == -12 * Fixed::scale);
    CHECK(Fixed::pixels(max).bits() == max);
}

TEST_CASE("Different presentation frame partitions produce 60 ticks per second") {
    using namespace std::chrono_literals;
    TickClock small;
    TickClock large;
    unsigned first = 0, second = 0;
    for (int i = 0; i < 1000; ++i) {
        first += small.advance(1ms);
    }
    for (int i = 0; i < 4; ++i) {
        second += large.advance(250ms);
    }
    CHECK(first == 60);
    CHECK(second == first);
    CHECK(small.advance(-1s) == 0);
    CHECK(large.advance(2s) == 15);
}

TEST_CASE("Logical input tracks edges, buffered priority and facing directions") {
    InputState state;
    const auto combination = input({Control::Light, Control::Heavy});
    state.record(combination);
    CHECK(state.pressed() == combination);
    CHECK(state.held() == combination);
    const std::array priority{Control::Heavy, Control::Light};
    CHECK(state.buffered(priority, 3) == Control::Heavy);
    state.consume(Control::Heavy);
    CHECK(state.buffered(priority, 3) == Control::Light);
    state.record(combination);
    CHECK(state.pressed() == InputFrame{});
    state.record({});
    CHECK(state.released() == combination);
    CHECK(state.buffered(priority, 3) == Control::Light);
    state.record({});
    CHECK_FALSE(state.buffered(priority, 3));
    CHECK(state.history[3] == combination);

    const auto opposite = input({Control::Left, Control::Right});
    CHECK(facing_horizontal(opposite, true, Opposites::Neutral) == 0);
    CHECK(facing_horizontal(opposite, false, Opposites::Positive) == -1);
    CHECK(facing_horizontal(opposite, false, Opposites::Negative) == 1);
}

TEST_CASE("A custom tick rate preserves elapsed round time and identifies matching snapshots") {
    using namespace std::chrono_literals;
    TickClock clock;
    CHECK(clock.advance(9ms) == 0);
    clock.set_rate(120);
    CHECK(clock.advance(1ms) == 0);
    unsigned ticks = 0;
    for (int i = 1; i < 1000; ++i) ticks += clock.advance(1ms);
    CHECK(ticks == 120);
    Stage stage;
    stage.round_seconds = 1;
    Match original(fighters(), {}, 19, stage, {}, 120);
    Match restored(fighters(), {}, 19, stage, {}, 120);
    Match wrong_rate(fighters(), {}, 19, stage, {}, 90);
    Match legacy(fighters(), {}, 19, stage);
    for (int i = 0; i < 60; ++i) {
        original.step({});
        legacy.step({});
    }
    REQUIRE(original.state().result == RoundResult::Fighting);
    REQUIRE(legacy.state().result == RoundResult::Draw);
    const auto checkpoint = original.snapshot();
    REQUIRE(restored.restore(checkpoint));
    CHECK_FALSE(wrong_rate.restore(checkpoint));
    CHECK_FALSE(legacy.restore(checkpoint));
    for (int i = 0; i < 60; ++i)
        CHECK(std::ranges::equal(original.step({}).entries(), restored.step({}).entries()));
    CHECK(original.state().result == RoundResult::Draw);
    CHECK(original.snapshot() == restored.snapshot());
}

TEST_CASE("Counted movement covers walking, crouch, jump, fall and landing") {
    auto characters = fighters();
    characters[0].movement.forward = Fixed::pixels(6);
    Match match(characters);
    match.step({input({Control::Right}), {}});
    CHECK(match.state().fighters[0].x == Fixed::pixels(-138));
    CHECK(match.state().fighters[0].motion == Motion::Forward);
    match.step({input({Control::Left}), {}});
    CHECK(match.state().fighters[0].x == Fixed::pixels(-141));
    CHECK(match.state().fighters[0].motion == Motion::Backward);
    match.step({input({Control::Down, Control::Right}), {}});
    CHECK(match.state().fighters[0].x == Fixed::pixels(-141));
    CHECK(match.state().fighters[0].motion == Motion::Crouch);

    match.step({input({Control::Up}), {}});
    REQUIRE(match.state().fighters[0].motion == Motion::Jump);
    CHECK(match.state().fighters[0].y == Fixed::pixels(11));
    bool fell = false, landed = false;
    for (int i = 0; i < 100; ++i) {
        match.step({input({Control::Up}), {}});
        const auto motion = match.state().fighters[0].motion;
        fell = fell || motion == Motion::Fall;
        landed = landed || motion == Motion::Land;
    }
    CHECK(fell);
    CHECK(landed);
    CHECK(match.state().fighters[0].y == Fixed{});
    CHECK(match.state().fighters[0].motion == Motion::Idle);
}

TEST_CASE("Stage bounds and per-frame pushboxes constrain two actors") {
    auto characters = fighters();
    AnimationFrame frame;
    frame.boxes.push_back({"", BoxKind::Push, {-30, 0, 60, 80}});
    characters[0].animations[0].frames.push_back(frame);
    characters[1].animations[0].frames.push_back(frame);
    Match match(characters);
    for (int i = 0; i < 75; ++i) {
        match.step({input({Control::Right}), input({Control::Left})});
    }
    const auto& a = match.state().fighters[0];
    const auto& b = match.state().fighters[1];
    CHECK(b.x - a.x == Fixed::pixels(60));
    CHECK(a.face_right);
    CHECK_FALSE(b.face_right);
    for (int i = 0; i < 300; ++i) {
        match.step({input({Control::Right}), {}});
    }
    CHECK(b.x == Fixed::pixels(Match::stage_right - 30));
    CHECK(b.x - a.x == Fixed::pixels(60));
    CHECK_FALSE(overlaps(place_box(frame.boxes[0].rect, a.x, a.y, a.face_right),
        place_box(frame.boxes[0].rect, b.x, b.y, b.face_right)));
}

TEST_CASE("Collision boxes mirror around the actor origin and touching edges do not hit") {
    const auto box = place_box({4, -2, 12, 8}, Fixed::pixels(100), {}, false);
    CHECK(box.left == Fixed::pixels(84));
    CHECK(box.right == Fixed::pixels(96));
    CHECK(box.bottom == Fixed::pixels(-2));
    CHECK(box.top == Fixed::pixels(6));
    CHECK_FALSE(overlaps(box, place_box({0, 0, 12, 8}, Fixed::pixels(96), {}, true)));
    CHECK(overlaps(box, place_box({0, 0, 12, 8}, Fixed::pixels(95), {}, true)));
}

TEST_CASE("Animation playback schedules frame entry events in actor order") {
    auto characters = fighters();
    AnimationFrame first, second;
    first.ticks = 2;
    first.marker = "first";
    second.ticks = 1;
    second.marker = "second";
    characters[0].animations[0].frames = {first, second};
    characters[1].animations[0] = characters[0].animations[0];
    characters[1].animations[0].loop = false;
    Match match(characters);
    const auto opened = match.step({});
    REQUIRE(opened.count == 2);
    CHECK(opened.items[0].actor == 1);
    CHECK(opened.items[0].marker == "first");
    CHECK(opened.items[1].actor == 2);
    CHECK(match.step({}).count == 0);
    const auto last = match.step({});
    REQUIRE(last.count == 2);
    CHECK(last.items[0].marker == "second");
    CHECK(last.items[0].tick == 2);
    const auto looped = match.step({});
    REQUIRE(looped.count == 1);
    CHECK(looped.items[0].marker == "first");
    CHECK(looped.items[0].actor == 1);
    CHECK(sample(characters[1].animations[0], 2000).index == 1);
}

TEST_CASE("Snapshots have a canonical checksum and reject invalid bytes transactionally") {
    Match match(fighters());
    CHECK(match.snapshot().size() == 2484);
    CHECK(match.checksum() == 0xe2f7b53e07da653aull);
    const auto original = match.snapshot();
    auto invalid = original;
    invalid[0] = 1;
    CHECK_FALSE(match.restore(invalid));
    invalid = original;
    invalid[20] = 0;
    CHECK_FALSE(match.restore(invalid));
    CHECK_FALSE(match.restore(std::span(original).first(30)));
    CHECK(match.snapshot() == original);
}

TEST_CASE("Restoring a live snapshot reproduces events, input history, RNG and state") {
    auto characters = fighters();
    AnimationFrame animation;
    animation.marker = "step";
    characters[0].animations[0].frames.push_back(animation);
    Match original(characters, {}, 87);
    Match restored(characters, {}, 1);
    for (int i = 0; i < 20; ++i) {
        original.step({i == 7 ? input({Control::Up}) : input({Control::Right}), {}});
        original.next_random();
    }
    REQUIRE(restored.restore(original.snapshot()));
    CHECK(restored.state() == original.state());
    for (int i = 0; i < 120; ++i) {
        PlayerInputs inputs{input({Control::Left, Control::Light}),
            i % 11 == 0 ? input({Control::Up, Control::Medium}) : input({Control::Right})};
        const auto a = original.step(inputs);
        const auto b = restored.step(inputs);
        CHECK(std::ranges::equal(a.entries(), b.entries()));
        CHECK(original.next_random() == restored.next_random());
        REQUIRE(original.snapshot() == restored.snapshot());
        REQUIRE(original.checksum() == restored.checksum());
    }
}
