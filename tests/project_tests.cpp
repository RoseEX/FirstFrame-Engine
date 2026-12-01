#include "core/version.hpp"
#include "project/project.hpp"
#include "../studio/application/edit_history.hpp"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using namespace firstframe;

struct ProjectFixture {
    fs::path root = fs::temp_directory_path() /
        ("firstframe-test-" + std::to_string(std::random_device{}()));
    fs::path manifest = root / path_from_utf8("fight-\xc3\xa9.ffproject");

    ProjectFixture() {
        if (!fs::create_directory(root)) {
            throw std::runtime_error("Could not create fixture directory.");
        }
    }

    ~ProjectFixture() {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }

    std::string read() const {
        std::ifstream input(manifest, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    }
};
}

TEST_CASE_METHOD(ProjectFixture, "Create, save and reopen a project at a Unicode path") {
    auto project = create_project(manifest, "Training Room");
    REQUIRE(load_project(manifest).id == project.id);
    project.name = "Practice Stage";
    save_project(manifest, project);
    const auto reopened = load_project(manifest);
    CHECK(reopened.id == project.id);
    CHECK(reopened.name == "Practice Stage");
    CHECK(path_from_utf8(path_to_utf8(manifest)) == manifest);
}

TEST_CASE_METHOD(ProjectFixture, "Saving preserves unknown schema fields") {
    auto project = create_project(manifest, "Original");
    auto document = read();
    document.insert(document.find('{') + 1, R"("futureField":{"updated":true},)");
    std::ofstream(manifest) << document;
    project.name = "Updated";
    save_project(manifest, project);
    CHECK(read().find("futureField") != std::string::npos);
    CHECK(load_project(manifest).name == "Updated");
}

TEST_CASE_METHOD(ProjectFixture, "Asset folders persist nested membership through renames") {
    auto project = create_project(manifest, "Library");
    const auto root_folder = new_object_id();
    const auto child = new_object_id();
    project.asset_folders[root_folder] = {"Characters", {}};
    project.asset_folders[child] = {"Idle", root_folder};
    project.asset_locations["assets/idle.png"] = child;
    save_project(manifest, project);
    auto reopened = load_project(manifest);
    REQUIRE(reopened == project);
    reopened.asset_folders.at(root_folder).name = "Fighters";
    save_project(manifest, reopened);
    CHECK(load_project(manifest).asset_locations.at("assets/idle.png") == child);
    CHECK(load_project(manifest).asset_folders.at(child).parent == root_folder);
    const auto saved = read();
    reopened.asset_folders.at(root_folder).parent = child;
    CHECK_THROWS(save_project(manifest, reopened));
    CHECK(read() == saved);
}

TEST_CASE_METHOD(ProjectFixture, "Failed operations preserve the existing project") {
    auto project = create_project(manifest, "Original");
    const auto original = read();
    CHECK_THROWS(create_project(manifest, "Another"));
    project.name.clear();
    CHECK_THROWS(save_project(manifest, project));
    project.name = "Updated";
    project.id.assign(32, 'f');
    CHECK_THROWS(save_project(manifest, project));
    CHECK_THROWS(create_project(root / "absent" / "new.ffproject", "Another"));
    CHECK(read() == original);
    CHECK(std::distance(fs::directory_iterator(root), fs::directory_iterator()) == 1);
}

TEST_CASE_METHOD(ProjectFixture, "Malformed and unsupported files are protected") {
    auto project = create_project(manifest, "Original");
    for (const std::string_view invalid : {"{bad", R"({"schemaVersion":12})",
              R"({"schemaVersion":1.0})", R"({"schemaVersion":1,"id":5,"name":"Bad"})"}) {
        std::ofstream(manifest, std::ios::binary) << invalid;
        CHECK_THROWS(load_project(manifest));
        CHECK_THROWS(save_project(manifest, project));
        CHECK(read() == invalid);
    }
}

TEST_CASE("The build exposes its FirstFrame version") {
    CHECK(version() == std::string_view{FIRSTFRAME_EXPECTED_VERSION});
}

