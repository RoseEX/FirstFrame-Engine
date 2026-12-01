#include "simulation/match.hpp"
#include "project/project.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>

using namespace firstframe;

namespace {
Stage arena() {
    Stage stage;
    stage.spawn = {-24, 24};
    return stage;
}

std::array<Character, 2> roster() {
    std::array<Character, 2> characters{};
    for (auto& character : characters) {
        character.movement.backward = {};
        for (std::size_t i = 0; i < character.attacks.size(); ++i) {
            character.attacks[i] = starter_attack(i);
        }
    }
    return characters;
}

InputFrame press(Control input) {
    return {bit(input)};
}

bool has(const TickEvents& events, EventKind kind) {
    return std::ranges::any_of(events.entries(), [kind](const auto& event) { return event.kind == kind; });
}
}

TEST_CASE("All four logical slots use their authored frame data and only hit once per attack") {
    const auto characters = roster();
    for (std::size_t slot = 0; slot < default_action_priority.size(); ++slot) {
        Match match(characters, {}, 1, arena());
        const auto& attack = characters[0].attacks[slot];
        match.step({press(default_action_priority[slot]), {}});
        REQUIRE(match.state().fighters[0].attack_slot == slot);
        for (int tick = 1; tick < attack.startup; ++tick) {
            CHECK_FALSE(has(match.step({}), EventKind::Hit));
        }
        CHECK(match.state().fighters[1].health == 1000);
        CHECK(has(match.step({}), EventKind::Hit));
        CHECK(match.state().fighters[1].health == 1000 - attack.damage);
        for (int tick = 0; tick < attack.hitstop + attack.active + attack.recovery + 2; ++tick) {
            CHECK_FALSE(has(match.step({}), EventKind::Hit));
        }
        CHECK(match.state().fighters[0].attack_slot == no_attack);
    }
}

TEST_CASE("Blocking preserves health and hitstop freezes motion while capturing inputs") {
    auto characters = roster();
    auto& attack = characters[0].attacks[0];
    attack.startup = 0;
    Match match(characters, {}, 1, arena());
    CHECK(has(match.step({press(Control::Light), press(Control::Right)}), EventKind::Blocked));
    CHECK(match.state().fighters[1].health == 1000);
    CHECK(match.state().fighters[1].motion == Motion::Blocking);
    CHECK(match.state().fighters[1].stun == attack.blockstun);
    const auto contact = match.state();
    for (int i = 0; i < attack.hitstop; ++i) {
        CHECK(match.step({press(Control::Medium), {}}).count == 0);
        CHECK(match.state().fighters[0].motion_tick == contact.fighters[0].motion_tick);
        CHECK(match.state().fighters[1].x == contact.fighters[1].x);
        CHECK(match.state().round_ticks == contact.round_ticks);
        CHECK(match.state().fighters[0].input.action_ages[1] == 0);
    }
    match.step({});
    CHECK(match.state().fighters[1].x > contact.fighters[1].x);
    CHECK(match.state().fighters[1].stun == attack.blockstun - 1);
}

TEST_CASE("Simultaneous attacks trade and a double knockout ends the round as a draw") {
    auto characters = roster();
    for (auto& character : characters) {
        character.max_health = 20;
        character.attacks[0].startup = 0;
    }
    Match match(characters, {}, 1, arena());
    const auto events = match.step({press(Control::Light), press(Control::Light)});
    const auto history = events.entries();
    REQUIRE(history.size() >= 3);
    CHECK(history[0].kind == EventKind::Hit);
    CHECK(history[0].actor == 1);
    CHECK(history[1].kind == EventKind::Hit);
    CHECK(history[1].actor == 2);
    CHECK(history.back().kind == EventKind::RoundEnded);
    CHECK(match.state().fighters[0].motion == Motion::Knockout);
    CHECK(match.state().fighters[1].motion == Motion::Knockout);
    CHECK(match.state().result == RoundResult::Draw);
    const auto closed = match.snapshot();
    CHECK(match.step({}).count == 0);
    CHECK(match.snapshot() == closed);
    Match restored(characters, {}, 1, arena());
    REQUIRE(restored.restore(closed));
    CHECK(restored.state() == match.state());
}

