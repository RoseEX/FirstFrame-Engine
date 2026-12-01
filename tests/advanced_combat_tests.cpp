#include "simulation/match.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <initializer_list>

using namespace firstframe;

namespace {
Stage arena(int distance = 24) {
    Stage stage;
    stage.spawn = {-distance, distance};
    return stage;
}

InputFrame held(std::initializer_list<Control> controls) {
    InputFrame frame{};
    for (auto control : controls) {
        frame.bits |= bit(control);
    }
    return frame;
}

std::array<Character, 2> fighters() {
    std::array<Character, 2> roster{};
    for (auto& character : roster) {
        character.movement.backward = {};
        for (auto& move : character.attacks) {
            move.enabled = true;
            move.startup = 0;
            move.active = 1;
            move.recovery = 0;
            move.damage = 40;
            move.hitstop = 0;
            move.knockback = 0;
        }
    }
    return roster;
}

const MatchEvent* find_event(const TickEvents& events, EventKind kind) {
    const auto entries = events.entries();
    const auto found = std::ranges::find(entries, kind, &MatchEvent::kind);
    return found == entries.end() ? nullptr : &*found;
}
}

TEST_CASE("Ground throws bypass guard and armor, beat direct strikes, and clash with other throws") {
    auto roster = fighters();
    roster[0].attacks[0].advanced.kind = AttackKind::Throw;
    const auto light = held({Control::Light});
    SECTION("block does not stop a throw") {
        Match match(roster, {}, 1, arena());
        const auto events = match.step({light, held({Control::Right})});
        REQUIRE(find_event(events, EventKind::Throw));
        CHECK(match.state().fighters[1].health == 960);
    }
    SECTION("a simultaneous direct strike loses even with armor") {
        roster[1].attacks[0].advanced.armor = {0, 3};
        roster[1].attacks[0].advanced.armor_hits = 2;
        Match match(roster, {}, 1, arena());
        const auto events = match.step({light, light});
        REQUIRE(find_event(events, EventKind::Throw));
        CHECK_FALSE(find_event(events, EventKind::Armored));
        CHECK_FALSE(find_event(events, EventKind::Hit));
        CHECK(match.state().fighters[0].health == 1000);
        CHECK(match.state().fighters[1].health == 960);
    }
    SECTION("simultaneous throws clash without damage") {
        roster[1].attacks[0].advanced.kind = AttackKind::Throw;
        Match match(roster, {}, 1, arena());
        const auto events = match.step({light, light});
        REQUIRE(find_event(events, EventKind::ThrowClash));
        CHECK(match.state().fighters[0].health == 1000);
        CHECK(match.state().fighters[1].health == 1000);
    }
    SECTION("an airborne opponent cannot be thrown") {
        Match match(roster, {}, 1, arena());
        const auto events = match.step({light, held({Control::Up})});
        CHECK_FALSE(find_event(events, EventKind::Throw));
        CHECK(match.state().fighters[1].y > Fixed{});
    }
}

TEST_CASE("High and low attacks require the corresponding guard posture") {
    auto roster = fighters();
    for (const auto level : {GuardLevel::High, GuardLevel::Low}) {
        roster[0].attacks[0].advanced.guard = level;
        for (const bool crouched : {false, true}) {
            Match match(roster, {}, 1, arena());
            const auto back = crouched ? held({Control::Right, Control::Down}) : held({Control::Right});
            const auto events = match.step({held({Control::Light}), back});
            const bool blocked = crouched == (level == GuardLevel::Low);
            CHECK((find_event(events, EventKind::Blocked) != nullptr) == blocked);
            CHECK(match.state().fighters[1].health == (blocked ? 1000 : 960));
        }
    }
}

TEST_CASE("A frame-authored throw uses its Throw box and ignores the strike box") {
    auto roster = fighters();
    auto& attack = roster[0].attacks[0];
    attack.advanced.kind = AttackKind::Throw;
    attack.frame_hitboxes = true;
    AnimationFrame frame;
    frame.boxes = {{"", BoxKind::Hit, {0, 0, 120, 55}}, {"", BoxKind::Throw, {12, 0, 10, 55}}};
    roster[0].animations[0].frames.push_back(frame);
    const auto light = held({Control::Light});
    Match whiff(roster, {}, 1, arena());
    CHECK_FALSE(find_event(whiff.step({light, {}}), EventKind::Throw));
    roster[0].animations[0].frames[0].boxes[1].rect.width = 64;
    Match hit(roster, {}, 1, arena());
    CHECK(find_event(hit.step({light, {}}), EventKind::Throw));
}