TEST_CASE_METHOD(ProjectFixture, "Game settings migrate, round-trip and protect unknown presentation fields") {
    auto project = create_project(manifest, "Game settings");
    auto document = read();
    const std::string version_field = "\"schemaVersion\": 11";
    REQUIRE(document.find(version_field) != document.npos);
    document.replace(document.find(version_field), version_field.size(), "\"schemaVersion\": 7");
    std::ofstream(manifest) << document;
    REQUIRE(load_project(manifest).game == GameSettings{});
    CHECK(project.game.display.logical_width() == 960);
    project.characters.emplace_back().id = new_object_id();
    auto& stage = project.stages.emplace_back();
    stage.id = new_object_id();
    stage.camera_zoom = 145;
    stage.parallax = 60;
    stage.foreground = "assets/foreground.png";
    stage.music = "assets/opening.wav";
    project.game.display = {640, 480, 960, 720, 4, 3, TextureFilter::Linear,
        TextureFilter::Nearest, DisplayScaling::Integer, true};
    project.game.tick_rate = 120;
    project.game.rounds_to_win = 2;
    project.game.show_menu = true;
    project.game.menu_accent = {140, 180, 90};
    project.game.roster = {project.characters[0].id};
    project.game.stages = {stage.id};
    project.game.hit_sound = "assets/hit.wav";
    project.game.tag.enabled = true;
    project.game.tag.size = 3;
    project.game.tag.cooldown = 90;
    save_project(manifest, project);
    CHECK(project.game.display.logical_width() == 720);
    CHECK(load_project(manifest) == project);
    CHECK(find_action(match_layout(project), built_in_tag_action).has_value());
    document = read();
    const auto display = document.find('{', document.find("\"display\""));
    REQUIRE(display != document.npos);
    document.insert(display + 1, R"("futureDisplayField":true,)");
    std::ofstream(manifest) << document;
    project.game.show_menu = false;
    save_project(manifest, project);
    CHECK(load_project(manifest) == project);
    const auto saved = read();
    CHECK(saved.find("futureDisplayField") != saved.npos);
    project.game.display.aspect_width = 64;
    CHECK_THROWS(save_project(manifest, project));
    project.game.display.aspect_width = 4;
    project.game.roster = {"missing"};
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == saved);
}

TEST_CASE_METHOD(ProjectFixture, "Playable export copies the saved game and referenced assets into a new folder") {
    auto project = create_project(manifest, "Export test");
    auto& character = project.characters.emplace_back();
    character.id = new_object_id();
    auto& animation = character.animations[0].frames.emplace_back();
    animation.id = new_object_id();
    animation.sprite = "assets/characters/idle.png";
    auto& stage = project.stages.emplace_back();
    stage.id = new_object_id();
    stage.music = "assets/stage.wav";
    const auto runtime = root / "FirstFrameRuntime.exe";
    std::ofstream(runtime) << "runtime binary";
    fs::create_directories(root / "assets" / "characters");
    std::ofstream(root / "assets/characters/idle.png") << "sprite bytes";
    std::ofstream(root / "assets/unreferenced.png") << "unreferenced data";
    save_project(manifest, project);
    const auto destination = root / "Playable";
    CHECK_THROWS(export_game(manifest, runtime, destination));
    CHECK_FALSE(fs::exists(destination));
    std::ofstream(root / "assets/stage.wav") << "music bytes";
    export_game(manifest, runtime, destination);
    CHECK(load_project(destination / "game.ffproject") == project);
    CHECK(fs::is_regular_file(destination / runtime.filename()));
    CHECK(fs::is_regular_file(destination / animation.sprite));
    CHECK(fs::is_regular_file(destination / stage.music));
    CHECK_FALSE(fs::exists(destination / "assets/unreferenced.png"));
    CHECK_THROWS(export_game(manifest, runtime, destination));
}

