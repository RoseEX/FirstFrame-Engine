#include "simulation/match.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>

using namespace firstframe;

namespace {
InputFrame press(Control control) {
    return {bit(control)};
}

InputFrame press(Control first, Control second) {
    return {static_cast<std::uint8_t>(bit(first) | bit(second))};
}

bool has(const TickEvents& events, EventKind kind) {
    return std::ranges::any_of(events.entries(), [kind](const auto& event) { return event.kind == kind; });
}

Stage arena() {
    Stage stage;
    stage.spawn = {-24, 24};
    return stage;
}

std::array<Character, 2> roster() {
    std::array<Character, 2> characters{};
    for (auto& character : characters) {
        character.movement.forward = character.movement.backward = {};
        for (std::size_t i = 0; i < character.attacks.size(); ++i) {
            auto& attack = character.attacks[i];
            attack = starter_attack(i);
            attack.startup = 0;
            attack.active = 1;
            attack.recovery = 12;
            attack.hitstop = attack.knockback = 0;
            attack.hitstun = 8;
            attack.damage = 100;
            attack.hitbox = {0, 0, 64, 48};
        }
    }
    return characters;
}
}

TEST_CASE("Motion recognition requires ordered directions within the window and allows trailing neutral") {
    Command command;
    command.motion = {2, 3, 6};
    CommandInput history;
    for (auto direction : {2, 2, 3, 6, 5, 5}) {
        history.record(static_cast<std::uint8_t>(direction));
    }
    CHECK(history.recognizes(command));
    command.end_grace = 1;
    CHECK_FALSE(history.recognizes(command));
    command.end_grace = 3;
    command.motion_ticks = 4;
    CHECK_FALSE(history.recognizes(command));
    command.motion_ticks = 18;
    command.motion = {3, 2, 6};
    CHECK_FALSE(history.recognizes(command));
    command.motion = {2, 6};
    CHECK_FALSE(history.recognizes(command));
    CHECK(numpad_direction(press(Control::Down, Control::Right), true, {}) == 3);
    CHECK(numpad_direction(press(Control::Down, Control::Left), false, {}) == 3);
    CHECK(numpad_direction(press(Control::Left, Control::Right), false, {}) == 5);
}

TEST_CASE("Charges require an uninterrupted hold and survive a snapshot before release") {
    auto characters = roster();
    Command command;
    command.name = "Charge";
    command.motion = {6};
    command.charge_direction = 4;
    command.charge_ticks = 5;
    command.target = 3;
    characters[1].commands = {command};
    characters[1].button_fallback = false;
    Match match(characters, {}, 1, arena());
    match.step({InputFrame{}, press(Control::Right)});
    match.step({});
    for (int tick = 0; tick < 4; ++tick) {
        match.step({InputFrame{}, press(Control::Down, Control::Right)});
    }
    CHECK_FALSE(has(match.step({InputFrame{}, press(Control::Left, Control::Light)}), EventKind::CommandMatched));
    for (int tick = 0; tick < 5; ++tick) {
        match.step({InputFrame{}, press(Control::Down, Control::Right)});
    }
    Match restored(characters, {}, 1, arena());
    REQUIRE(restored.restore(match.snapshot()));
    const PlayerInputs release{InputFrame{}, press(Control::Left, Control::Light)};
    const auto original = match.step(release);
    const auto replay = restored.step(release);
    CHECK(std::ranges::equal(original.entries(), replay.entries()));
    CHECK(has(original, EventKind::CommandMatched));
    CHECK(match.state().fighters[1].attack_slot == 3);
    CHECK(match.snapshot() == restored.snapshot());
}

TEST_CASE("Available custom commands use priority then order before direct button fallback") {
    auto characters = roster();
    auto& fighter = characters[0];
    Command motion;
    motion.motion = {2, 3, 6};
    motion.priority = -1;
    motion.target = 2;
    Command alternate = motion;
    alternate.target = 3;
    fighter.commands = {motion, alternate};

    const auto play = [&](std::uint8_t expected) {
        Match match(characters, {}, 1, arena());
        match.step({press(Control::Down), {}});
        match.step({press(Control::Down, Control::Right), {}});
        const auto events = match.step({press(Control::Right, Control::Light), {}});
        CHECK(has(events, EventKind::CommandMatched));
        CHECK(match.state().fighters[0].attack_slot == expected);
    };
    play(2);
    fighter.commands[1].priority = -2;
    play(3);
    fighter.attacks[3].enabled = false;
    play(2);
    Match fallback(characters, {}, 1, arena());
    CHECK_FALSE(has(fallback.step({press(Control::Light), {}}), EventKind::CommandMatched));
    CHECK(fallback.state().fighters[0].attack_slot == 0);
    fighter.button_fallback = false;
    Match disabled(characters, {}, 1, arena());
    disabled.step({press(Control::Light), {}});
    CHECK(disabled.state().fighters[0].attack_slot == no_attack);
}