TEST_CASE("Invulnerability prevents contact and armor spends one charge before a counter hit interrupts") {
    auto roster = fighters();
    auto& defender = roster[1].attacks[0];
    defender.startup = 8;
    defender.advanced.invulnerable = {0, 1};
    defender.advanced.armor = {1, 4};
    defender.advanced.armor_hits = 1;
    roster[0].attacks[1].advanced.counter_damage = 25;
    roster[0].attacks[1].advanced.counter_stun = 3;

    Match match(roster, {}, 1, arena());
    const auto first = match.step({held({Control::Light}), held({Control::Light})});
    CHECK_FALSE(find_event(first, EventKind::Hit));
    CHECK(match.state().fighters[1].health == 1000);
    const auto armor = match.step({held({Control::Medium}), {}});
    REQUIRE(find_event(armor, EventKind::Armored));
    CHECK(match.state().fighters[1].health == 960);
    CHECK(match.state().fighters[1].attack_slot == 0);
    CHECK(match.state().fighters[1].armor == 0);

    match.step({});
    const auto counter = match.step({held({Control::Medium}), {}});
    REQUIRE(find_event(counter, EventKind::CounterHit));
    CHECK(match.state().fighters[1].health == 895);
    CHECK(match.state().fighters[1].stun == roster[0].attacks[1].hitstun + 3);
    CHECK(match.state().fighters[1].attack_slot == no_attack);
}

TEST_CASE("Launch, knockdown and invulnerable wake-up preserve movement timing") {
    auto roster = fighters();
    roster[0].attacks[0].advanced.launch = 3;
    roster[0].attacks[0].advanced.knockdown = 2;
    roster[1].wake_up = 2;
    roster[1].movement.gravity = Fixed::pixels(2);
    Match match(roster, {}, 1, arena());
    const auto events = match.step({held({Control::Light}), {}});
    REQUIRE(find_event(events, EventKind::Hit));
    REQUIRE(match.state().fighters[1].motion == Motion::Knockdown);

    Match copy(roster, {}, 1, arena());
    REQUIRE(copy.restore(match.snapshot()));
    bool airborne = false;
    int grounded_down = 0, wake = 0;
    for (unsigned i = 0; i < 10; ++i) {
        const PlayerInputs inputs{held({Control::Medium}), held({Control::Left})};
        const auto a = match.step(inputs);
        const auto b = copy.step(inputs);
        CHECK(std::ranges::equal(a.entries(), b.entries()));
        CHECK(match.checksum() == copy.checksum());
        const auto& actor = match.state().fighters[1];
        airborne = airborne || actor.y > Fixed{};
        if (actor.y == Fixed{} && actor.motion == Motion::Knockdown) {
            ++grounded_down;
        }
        if (actor.motion == Motion::WakeUp) {
            ++wake;
            CHECK(actor.health == 960);
        }
    }
    CHECK(airborne);
    CHECK(grounded_down == 3); // Landing tick and two grounded lockout ticks.
    CHECK(wake == 2);
    CHECK(match.state().fighters[1].motion == Motion::Forward);
}

TEST_CASE("Projectiles sweep, hit once, and survive restoring a live snapshot") {
    auto roster = fighters();
    auto& shot = roster[0].attacks[0];
    shot.advanced.kind = AttackKind::Projectile;
    shot.advanced.projectile_speed = 128;
    shot.advanced.projectile_lifetime = 5;
    shot.hitbox = {10, 30, 8, 8};
    Match match(roster, {}, 1, arena(85));
    const auto spawn = match.step({held({Control::Light}), {}});
    REQUIRE(find_event(spawn, EventKind::ProjectileSpawned));
    CHECK_FALSE(find_event(spawn, EventKind::Hit));
    REQUIRE(match.state().projectiles[0].id == 1);

    Match restored(roster, {}, 1, arena(85));
    REQUIRE(restored.restore(match.snapshot()));
    const auto a = match.step({});
    const auto b = restored.step({});
    REQUIRE(find_event(a, EventKind::Hit));
    CHECK(std::ranges::equal(a.entries(), b.entries()));
    CHECK(match.checksum() == restored.checksum());
    CHECK(match.state().fighters[1].health == 960);
    CHECK(match.state().projectiles[0].id == 0);
    const auto next = match.step({});
    CHECK_FALSE(find_event(next, EventKind::Hit));
}