TEST_CASE_METHOD(ProjectFixture, "Project standards preserve overrides and supply the effective match definitions") {
    auto project = create_project(manifest, "Defaults");
    firstframe::Character lead, rival;
    lead.id = new_object_id();
    lead.max_health = 900;
    rival.id = new_object_id();
    rival.max_health = 750;
    project.characters = {lead, rival};
    Stage stage, other;
    stage.id = new_object_id();
    other.id = new_object_id();
    other.round_seconds = 42;
    project.stages = {stage, other};
    project.standards.character.health = 1400;
    project.standards.stage.round_seconds = 80;
    set_standard_links(project.standards.character_links, lead.id, standard_bit(CharacterStandard::Health));
    set_standard_links(project.standards.stage_links, stage.id, standard_bit(StageStandard::RoundTime));
    save_project(manifest, project);
    auto loaded = load_project(manifest);
    REQUIRE(loaded == project);
    TeamSelection roster{};
    roster[1][0] = 1;
    const auto match = project_match(loaded, roster, 0);
    CHECK(match.state().fighters[0].health == 1400);
    CHECK(match.state().fighters[1].health == 750);
    CHECK(match.stage().round_seconds == 80);
    CHECK(project_match(loaded, roster, 1).stage().round_seconds == 42);
    loaded.standards.character.health = 1200;
    CHECK(project_match(loaded, roster, 0).state().fighters[0].health == 1200);
    CHECK(loaded.characters[0].max_health == 900);
    CHECK(loaded.standards.resolve(other).round_seconds == 42);
}

TEST_CASE_METHOD(ProjectFixture, "Custom gameplay action, attack, movement and state references survive saving") {
    auto project = create_project(manifest, "Custom gameplay");
    const auto action = new_object_id();
    project.actions.push_back({action, "Kick", {"K", "Keypad 6"}, "rightshoulder"});
    auto& character = project.characters.emplace_back();
    character.id = new_object_id();
    auto& attack = character.attacks.emplace_back(starter_attack(0));
    attack.id = new_object_id();
    auto& resource = character.gameplay.resources.emplace_back();
    resource.id = new_object_id();
    attack.resource = {resource.id, 5};
    auto& ability = character.gameplay.abilities.emplace_back();
    ability.id = new_object_id();
    auto& route = attack.cancels.emplace_back();
    route.id = new_object_id();
    route.ability = ability.id;
    auto& state = character.gameplay.states.emplace_back();
    state.id = new_object_id();
    character.gameplay.initial_state = state.id;
    auto& command = character.commands.emplace_back();
    command.id = new_object_id();
    command.actions = {action};
    command.destination = attack.id;
    command.required_state = state.id;
    command.context = AttackContext::Airborne;
    save_project(manifest, project);
    REQUIRE(load_project(manifest) == project);
    const auto before = read();
    project.actions.clear();
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == before);
}

TEST_CASE("Studio edit history undoes compound edits and drops redo when a new edit is made") {
    Project project;
    project.name = "Saved";
    EditHistory history;
    history.reset(project);
    CHECK_FALSE(history.can_undo());
    project.name = "Changed";
    project.characters.emplace_back();
    history.record(project);
    history.record(project);
    REQUIRE(history.can_undo());
    history.undo(project);
    CHECK(project.name == "Saved");
    CHECK(project.characters.empty());
    CHECK_FALSE(history.can_undo());
    REQUIRE(history.can_redo());
    history.redo(project);
    CHECK(project.name == "Changed");
    CHECK(project.characters.size() == 1);
    history.undo(project);
    project.name = "New edit";
    history.record(project);
    CHECK_FALSE(history.can_redo());
}

TEST_CASE_METHOD(ProjectFixture, "Studio recovery preserves the manifest and detects a stale draft") {
    const auto saved = create_project(manifest, "Saved");
    const auto bytes = read();
    auto recovery_file = manifest;
    recovery_file += ".autosave";
    auto draft = saved;
    draft.name = "Unsaved changes";
    CHECK_FALSE(load_recovery(manifest).has_value());
    save_recovery(manifest, saved, draft);
    CHECK(read() == bytes);
    CHECK(load_recovery(manifest) == draft);

    auto changed = saved;
    changed.name = "Edited elsewhere";
    save_project(manifest, changed);
    CHECK_FALSE(load_recovery(manifest).has_value());
    CHECK_THROWS(save_recovery(manifest, saved, draft));
    clear_recovery(manifest);
    CHECK_FALSE(fs::exists(recovery_file));
    CHECK(load_project(manifest) == changed);

    const std::string unrelated = "Unrelated content";
    std::ofstream(recovery_file, std::ios::binary) << unrelated;
    CHECK_THROWS(save_recovery(manifest, changed, draft));
    CHECK_THROWS(clear_recovery(manifest));
    std::ifstream retained(recovery_file, std::ios::binary);
    const std::string contents{std::istreambuf_iterator<char>(retained), std::istreambuf_iterator<char>()};
    CHECK(contents == unrelated);
}