TEST_CASE("A buffered motion during hitstop produces a deterministic scaled cancel chain") {
    auto characters = roster();
    auto& fighter = characters[0];
    fighter.combo_decay = 30;
    fighter.combo_minimum = 55;
    fighter.attacks[0].hitstop = 8;
    fighter.attacks[0].cancels.push_back({"", 1, 0, 1, CancelCondition::Hit});
    fighter.attacks[1].cancels.push_back({"", 2, 0, 1, CancelCondition::Hit});
    Command motion;
    motion.motion = {2, 3, 6};
    motion.motion_ticks = 3;
    motion.target = 1;
    motion.button = 3;
    fighter.commands.push_back(motion);
    Match match(characters, {}, 1, arena());
    REQUIRE(has(match.step({press(Control::Light), {}}), EventKind::Hit));
    match.step({press(Control::Down), {}});
    match.step({press(Control::Down, Control::Right), {}});
    CHECK(match.step({press(Control::Right, Control::Special), {}}).count == 0);
    Match restored(characters, {}, 42, arena());
    REQUIRE(restored.restore(match.snapshot()));
    for (int tick = 0; tick < 5; ++tick) {
        CHECK(match.step({}).count == 0);
        CHECK(restored.step({}).count == 0);
    }
    const auto second = match.step({});
    const auto replay = restored.step({});
    CHECK(std::ranges::equal(second.entries(), replay.entries()));
    CHECK(has(second, EventKind::CommandMatched));
    CHECK(has(second, EventKind::AttackCanceled));
    CHECK(match.snapshot() == restored.snapshot());
    CHECK(match.state().fighters[1].combo_damage == 170);
    CHECK(match.state().fighters[1].combo_scale == 70);
    CHECK(has(match.step({press(Control::Heavy), {}}), EventKind::AttackCanceled));
    CHECK(match.state().fighters[1].combo_hits == 3);
    CHECK(match.state().fighters[1].combo_damage == 225);
    CHECK(match.state().fighters[1].combo_scale == 55);
    REQUIRE(restored.restore(match.snapshot()));
    for (int tick = 0; tick < 13; ++tick) {
        match.step({});
    }
    CHECK(match.state().fighters[1].combo_hits == 0);
    REQUIRE(has(match.step({press(Control::Heavy), {}}), EventKind::Hit));
    CHECK(match.state().fighters[1].combo_damage == 100);
}

TEST_CASE("Cancel routes distinguish hits, blocks and whiffs within the authored window") {
    auto characters = roster();
    auto& fighter = characters[0];
    auto& routes = fighter.attacks[0].cancels;
    routes = {{"", 1, 0, 1, CancelCondition::Hit}};
    const auto route_works = [&](Stage stage, InputFrame defender, bool in_window) {
        Match match(characters, {}, 1, stage);
        match.step({press(Control::Light), defender});
        if (!in_window) {
            match.step({InputFrame{}, defender});
        }
        return has(match.step({press(Control::Medium), defender}), EventKind::AttackCanceled);
    };
    auto far = arena();
    far.spawn = {-100, 100};
    CHECK(route_works(arena(), {}, true));
    CHECK_FALSE(route_works(arena(), {}, false));
    CHECK_FALSE(route_works(arena(), press(Control::Right), true));
    CHECK_FALSE(route_works(far, {}, true));
    routes[0].condition = CancelCondition::Block;
    CHECK_FALSE(route_works(arena(), {}, true));
    CHECK(route_works(arena(), press(Control::Right), true));
    routes[0].condition = CancelCondition::HitOrBlock;
    CHECK(route_works(arena(), {}, true));
    CHECK(route_works(arena(), press(Control::Right), true));
    CHECK_FALSE(route_works(far, {}, true));
    routes[0].condition = CancelCondition::Any;
    CHECK(route_works(far, {}, true));
}

TEST_CASE("A delayed projectile cannot confirm a later instance of the same move") {
    auto characters = roster();
    auto& projectile = characters[0].attacks[0];
    projectile.recovery = 1;
    projectile.hitbox = {0, 0, 8, 48};
    projectile.advanced.kind = AttackKind::Projectile;
    projectile.advanced.projectile_speed = 4;
    projectile.cancels = {{"", 1, 0, 1, CancelCondition::Hit}};
    auto stage = arena();
    stage.spawn = {-24, 8};
    Match match(characters, {}, 1, stage);
    REQUIRE(has(match.step({press(Control::Light), {}}), EventKind::ProjectileSpawned));
    match.step({});
    REQUIRE(has(match.step({press(Control::Light), {}}), EventKind::ProjectileSpawned));
    REQUIRE(has(match.step({}), EventKind::Hit));
    REQUIRE(match.state().fighters[0].attack_generation == 2);
    CHECK(match.state().fighters[0].confirm == Confirm::None);
    Match restored(characters, {}, 1, stage);
    CHECK(restored.restore(match.snapshot()));
}
