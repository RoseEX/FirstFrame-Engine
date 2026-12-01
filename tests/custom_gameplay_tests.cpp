#include "simulation/match.hpp"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>

using namespace firstframe;

namespace {
Command binding(std::string action, std::string destination, int direction, AttackContext context) {
    Command cmd;
    cmd.actions = {std::move(action)};
    cmd.destination = std::move(destination);
    if (direction) cmd.motion = {static_cast<std::uint8_t>(direction)};
    cmd.context = context;
    cmd.end_grace = 0;
    return cmd;
}

Attack move(std::string id, int damage) {
    auto attack = starter_attack(0);
    attack.id = std::move(id);
    attack.name = attack.id;
    attack.damage = damage;
    attack.startup = 0;
    attack.active = 1;
    attack.recovery = 5;
    attack.hitstop = 0;
    attack.hitbox = {0, 0, 64, 48};
    return attack;
}

InputBits action(const InputLayout& layout, std::string_view id) {
    return bit(find_action(layout, id).value());
}

Stage arena() {
    Stage stage;
    stage.spawn = {-24, 24};
    return stage;
}
}

TEST_CASE("A legacy LMHS trace matches the Phase 06 snapshot checksums") {
    std::array<Character, 2> characters{};
    for (auto& character : characters) {
        for (std::size_t move = 0; move < character.attacks.size(); ++move)
            character.attacks[move] = starter_attack(move);
        auto& projectile = character.attacks[3];
        projectile.advanced.kind = AttackKind::Projectile;
        projectile.advanced.projectile_speed = 7;
        projectile.advanced.projectile_lifetime = 31;
        character.movement.forward = {};
        character.movement.backward = {};
    }
    Match match(characters, {}, 0x1234, arena());
    for (unsigned tick = 0; tick < 200; ++tick) {
        const auto first = (tick % 17 == 0 ? bit(Control::Light) : 0) |
            (tick % 41 == 5 ? bit(Control::Special) : 0);
        const auto second = (tick % 13 == 3 ? bit(Control::Medium) : 0) |
            (tick % 19 < 5 ? bit(Control::Right) : 0);
        match.step({InputFrame{first}, InputFrame{second}});
        if (tick == 39) CHECK(match.checksum() == 0xf1e2d5165593c84eull);
        if (tick == 99) CHECK(match.checksum() == 0x49b5ce2e5f26717bull);
        if (tick == 199) CHECK(match.checksum() == 0x56dfc8cc59bc0091ull);
    }
    CHECK(match.snapshot().front() == 5);
}

TEST_CASE("Custom directional normals select stable attacks in standing, crouching and air contexts") {
    InputLayout layout{{"z", "Sixth"}, {"b", "Second"}, {"a", "First"}, {"c", "Third"},
        {"d", "Fourth"}, {"e", "Fifth"}};
    std::array<Character, 2> characters{};
    auto& fighter = characters[0];
    fighter.button_fallback = false;
    for (const auto& id : {"neutral", "forward", "back", "crouch", "air"}) fighter.attacks.push_back(move(id, 100));
    fighter.commands = {binding("z", "neutral", 5, AttackContext::Standing),
        binding("z", "forward", 6, AttackContext::Standing), binding("z", "back", 4, AttackContext::Standing),
        binding("z", "crouch", 2, AttackContext::Crouching), binding("z", "air", 5, AttackContext::Airborne)};
    const auto button = action(layout, "z");
    REQUIRE(button > 255);
    const std::array samples{InputBits{0}, bit(Control::Right), bit(Control::Left), bit(Control::Down)};
    const std::array<const char*, 4> moves{"neutral", "forward", "back", "crouch"};
    for (std::size_t index = 0; index < samples.size(); ++index) {
        Match match(characters, {}, 1, arena(), layout);
        match.step({InputFrame{button | samples[index]}, {}});
        CHECK(attack_id(match.character(0), match.state().fighters[0].attack_slot) == moves[index]);
    }
    Match airborne(characters, {}, 1, arena(), layout);
    airborne.step({InputFrame{bit(Control::Up)}, {}});
    airborne.step({InputFrame{button}, {}});
    CHECK(attack_id(airborne.character(0), airborne.state().fighters[0].attack_slot) == "air");
    std::ranges::reverse(layout);
    std::ranges::reverse(std::span(fighter.attacks).subspan(action_names.size()));
    Match restored(characters, {}, 3, arena(), layout);
    REQUIRE(restored.restore(airborne.snapshot()));
    REQUIRE(restored.state() == airborne.state());
    CHECK(restored.snapshot() == airborne.snapshot());
    layout.front().id = "elsewhere";
    Match wrong_layout(characters, {}, 3, arena(), layout);
    CHECK_FALSE(wrong_layout.restore(airborne.snapshot()));
}