TEST_CASE_METHOD(ProjectFixture, "Duplicate JSON fields are rejected without rewriting the manifest") {
    auto project = create_project(manifest, "Stable");
    auto document = read();
    document.insert(document.find('{') + 1, R"("extension":{"repeat":1,"repeat":2},)");
    std::ofstream(manifest, std::ios::binary) << document;
    CHECK_THROWS(load_project(manifest));
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == document);
}

TEST_CASE_METHOD(ProjectFixture, "Schema 1 projects migrate on save with their identity and extensions") {
    const auto original = create_project(manifest, "Legacy");
    const auto legacy = std::string(R"({"schemaVersion":1,"id":")") + original.id +
        R"(","name":"Legacy","extension":{"tag":"kept"}})";
    std::ofstream(manifest) << legacy;
    auto project = load_project(manifest);
    CHECK(project == original);
    CHECK(read() == legacy);
    Character character;
    character.id = new_object_id();
    project.characters.push_back(character);
    save_project(manifest, project);
    CHECK(load_project(manifest) == project);
    CHECK(read().find("\"schemaVersion\": 11") != std::string::npos);
    CHECK(read().find("\"tag\": \"kept\"") != std::string::npos);
}

TEST_CASE_METHOD(ProjectFixture, "Schema 2 movement and extension data migrate with disabled combat slots") {
    const auto fresh = create_project(manifest, "Old Studio");
    const auto id = new_object_id();
    const auto legacy = std::string(R"({"schemaVersion":2,"id":")") + fresh.id +
        R"(","name":"Old Studio","characterDefinitions":[{"id":")" + id +
        R"(","name":"Legacy fighter","movement":{"forward":65536,"backward":65536,"jump":0,"gravity":32768},
          "animations":{"Idle":{"loop":true,"frames":[]}},"extension":{"old":7}}]})";
    std::ofstream(manifest) << legacy;
    auto project = load_project(manifest);
    REQUIRE(project.characters.size() == 1);
    CHECK(project.characters[0].id == id);
    CHECK(project.characters[0].movement.forward == Fixed::pixels(1));
    CHECK_FALSE(project.characters[0].attacks[0].enabled);

    Stage stage;
    stage.id = new_object_id();
    stage.name = "Migrated Stage";
    stage.spawn = {-60, 60};
    stage.ground = 2;
    stage.round_seconds = 0;
    project.stages.push_back(stage);
    project.characters[0].attacks[0] = starter_attack(0);
    project.characters[0].attacks[0].damage = 818;
    project.characters[0].attack_priority = {3, 0, 1, 2};
    save_project(manifest, project);
    CHECK(load_project(manifest) == project);
    CHECK(read().find("\"old\": 7") != std::string::npos);

    const auto valid = read();
    project.stages[0].spawn[0] = -5000;
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == valid);
}

TEST_CASE_METHOD(ProjectFixture, "Character animations and boxes round trip with their stable IDs") {
    auto project = create_project(manifest, "Studio");
    Character character;
    character.id = new_object_id();
    character.name = "Practice";
    character.movement.jump = Fixed::raw(780623);
    AnimationFrame first, second;
    first.id = new_object_id();
    first.sprite = "assets/first.png";
    first.source = {3, 5, 120, 80};
    first.origin_x = 50;
    first.origin_y = 80;
    first.marker = "Ready";
    first.boxes.push_back({new_object_id(), BoxKind::Push, {-10, 0, 20, 75}});
    second.id = new_object_id();
    second.ticks = 8;
    character.animations[0] = {false, {first, second}};
    project.characters.push_back(character);
    save_project(manifest, project);
    auto document = read();
    const auto box = document.find("\"kind\": \"Push\"");
    REQUIRE(box != std::string::npos);
    document.insert(box, "\"extension\": 7, ");
    std::ofstream(manifest) << document;
    std::swap(project.characters[0].animations[0].frames[0], project.characters[0].animations[0].frames[1]);
    save_project(manifest, project);
    CHECK(load_project(manifest) == project);
    CHECK(read().find("\"extension\": 7") != std::string::npos);

    const auto before = read();
    project.characters[0].animations[0].frames[1].ticks = 0;
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == before);
}