TEST_CASE("Attacks can use mirrored boxes attached only to active artwork") {
    auto characters = roster();
    auto& attack = characters[1].attacks[0];
    attack.startup = 1;
    attack.active = 2;
    attack.frame_hitboxes = true;
    AnimationFrame blank, live;
    blank.ticks = 1;
    live.ticks = 2;
    live.boxes.push_back({"", BoxKind::Hit, {13, 30, 60, 35}});
    characters[1].animations[static_cast<std::size_t>(attack.clip)] = {false, {blank, live}};
    Match match(characters, {}, 1, arena());
    CHECK_FALSE(has(match.step({InputFrame{}, press(Control::Light)}), EventKind::Hit));
    CHECK(match.collision_boxes(1, BoxKind::Hit).empty());
    CHECK(has(match.step({}), EventKind::Hit));
    CHECK(match.state().fighters[0].motion == Motion::Hitstun);
    CHECK(match.state().fighters[0].stun == attack.hitstun);
}

TEST_CASE("Tag teams share meter and restore a switched lineup and input latch") {
    auto leads = roster();
    leads[0].id = "lead";
    leads[0].meter_max = 100;
    leads[0].meter_start = 35;
    auto reserve = leads[0];
    reserve.id = "reserve";
    reserve.meter_max = 200;
    reserve.meter_start = 170;
    reserve.max_health = 500;
    ReserveLineups reserves{{{reserve}, {leads[1]}}};
    TagRules tag;
    tag.enabled = true;
    tag.cooldown = 2;
    tag.action = "M";
    Match match(leads, {}, 1, arena(), {}, 60, tag, reserves);
    CHECK(has(match.step({press(Control::Medium), {}}), EventKind::Tagged));
    CHECK(match.character(0).id == "reserve");
    CHECK(match.state().fighters[0].health == 500);
    CHECK(match.state().fighters[0].meter == 35);
    CHECK(match.meter_max(0) == 200);
    const auto saved = match.snapshot();
    Match restored(leads, {}, 1, arena(), {}, 60, tag, reserves);
    REQUIRE(restored.restore(saved));
    CHECK(restored.snapshot() == saved);
    CHECK_FALSE(has(restored.step({press(Control::Medium), {}}), EventKind::Tagged));
    restored.step({});
    CHECK(has(restored.step({press(Control::Medium), {}}), EventKind::Tagged));
    CHECK(restored.character(0).id == "lead");
    CHECK(restored.state().fighters[0].meter == 35);
}

TEST_CASE("A knockout brings in the next living fighter when configured") {
    auto leads = roster();
    leads[0].attacks[0].startup = 0;
    leads[1].max_health = 20;
    auto reserve = leads[1];
    reserve.id = "reserve";
    reserve.max_health = 600;
    ReserveLineups reserves{{{leads[0]}, {reserve}}};
    TagRules tag;
    tag.enabled = true;
    tag.manual = false;
    Match match(leads, {}, 1, arena(), {}, 60, tag, reserves);
    const auto result = match.step({press(Control::Light), {}});
    CHECK(has(result, EventKind::Tagged));
    CHECK_FALSE(has(result, EventKind::RoundEnded));
    CHECK(match.character(1).id == "reserve");
    CHECK(match.member_health(1, 0) == 0);
    CHECK(match.member_health(1, 1) == 600);
    Match restored(leads, {}, 1, arena(), {}, 60, tag, reserves);
    REQUIRE(restored.restore(match.snapshot()));
    CHECK(restored.state() == match.state());

    tag.replace_on_ko = false;
    Match no_replacement(leads, {}, 1, arena(), {}, 60, tag, reserves);
    CHECK(has(no_replacement.step({press(Control::Light), {}}), EventKind::RoundEnded));
    CHECK(no_replacement.state().result == RoundResult::Player1);
}

TEST_CASE("A custom priority selects the opening move from simultaneously pressed actions") {
    auto characters = roster();
    characters[0].attack_priority = {3, 2, 1, 0};
    Match match(characters, {}, 1, arena());
    const auto simultaneous = InputFrame{static_cast<std::uint8_t>(bit(Control::Light) | bit(Control::Special))};
    match.step({simultaneous, {}});
    CHECK(match.state().fighters[0].attack_slot == 3);
    CHECK(match.state().fighters[0].input.action_ages[3] == InputState::expired);
    CHECK(match.state().fighters[0].input.action_ages[0] == 0);
}