TEST_CASE("A custom chord tolerates staggered input only within its window") {
    const InputLayout layout{{"alpha", "Alpha"}, {"omega", "Omega"}};
    std::array<Character, 2> characters{};
    characters[0].attacks.push_back(move("chord", 65));
    auto cmd = binding("alpha", "chord", 5, AttackContext::Grounded);
    cmd.actions.push_back("omega");
    cmd.chord_ticks = 2;
    characters[0].commands = {cmd};
    const auto alpha = action(layout, "alpha"), omega = action(layout, "omega");
    Match match(characters, {}, 1, arena(), layout);
    match.step({InputFrame{alpha}, {}});
    CHECK(match.state().fighters[0].attack_slot == no_attack);
    Match restored(characters, {}, 24, arena(), layout);
    REQUIRE(restored.restore(match.snapshot()));
    const PlayerInputs chord{InputFrame{alpha | omega}, {}};
    match.step(chord);
    restored.step(chord);
    CHECK(attack_id(match.character(0), match.state().fighters[0].attack_slot) == "chord");
    CHECK(match.snapshot() == restored.snapshot());
    Match outside(characters, {}, 1, arena(), layout);
    for (int tick = 0; tick < 4; ++tick) outside.step({InputFrame{alpha}, {}});
    outside.step(chord);
    CHECK(outside.state().fighters[0].attack_slot == no_attack);
}

TEST_CASE("Attack cancels activate movement and movement can lead into a transformed moveset") {
    const InputLayout layout{{"L", "Light"}, {"dash", "Dash"}, {"form", "Form"}, {"finish", "Finish"}};
    std::array<Character, 2> characters{};
    auto& fighter = characters[0];
    fighter.attacks[0] = move("", 30);
    fighter.attacks.push_back(move("finish", 60));
    fighter.attacks.back().moveset = "alternate";
    fighter.attacks.back().resource = {"energy", 3};
    auto& game = fighter.gameplay;
    game.resources.push_back({"energy", "Energy", 20, 10, 0});
    game.movesets.push_back({"alternate", "Alternate"});
    game.states.push_back({"changed", "Changed", "alternate"});
    StateTransition rule;
    rule.to = "changed";
    rule.action = "form";
    game.transitions.push_back(rule);
    auto& dash = game.abilities.emplace_back();
    dash.id = "dash";
    dash.speed = 3;
    dash.duration = 4;
    dash.allow_attacks = true;
    dash.resource = {"energy", 2};
    auto& route = fighter.attacks[0].cancels.emplace_back();
    route.ability = "dash";
    route.condition = CancelCondition::Any;
    auto dash_command = binding("dash", "", 0, AttackContext::Grounded);
    dash_command.ability = "dash";
    fighter.commands = {dash_command, binding("finish", "finish", 0, AttackContext::Dash)};

    Match match(characters, {}, 1, arena(), layout);
    match.step({InputFrame{action(layout, "L")}, {}});
    match.step({InputFrame{action(layout, "dash")}, {}});
    REQUIRE(match.state().fighters[0].gameplay.ability != no_attack);
    CHECK(match.state().fighters[0].gameplay.resources[0] == 8);
    Match replay(characters, {}, 2, arena(), layout);
    REQUIRE(replay.restore(match.snapshot()));
    const PlayerInputs finish{InputFrame{action(layout, "form") | action(layout, "finish")}, {}};
    const auto events = match.step(finish);
    const auto repeated = replay.step(finish);
    CHECK(std::ranges::equal(events.entries(), repeated.entries()));
    CHECK(match.state().fighters[0].gameplay.state != no_attack);
    CHECK(match.state().fighters[0].gameplay.ability == no_attack);
    CHECK(attack_id(match.character(0), match.state().fighters[0].attack_slot) == "finish");
    CHECK(match.state().fighters[0].gameplay.resources[0] == 5);
    CHECK(match.snapshot() == replay.snapshot());
}