TEST_CASE_METHOD(ProjectFixture, "Sprite imports use portable unique paths under assets") {
    const auto source = root / "incoming.png";
    std::ofstream(source) << "fixture bytes";
    const auto first = import_sprite(manifest, source);
    const auto second = import_sprite(manifest, source);
    CHECK(first != second);
    CHECK(first.starts_with("assets/"));
    CHECK(fs::file_size(sprite_path(manifest, first)) == 13);
    CHECK_THROWS(sprite_path(manifest, "assets/../bad.png"));
    CHECK_THROWS(sprite_path(manifest, "assets/item:alternate.png"));
    CHECK_THROWS(sprite_path(manifest, "../bad.png"));
}

TEST_CASE_METHOD(ProjectFixture, "Sprite scale and default flip persist and reject invalid scales") {
    auto project = create_project(manifest, "Appearance");
    Character character;
    character.id = new_object_id();
    project.characters.push_back(character);
    save_project(manifest, project);
    CHECK(load_project(manifest).characters[0].sprite_appearance == SpriteAppearance{});

    project.characters[0].sprite_appearance = {12, true};
    save_project(manifest, project);
    CHECK(load_project(manifest) == project);

    const auto valid = read();
    project.characters[0].sprite_appearance.scale_percent = 0;
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == valid);
}

TEST_CASE_METHOD(ProjectFixture, "Schema 3 keeps original combat and upgrades expanded settings on save") {
    fs::copy_file(path_from_utf8(FIRSTFRAME_DEMO_PROJECT), manifest);
    const auto original = load_project(manifest);
    REQUIRE(original.characters.size() == 2);
    CHECK(original.characters[0].attacks[0].advanced == AdvancedAttack{});
    CHECK(original.characters[0].meter_max == 0);
    const auto legacy_bytes = read();
    CHECK(legacy_bytes.find("\"schemaVersion\": 3") != std::string::npos);

    auto modified = original;
    auto& character = modified.characters[0];
    character.meter_max = 100;
    character.meter_start = 50;
    character.wake_up = 4;
    AnimationFrame reaction;
    reaction.id = new_object_id();
    reaction.boxes.push_back({new_object_id(), BoxKind::Throw, {2, 0, 40, 20}});
    character.animations[static_cast<std::size_t>(Motion::WakeUp)].frames.push_back(reaction);
    auto& move = character.attacks[0].advanced;
    move.kind = AttackKind::Projectile;
    move.guard = GuardLevel::Low;
    move.launch = 10;
    move.knockdown = 3;
    move.counter_damage = 5;
    move.counter_stun = 7;
    move.armor = {1, 2};
    move.armor_hits = 2;
    move.invulnerable = {0, 1};
    move.projectile_speed = 16;
    move.projectile_lifetime = 25;
    move.meter_cost = 40;
    move.meter_gain = 6;
    move.super_freeze = 9;
    move.cue = {CueTrigger::Hit, 8, "Knockdown"};
    save_project(manifest, modified);
    CHECK(load_project(manifest) == modified);
    const auto valid = read();
    CHECK(valid.find("\"schemaVersion\": 11") != std::string::npos);
    move.projectile_speed = 0;
    CHECK_THROWS(save_project(manifest, modified));
    CHECK(read() == valid);
}