TEST_CASE("Combat snapshot replay preserves hitstop, knockback, and outcome") {
    auto characters = roster();
    characters[0].attacks[0].startup = 0;
    Match original(characters, {}, 1, arena());
    REQUIRE(has(original.step({press(Control::Light), {}}), EventKind::Hit));
    Match restored(characters, {}, 1, arena());
    REQUIRE(restored.restore(original.snapshot()));
    for (int i = 0; i < 80; ++i) {
        const PlayerInputs inputs{i % 10 == 0 ? press(Control::Medium) : InputFrame{},
            i % 14 == 0 ? press(Control::Left) : InputFrame{}};
        const auto a = original.step(inputs);
        const auto b = restored.step(inputs);
        REQUIRE(std::ranges::equal(a.entries(), b.entries()));
        REQUIRE(original.checksum() == restored.checksum());
    }
}

TEST_CASE("Stages drive spawn, ground, bounds and round time") {
    auto characters = roster();
    auto stage = arena();
    stage.spawn = {-70, 80};
    stage.ground = 45;
    stage.round_seconds = 1;
    Match match(characters, {}, 1, stage);
    CHECK(match.state().fighters[0].x == Fixed::pixels(-70));
    CHECK(match.state().fighters[0].y == Fixed::pixels(45));
    for (int i = 0; i < 59; ++i) {
        match.step({});
    }
    CHECK(match.state().result == RoundResult::Fighting);
    CHECK(has(match.step({}), EventKind::RoundEnded));
    CHECK(match.state().result == RoundResult::Draw);
}

TEST_CASE("Rooftop Relay loads with two fighters, a stage, and all four moves on both sides") {
    const auto file = path_from_utf8(FIRSTFRAME_DEMO_PROJECT);
    const auto demo = load_project(file);
    REQUIRE(demo.characters.size() == 2);
    REQUIRE(demo.stages.size() == 1);
    REQUIRE(std::filesystem::is_regular_file(sprite_path(file, demo.stages[0].background)));
    for (std::size_t attacker = 0; attacker < demo.characters.size(); ++attacker) {
        const auto& fighter = demo.characters[attacker];
        const auto& idle = animation_for(fighter, Motion::Idle);
        REQUIRE(idle.frames.size() > 1);
        CHECK(std::filesystem::is_regular_file(sprite_path(file, idle.frames[0].sprite)));
        for (std::size_t slot = 0; slot < fighter.attacks.size(); ++slot) {
            const auto& move = fighter.attacks[slot];
            REQUIRE(move.enabled);
            Match match({demo.characters[0], demo.characters[1]}, {}, 1, demo.stages[0]);
            for (int tick = 0; tick < 15; ++tick) {
                match.step({press(Control::Right), press(Control::Left)});
            }
            PlayerInputs inputs{};
            inputs[attacker] = press(default_action_priority[slot]);
            match.step(inputs);
            for (int tick = 0; tick < move.startup; ++tick) {
                match.step({});
            }
            CHECK(match.state().fighters[1 - attacker].health ==
                demo.characters[1 - attacker].max_health - move.damage);
        }
    }
}

TEST_CASE("Rooftop Relay can finish a round by knockout before time expires") {
    const auto demo = load_project(path_from_utf8(FIRSTFRAME_DEMO_PROJECT));
    Match match({demo.characters.at(0), demo.characters.at(1)}, {}, 1, demo.stages.at(0));
    for (unsigned tick = 0; tick < 1400 && match.state().result == RoundResult::Fighting; ++tick) {
        const auto& actors = match.state().fighters;
        if (actors[1].x - actors[0].x > Fixed::pixels(60)) {
            match.step({press(Control::Right), {}});
        } else {
            match.step({tick % 2 == 0 ? press(Control::Heavy) : InputFrame{}, {}});
        }
    }
    CHECK(match.state().result == RoundResult::Player1);
    CHECK(match.state().fighters[1].health == 0);
    CHECK(match.state().fighters[0].health == demo.characters.at(0).max_health);
}
