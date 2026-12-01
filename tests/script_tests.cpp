#include "simulation/match.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>

using namespace firstframe;

namespace {
bool has(const TickEvents& events, EventKind kind) {
    return std::ranges::any_of(events.entries(), [kind](const auto& event) { return event.kind == kind; });
}
}

#ifdef FIRSTFRAME_TEST_LUA
namespace {
std::string_view name(const ScriptState& state) { return script_name(state.state); }

int resource(const ScriptState& state, std::string_view name) {
    for (const auto& entry : state.resources) {
        if (script_name(entry.name) == name) {
            return entry.value;
        }
    }
    return 0;
}

std::array<Character, 2> fighters(std::string source, bool allow_attack = false, bool allow_cinematics = false) {
    std::array<Character, 2> characters{};
    characters[0].script = {true, allow_attack, allow_cinematics, std::move(source)};
    auto& attack = characters[0].attacks[0];
    attack = starter_attack(0);
    attack.startup = 0;
    attack.active = 1;
    attack.recovery = 5;
    attack.hitstop = 0;
    attack.hitbox = {0, 0, 64, 64};
    return characters;
}
}

TEST_CASE("Lua persists only canonical gameplay state and engine RNG across snapshot restore") {
    const auto characters = fighters(R"(
        local function trigger()
            return ff.pressed("S") and ff.direction == 6 and ff.version == 1
        end
        local count = ff.get("ticks")
        ff.set("ticks", count + 1)
        ff.set("random", ff.random(1000))
        if trigger() then
            ff.transition("focused")
            ff.set("signed", -782)
        end
        if ff.tick == 11 then
            ff.transition("temporary")
            ff.transition("focused")
        end
    )");
    Match match(characters, {}, 4);
    const InputFrame forward_special{static_cast<std::uint8_t>(bit(Control::Right) | bit(Control::Special))};
    match.step({forward_special, {}});
    REQUIRE(match.state().fighters[0].script.fault == ScriptFault::None);
    CHECK(name(match.state().fighters[0].script) == "focused");
    CHECK(resource(match.state().fighters[0].script, "signed") == -782);
    CHECK(resource(match.state().fighters[0].script, "ticks") == 1);
    CHECK(resource(match.state().fighters[0].script, "random") == 1 + advance_rng(4) % 1000);
    Match restored(characters, {}, 42);
    REQUIRE(restored.restore(match.snapshot()));
    CHECK(restored.state() == match.state());
    for (int tick = 0; tick < 10; ++tick) {
        const auto first = match.step({});
        const auto second = restored.step({});
        CHECK(std::ranges::equal(first.entries(), second.entries()));
        CHECK(match.snapshot() == restored.snapshot());
    }
    CHECK(match.state().fighters[0].script.age == 10);
    CHECK(resource(match.state().fighters[0].script, "ticks") == 11);
    match.step({});
    CHECK(name(match.state().fighters[0].script) == "focused");
    CHECK(match.state().fighters[0].script.age == 0);
}

TEST_CASE("Scripted attack variants retain their contact data across projectile travel and restore") {
    auto characters = fighters(R"(
        if ff.tick == 0 then ff.attack("L", 185, 13, 0) end
    )", true);
    auto& attack = characters[0].attacks[0];
    attack.advanced.kind = AttackKind::Projectile;
    attack.advanced.projectile_speed = 5;
    attack.recovery = 1;
    attack.hitbox.width = 12;
    Stage stage;
    stage.spawn = {-24, 24};
    Match match(characters, {}, 1, stage);
    const auto spawned = match.step({});
    REQUIRE(has(spawned, EventKind::ProjectileSpawned));
    REQUIRE(match.state().projectiles[0].scripted_attack == ScriptAttack{185, 13, 0});
    Match restored(characters, {}, 2, stage);
    REQUIRE(restored.restore(match.snapshot()));
    bool contact = false;
    for (int tick = 0; tick < 20 && !contact; ++tick) {
        const auto first = match.step({});
        const auto second = restored.step({});
        REQUIRE(std::ranges::equal(first.entries(), second.entries()));
        REQUIRE(restored.state() == match.state());
        contact = has(first, EventKind::Hit);
    }
    REQUIRE(contact);
    CHECK(match.state().fighters[0].attack_slot == no_attack);
    CHECK(match.state().fighters[1].health == 815);
    CHECK(match.state().fighters[1].stun == 13);
}