TEST_CASE("Super freeze holds the gameplay clock and cinematic cues replay in stable queue order") {
    auto roster = fighters();
    for (auto& actor : roster) {
        actor.meter_max = 100;
        actor.meter_start = 75;
        auto& move = actor.attacks[0].advanced;
        move.meter_cost = 50;
        move.meter_gain = 5;
        move.super_freeze = 3;
        move.cue = {CueTrigger::Activation, 1, "Opening"};
    }
    Match match(roster, {}, 1, arena());
    const auto input = held({Control::Light});
    const auto activation = match.step({input, input});
    REQUIRE(find_event(activation, EventKind::SuperStarted));
    CHECK(match.state().super_freeze == 2);
    CHECK(match.state().round_ticks == 0);
    CHECK(match.state().fighters[0].meter == 25);
    CHECK(match.state().fighters[0].health == 1000);
    CHECK_FALSE(find_event(activation, EventKind::CinematicCue));

    Match restored(roster, {}, 1, arena());
    REQUIRE(restored.restore(match.snapshot()));
    for (int i = 0; i < 2; ++i) {
        CHECK(match.step({}).count == 0);
        CHECK(restored.step({}).count == 0);
        CHECK(match.state().round_ticks == 0);
    }
    const auto a = match.step({});
    const auto b = restored.step({});
    CHECK(std::ranges::equal(a.entries(), b.entries()));
    REQUIRE(find_event(a, EventKind::Hit)); // The zero-startup active frame survives the freeze.
    CHECK(match.state().fighters[0].meter == 30);
    CHECK(match.state().fighters[1].health == 960);
    const auto cue = match.step({input, {}});
    const auto again = restored.step({input, {}});
    CHECK(std::ranges::equal(cue.entries(), again.entries()));
    CHECK(match.checksum() == restored.checksum());
    REQUIRE(cue.count == 2);
    CHECK(cue.items[0].kind == EventKind::CinematicCue);
    CHECK(cue.items[0].target == 2);
    CHECK(cue.items[0].sequence == 1);
    CHECK(cue.items[1].kind == EventKind::CinematicCue);
    CHECK(cue.items[1].target == 1);
    CHECK(cue.items[1].sequence == 2);
    CHECK(match.state().fighters[0].attack_slot == no_attack);
    CHECK(match.state().fighters[0].meter == 30);
}

TEST_CASE("Unaffordable super inputs leave the meter and match clock intact") {
    auto roster = fighters();
    roster[0].meter_max = 100;
    roster[0].meter_start = 25;
    roster[0].attacks[0].advanced.meter_cost = 50;
    roster[0].attacks[0].advanced.super_freeze = 12;
    Match match(roster, {}, 1, arena());
    const auto events = match.step({held({Control::Light}), {}});
    CHECK_FALSE(find_event(events, EventKind::SuperStarted));
    CHECK(match.state().fighters[0].attack_slot == no_attack);
    CHECK(match.state().fighters[0].meter == 25);
    CHECK(match.state().round_ticks == 1);
}

TEST_CASE("On-hit cinematic cues exclude blocked contact and fire exactly once") {
    auto roster = fighters();
    roster[0].attacks[0].advanced.cue = {CueTrigger::Hit, 0, "Finisher"};
    Match match(roster, {}, 1, arena());
    const auto attack = held({Control::Light});
    const auto block = match.step({attack, held({Control::Right})});
    CHECK(find_event(block, EventKind::Blocked));
    CHECK_FALSE(find_event(block, EventKind::CinematicCue));
    match.step({});
    const auto landed = match.step({attack, {}});
    const auto* cue = find_event(landed, EventKind::CinematicCue);
    REQUIRE(cue);
    CHECK(cue->marker == "Finisher");
    CHECK(cue->actor == 1);
    CHECK(cue->target == 2);
    const auto next = match.step({});
    CHECK_FALSE(find_event(next, EventKind::CinematicCue));
}