TEST_CASE("Extra jumps respect airborne uses and enabled movement can be changed per character") {
    const InputLayout layout{{"jump", "Extra Jump"}, {"dash", "Air Dash"}};
    std::array<Character, 2> characters{};
    auto& fighter = characters[0];
    auto& jump = fighter.gameplay.abilities.emplace_back();
    jump.id = "jump";
    jump.kind = AbilityKind::Jump;
    jump.speed = 0;
    jump.vertical = 15;
    jump.duration = 1;
    jump.uses = 1;
    jump.context = AttackContext::Airborne;
    auto& dash = fighter.gameplay.abilities.emplace_back();
    dash.id = "dash";
    dash.kind = AbilityKind::AirBackdash;
    dash.context = AttackContext::Airborne;
    dash.duration = 3;
    dash.gravity = 0;
    dash.speed = 6;
    dash.enabled = false;
    auto jump_command = binding("jump", "", 0, AttackContext::Airborne);
    jump_command.ability = "jump";
    auto dash_command = binding("dash", "", 0, AttackContext::Airborne);
    dash_command.ability = "dash";
    fighter.commands = {jump_command, dash_command};

    Stage stage = arena();
    stage.spawn = {-100, 100};
    Match match(characters, {}, 1, stage, layout);
    match.step({InputFrame{action(layout, "jump")}, {}});
    CHECK(match.state().fighters[0].y == Fixed{});
    match.step({InputFrame{bit(Control::Up)}, {}});
    match.step({InputFrame{action(layout, "jump")}, {}});
    REQUIRE(match.state().fighters[0].gameplay.usage[1].spent == 1);
    const auto jumping_speed = match.state().fighters[0].vertical_speed;
    match.step({});
    match.step({InputFrame{action(layout, "jump")}, {}});
    CHECK(match.state().fighters[0].vertical_speed < jumping_speed);
    const auto x = match.state().fighters[0].x;
    match.step({InputFrame{action(layout, "dash")}, {}});
    CHECK(match.state().fighters[0].x == x);
    fighter.gameplay.abilities.back().enabled = true;
    Match enabled(characters, {}, 1, stage, layout);
    enabled.step({InputFrame{bit(Control::Up)}, {}});
    enabled.step({InputFrame{action(layout, "dash")}, {}});
    CHECK(enabled.state().fighters[0].x < Fixed::pixels(stage.spawn[0]));
    CHECK(enabled.state().fighters[0].gameplay.ability != no_attack);
}

TEST_CASE("Directional sequences, ordered actions and charge work on a custom action layout") {
    const InputLayout layout{{"prepare", "Prepare"}, {"commit", "Commit"}};
    std::array<Character, 2> characters{};
    auto& fighter = characters[0];
    fighter.gameplay.walk = false;
    fighter.attacks.push_back(move("charged", 50));
    auto cmd = binding("commit", "charged", 0, AttackContext::Grounded);
    cmd.motion = {6, 6};
    cmd.sequence = {"prepare"};
    cmd.sequence_ticks = 4;
    fighter.commands = {cmd};
    Match match(characters, {}, 1, arena(), layout);
    match.step({InputFrame{bit(Control::Right) | action(layout, "prepare")}, {}});
    match.step({});
    match.step({InputFrame{bit(Control::Right) | action(layout, "commit")}, {}});
    CHECK(attack_id(match.character(0), match.state().fighters[0].attack_slot) == "charged");
    fighter.commands[0].motion = {6};
    fighter.commands[0].charge_direction = 4;
    fighter.commands[0].charge_ticks = 3;
    fighter.commands[0].sequence.clear();
    Match charge(characters, {}, 1, arena(), layout);
    for (int tick = 0; tick < 3; ++tick) charge.step({InputFrame{bit(Control::Left) | bit(Control::Down)}, {}});
    charge.step({InputFrame{bit(Control::Right) | action(layout, "commit")}, {}});
    CHECK(attack_id(charge.character(0), charge.state().fighters[0].attack_slot) == "charged");
}

#ifdef FIRSTFRAME_TEST_LUA
TEST_CASE("Lua named conditions select custom attacks by project ID without changing condition state") {
    InputLayout layout{{"select", "Select"}};
    std::array<Character, 2> characters{};
    auto& character = characters[0];
    character.attacks.push_back(move("selected", 90));
    character.commands = {binding("select", "selected", 5, AttackContext::Standing)};
    character.commands[0].lua_condition = "ready";
    character.gameplay.resources.push_back({"energy", "Energy", 100, 8});
    character.script = {true, false, false,
        "if ff.event == 'condition' then return ff.condition == 'ready' and ff.resource('energy') >= 8 end", true};
    Match allowed(characters, {}, 1, arena(), layout);
    allowed.step({InputFrame{action(layout, "select")}, {}});
    CHECK(attack_id(allowed.character(0), allowed.state().fighters[0].attack_slot) == "selected");
    character.script.source = "if ff.event == 'condition' then ff.set_resource('energy', 9) end";
    Match rejected(characters, {}, 1, arena(), layout);
    rejected.step({InputFrame{action(layout, "select")}, {}});
    CHECK(rejected.state().fighters[0].attack_slot == no_attack);
    CHECK(rejected.state().fighters[0].script.fault == ScriptFault::Runtime);
    CHECK(rejected.state().fighters[0].gameplay.resources[0] == 8);
}
#endif