TEST_CASE("Lua cinematic conditions and callbacks share the delayed cue queue") {
    auto characters = fighters(R"(
        if ff.event == "tick" and ff.tick == 0 then
            ff.trigger("intro", 2)
        elseif ff.event == "cinematic_condition" then
            return ff.cue ~= "Skip"
        elseif ff.event == "cinematic" then
            ff.set("cues", ff.get("cues") + 1)
            if ff.cue == "intro" then ff.trigger("next", 1) end
        end
    )", false, true);
    characters[0].attacks[0].advanced.cue = {CueTrigger::Activation, 2, "Skip"};
    Match match(characters);
    match.step({InputFrame{bit(Control::Light)}, {}});
    Match restored(characters, {}, 25);
    REQUIRE(restored.restore(match.snapshot()));
    for (int tick = 1; tick <= 3; ++tick) {
        const auto events = match.step({});
        const auto again = restored.step({});
        CHECK(std::ranges::equal(events.entries(), again.entries()));
        CHECK(match.snapshot() == restored.snapshot());
        const auto cue = std::ranges::find(events.entries(), EventKind::CinematicCue, &MatchEvent::kind);
        if (tick >= 2) {
            REQUIRE(cue != events.entries().end());
            CHECK(cue->marker == (tick == 2 ? "intro" : "next"));
            CHECK(cue->sequence == (tick == 2 ? 1 : 3));
            CHECK(std::ranges::count(events.entries(), EventKind::CinematicCue, &MatchEvent::kind) == 1);
        } else {
            CHECK(cue == events.entries().end());
        }
    }
    CHECK(resource(match.state().fighters[0].script, "cues") == 2);
}

TEST_CASE("Lua callbacks can read a cinematic condition without mutating state") {
    auto characters = fighters(R"(
        if ff.event == "cinematic_condition" then ff.set("forbidden", 1) end
    )", false, true);
    characters[0].attacks[0].advanced.cue = {CueTrigger::Activation, 0, "Original"};
    Match match(characters);
    const auto events = match.step({InputFrame{bit(Control::Light)}, {}});
    CHECK(has(events, EventKind::ScriptFault));
    CHECK(has(events, EventKind::CinematicCue));
    CHECK(resource(match.state().fighters[0].script, "forbidden") == 0);
}

TEST_CASE("Lua quotas and capability faults discard partial effects and preserve ordinary controls") {
    const auto check = [](const char* command, ScriptFault expected) {
        const std::string start = "ff.set('discarded', 7)\nlocal rng = ff.random(100)\n";
        const auto characters = fighters(start + command);
        Match match(characters, {}, 21);
        const auto events = match.step({InputFrame{bit(Control::Light)}, {}});
        CHECK(has(events, EventKind::ScriptFault));
        CHECK(match.state().fighters[0].attack_slot == 0);
        CHECK(resource(match.state().fighters[0].script, "discarded") == 0);
        CHECK(match.state().fighters[0].script.fault == expected);
        CHECK(match.state().rng == 21);
        CHECK_FALSE(has(match.step({}), EventKind::ScriptFault));
    };
    check("while true do end", ScriptFault::Instructions);
    check("local data = 'a'\nfor i = 1, 25 do data = data .. data end", ScriptFault::Memory);
    check("ff.attack('L', 55, 10, 0)", ScriptFault::Runtime);
    check("ff.trigger('intro', 0)", ScriptFault::Runtime);
    check("external = 123", ScriptFault::Runtime);
    check("io.open('unused')", ScriptFault::Runtime);
}

TEST_CASE("Lua gameplay source accepts scalar integer code and rejects unsupported numeric operations") {
    CHECK(validate_script(R"(
        --[=[ metadata with {tables}, 1/2, and 2e5 ]=]
        local s = [==[message { .1 ^ / }]==]
        return (0XABCDE // 2) % 99 + 0xff
    )").empty());
    CHECK_FALSE(validate_script("return .5").empty());
    CHECK_FALSE(validate_script("return 0x1p0").empty());
    CHECK_FALSE(validate_script("return 9223372036854775808").empty());
    CHECK_FALSE(validate_script("return 4 / 2").empty());
    CHECK_FALSE(validate_script("return 3 ^ 2").empty());
    CHECK_FALSE(validate_script("return {1, 2}").empty());
    CHECK_FALSE(validate_script("return function(").empty());
    CHECK_FALSE(validate_script("\x1bLua").empty());
}

#else
TEST_CASE("A build without Lua preserves project scripts and disables them during play") {
    CHECK_FALSE(scripting_available());
    CHECK_FALSE(validate_script("return 1").empty());
    std::array<Character, 2> characters{};
    characters[0].script = {true, true, true, "return 1"};
    characters[0].attacks[0] = starter_attack(0);
    Match match(characters);
    CHECK(has(match.step({InputFrame{bit(Control::Light)}, {}}), EventKind::ScriptFault));
    CHECK(match.state().fighters[0].script.fault == ScriptFault::Unavailable);
    CHECK(match.state().fighters[0].attack_slot == 0);
    CHECK_FALSE(has(match.step({}), EventKind::ScriptFault));
}
#endif