TEST_CASE_METHOD(ProjectFixture, "Schema 4 preserves expanded combat and migrates commands and cancel routes") {
    auto project = create_project(manifest, "Training");
    Character character;
    character.id = new_object_id();
    character.attacks[0] = starter_attack(0);
    character.attacks[0].advanced.launch = 11;
    project.characters.push_back(character);
    save_project(manifest, project);
    auto legacy = read();
    constexpr std::string_view current = "\"schemaVersion\": 11";
    const auto version_position = legacy.find(current);
    REQUIRE(version_position != std::string::npos);
    legacy.replace(version_position, current.size(), "\"schemaVersion\": 4");
    std::ofstream(manifest, std::ios::binary) << legacy;
    REQUIRE(load_project(manifest) == project);

    auto& fighter = project.characters[0];
    fighter.button_fallback = false;
    fighter.combo_decay = 25;
    fighter.combo_minimum = 40;
    fighter.attacks[0].cancels = {{new_object_id(), 3, 5, 4, CancelCondition::HitOrBlock}};
    Command command;
    command.id = new_object_id();
    command.name = "Charged forward";
    command.motion = {6};
    command.charge_direction = 4;
    command.button = 1;
    command.target = 3;
    command.priority = -25;
    fighter.commands.push_back(command);
    save_project(manifest, project);
    REQUIRE(load_project(manifest) == project);
    auto document = read();
    const auto position = document.find("\"chargeDirection\"");
    REQUIRE(position != std::string::npos);
    document.insert(position, "\"commandExtension\": true, ");
    const auto route = document.find("\"condition\": \"Hit or Block\"");
    REQUIRE(route != std::string::npos);
    document.insert(route, "\"routeExtension\": true, ");
    std::ofstream(manifest) << document;
    fighter.commands[0].name = "Updated charge";
    save_project(manifest, project);
    CHECK(load_project(manifest) == project);
    const auto valid = read();
    CHECK(valid.find("commandExtension") != std::string::npos);
    CHECK(valid.find("routeExtension") != std::string::npos);
    fighter.commands[0].charge_direction = 5;
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == valid);

    const auto collision = legacy.find("\"maxHealth\"");
    REQUIRE(collision != std::string::npos);
    legacy.insert(collision, "\"commands\": \"legacy extension\", ");
    std::ofstream(manifest, std::ios::binary) << legacy;
    CHECK(load_project(manifest).characters[0].commands.empty());
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == legacy);
}

TEST_CASE_METHOD(ProjectFixture, "Schema 5 migrates to optional Lua scripts while preserving extensions") {
    auto project = create_project(manifest, "Script fixture");
    Character character;
    character.id = new_object_id();
    project.characters.push_back(character);
    save_project(manifest, project);
    constexpr std::string_view current = "\"schemaVersion\": 11";
    auto legacy = read();
    const auto position = legacy.find(current);
    REQUIRE(position != std::string::npos);
    legacy.replace(position, current.size(), "\"schemaVersion\": 5");
    std::ofstream(manifest, std::ios::binary) << legacy;
    REQUIRE(load_project(manifest) == project);

    auto& script = project.characters[0].script;
    script = {true, false, true, "if ff.event == \"tick\" then\n    ff.set(\"test\", 1)\nend\n"};
    save_project(manifest, project);
    REQUIRE(load_project(manifest) == project);
    auto document = read();
    const auto field = document.find("\"apiVersion\": 1");
    REQUIRE(field != std::string::npos);
    document.insert(field, "\"scriptExtension\": true, ");
    std::ofstream(manifest, std::ios::binary) << document;
    script.attacks = true;
    save_project(manifest, project);
    REQUIRE(load_project(manifest) == project);
    const auto valid = read();
    CHECK(valid.find("scriptExtension") != std::string::npos);
    script.source.assign(max_script_source + 1, ' ');
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == valid);

    const auto version = valid.find("\"apiVersion\": 1");
    REQUIRE(version != std::string::npos);
    auto unsupported = valid;
    unsupported[version + std::string_view("\"apiVersion\": ").size()] = '2';
    std::ofstream(manifest, std::ios::binary) << unsupported;
    CHECK_THROWS(load_project(manifest));
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == unsupported);

    const auto character_field = legacy.find("\"animations\"");
    REQUIRE(character_field != std::string::npos);
    legacy.insert(character_field, "\"script\": \"legacy extension\", ");
    std::ofstream(manifest, std::ios::binary) << legacy;
    CHECK(load_project(manifest).characters[0].script == ScriptDefinition{});
    CHECK_THROWS(save_project(manifest, project));
    CHECK(read() == legacy);
}
