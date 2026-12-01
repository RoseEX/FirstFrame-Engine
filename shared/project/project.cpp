#include "project/project.hpp"
#include "project/characters_json.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <random>
#include <set>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace firstframe {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;

std::string random_id() {
    std::random_device random;
    std::uniform_int_distribution<int> digit(0, 15);
    std::string id(32, '0');
    for (char& character : id) {
        character = "0123456789abcdef"[digit(random)];
    }
    return id;
}

void validate_path(const fs::path& path) {
    if (path.extension() != ".ffproject") {
        throw std::runtime_error("Choose a filename ending in .ffproject.");
    }
}

void validate(const Project& project) {
    if (!valid_object_id(project.id)) {
        throw std::runtime_error("Invalid project ID.");
    }
    if (project.name.size() > 200 ||
        project.name.find_first_not_of(" \t\r\n") == std::string::npos) {
        throw std::runtime_error("Enter a project name between 1 and 200 UTF-8 bytes.");
    }
    if (project.name.find_first_of("\r\n\t") != std::string::npos ||
        project.name.find('\0') != std::string::npos) {
        throw std::runtime_error("Enter a project name on a single line.");
    }
}

struct StagingDirectory {
    const fs::path path;

    explicit StagingDirectory(const fs::path& parent)
        : path(parent / (".firstframe-save-" + random_id())) {
        if (!fs::create_directory(path)) {
            throw std::runtime_error("Could not reserve a temporary save directory.");
        }
    }

    ~StagingDirectory() {
        std::error_code ignored;
        fs::remove(path / "manifest", ignored);
        fs::remove(path, ignored);
    }
};

struct ExportDirectory {
    const fs::path path;
    explicit ExportDirectory(const fs::path& parent) : path(parent / (".firstframe-export-" + random_id())) {
        if (!fs::create_directory(path)) throw std::runtime_error("Could not reserve a temporary export folder.");
    }
    ~ExportDirectory() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

Json read_document(const fs::path& path) {
    if (!fs::is_regular_file(path)) {
        throw std::runtime_error("Choose an existing project file.");
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Could not open the project file.");
    }
    // The normal JSON parser keeps only the last occurrence. Reject ambiguity
    // before editing so duplicate keys cannot silently lose project data.
    std::vector<std::set<std::string>> object_keys;
    return Json::parse(input, [&](int, Json::parse_event_t event, Json& value) {
        if (event == Json::parse_event_t::object_start) {
            object_keys.emplace_back();
        } else if (event == Json::parse_event_t::key && !object_keys.back().insert(value.get<std::string>()).second) {
            throw std::runtime_error("Duplicate project field: " + value.get<std::string>());
        } else if (event == Json::parse_event_t::object_end) {
            object_keys.pop_back();
        }
        return true;
    });
}

InputLayout read_layout(const Json& rows) {
    if (!rows.is_array() || rows.size() > action_capacity)
        throw std::runtime_error("A project supports up to 60 gameplay actions.");
    InputLayout layout;
    std::set<std::string> ids;
    for (const auto& row : rows) {
        InputAction action{row.at("id").get<std::string>(), row.at("name").get<std::string>(),
            row.value("keys", std::array<std::string, 2>{}), row.value("button", std::string{})};
        const auto text = [](const std::string& value) {
            return value.size() <= 100 && value.find_first_of("\r\n\t") == value.npos &&
                value.find('\0') == value.npos;
        };
        if ((!valid_object_id(action.id) && std::ranges::find(legacy_action_ids, action.id) == legacy_action_ids.end()) ||
            !ids.insert(action.id).second || action.name.find_first_not_of(' ') == action.name.npos ||
            !text(action.name) || !text(action.button) || !std::ranges::all_of(action.keys, text))
            throw std::runtime_error("Invalid action ID, name, or default binding.");
        layout.push_back(std::move(action));
    }
    return layout;
}

void write_layout(Json& document, const InputLayout& layout) {
    if (layout.empty() && !document.contains("inputActions")) return;
    const auto previous = document.value("inputActions", Json::array());
    auto rows = Json::array();
    for (const auto& action : layout) {
        const auto found = std::ranges::find_if(previous, [&](const Json& row) { return row.at("id") == action.id; });
        auto row = found == previous.end() ? Json::object() : *found;
        row.update(Json{{"id", action.id}, {"name", action.name}, {"keys", action.keys}, {"button", action.button}});
        rows.push_back(std::move(row));
    }
    document["inputActions"] = std::move(rows);
}

template<class Value, std::size_t N>
Value game_choice(const Json& data, const char* field, const std::array<std::string_view, N>& names, Value fallback) {
    const auto value = data.value(field, std::string(names.at(static_cast<std::size_t>(fallback))));
    const auto found = std::ranges::find(names, value);
    if (found == names.end()) throw std::runtime_error(std::string("Invalid game option: ") + field);
    return static_cast<Value>(found - names.begin());
}

int game_integer(const Json& data, const char* field, int fallback, int low, int high) {
    const auto value = data.value(field, Json(fallback));
    if (!value.is_number_integer() || (value.is_number_unsigned() && value.get<std::uint64_t>() > static_cast<unsigned>(high)))
        throw std::runtime_error(std::string("Invalid integer game option: ") + field);
    const auto number = value.get<std::int64_t>();
    if (number < low || number > high) throw std::runtime_error(std::string("Game option is out of range: ") + field);
    return static_cast<int>(number);
}

GameSettings read_game(const Json& data, const Project& project) {
    GameSettings game;
    const auto display = data.value("display", Json::object());
    auto& d = game.display;
    d.render_width = game_integer(display, "renderWidth", 1920, 160, 4096);
    d.render_height = game_integer(display, "renderHeight", 1080, 90, 4096);
    d.window_width = game_integer(display, "windowWidth", 1280, 160, 4096);
    d.window_height = game_integer(display, "windowHeight", 720, 90, 4096);
    d.aspect_width = game_integer(display, "aspectWidth", 16, 1, 64);
    d.aspect_height = game_integer(display, "aspectHeight", 9, 1, 64);
    if (d.logical_width() < 540 || d.logical_width() > 1620)
        throw std::runtime_error("Choose a display aspect ratio from 1:1 through 3:1.");
    d.scaling = game_choice(display, "scaling", scaling_names, d.scaling);
    d.pixel_filter = game_choice(display, "pixelFilter", filter_names, d.pixel_filter);
    d.art_filter = game_choice(display, "artFilter", filter_names, d.art_filter);
    d.fullscreen = display.value("fullscreen", false);
    game.tick_rate = game_integer(data, "tickRate", simulation_hz, min_tick_rate, max_tick_rate);
    game.round_seconds = game_integer(data, "roundSeconds", -1, -1, 999);
    game.rounds_to_win = game_integer(data, "roundsToWin", 1, 1, 9);
    const auto ui = data.value("ui", Json::object());
    game.show_menu = ui.value("menu", false);
    game.show_hud = ui.value("hud", true);
    game.show_stage = ui.value("stageName", true);
    game.show_hints = ui.value("hints", true);
    game.hit_effects = ui.value("hitEffects", false);
    game.title = ui.value("title", std::string{});
    game.start_label = ui.value("startLabel", game.start_label);
    game.quit_label = ui.value("quitLabel", game.quit_label);
    const auto color = [&](const char* key, std::array<std::uint8_t, 3> fallback) {
        if (!ui.contains(key)) return fallback;
        const auto& value = ui.at(key);
        if (!value.is_array() || value.size() != 3) throw std::runtime_error("Expected three RGB channels.");
        const auto channel = [&](std::size_t index) {
            return static_cast<std::uint8_t>(game_integer(Json{{"channel", value[index]}}, "channel", 0, 0, 255));
        };
        return std::array{channel(0), channel(1), channel(2)};
    };
    game.menu_background = color("menuBackground", game.menu_background);
    game.menu_accent = color("menuAccent", game.menu_accent);
    for (const auto& text : {game.title, game.start_label, game.quit_label})
        if (text.size() > 80 || text.find_first_of("\r\n\t") != text.npos || text.find('\0') != text.npos)
            throw std::runtime_error("Game UI labels must fit on one line.");
    const auto select = [](const Json& values, const auto& definitions) {
        const auto ids = values.get<std::vector<std::string>>();
        std::set<std::string> seen;
        for (const auto& id : ids) {
            if (!seen.insert(id).second || std::ranges::none_of(definitions, [&](const auto& item) { return item.id == id; }))
                throw std::runtime_error("A selection list contains a duplicate or missing character or stage.");
        }
        return ids;
    };
    game.roster = select(data.value("roster", Json::array()), project.characters);
    game.stages = select(data.value("stages", Json::array()), project.stages);
    const auto audio = data.value("audio", Json::object());
    game.music_volume = game_integer(audio, "musicVolume", 70, 0, 100);
    game.effects_volume = game_integer(audio, "effectsVolume", 85, 0, 100);
    game.hit_sound = audio.value("hitSound", std::string{});
    game.block_sound = audio.value("blockSound", std::string{});
    return game;
}

void write_game(Json& document, const GameSettings& game) {
    if (game == GameSettings{} && !document.contains("game")) return;
    auto data = document.value("game", Json::object());
    const auto& d = game.display;
    auto display = data.value("display", Json::object());
    display.update(Json{{"renderWidth", d.render_width}, {"renderHeight", d.render_height},
        {"windowWidth", d.window_width}, {"windowHeight", d.window_height}, {"aspectWidth", d.aspect_width},
        {"aspectHeight", d.aspect_height}, {"scaling", scaling_names.at(static_cast<std::size_t>(d.scaling))},
        {"pixelFilter", filter_names.at(static_cast<std::size_t>(d.pixel_filter))},
        {"artFilter", filter_names.at(static_cast<std::size_t>(d.art_filter))}, {"fullscreen", d.fullscreen}});
    auto ui = data.value("ui", Json::object());
    ui.update(Json{{"menu", game.show_menu}, {"hud", game.show_hud}, {"stageName", game.show_stage},
        {"hints", game.show_hints}, {"hitEffects", game.hit_effects}, {"title", game.title},
        {"startLabel", game.start_label}, {"quitLabel", game.quit_label}, {"menuBackground", game.menu_background},
        {"menuAccent", game.menu_accent}});
    auto audio = data.value("audio", Json::object());
    audio.update(Json{{"musicVolume", game.music_volume}, {"effectsVolume", game.effects_volume},
        {"hitSound", game.hit_sound}, {"blockSound", game.block_sound}});
    data.update(Json{{"display", display}, {"ui", ui}, {"audio", audio}, {"tickRate", game.tick_rate},
        {"roundSeconds", game.round_seconds}, {"roundsToWin", game.rounds_to_win},
        {"roster", game.roster}, {"stages", game.stages}});
    document["game"] = std::move(data);
}

Project decode(const Json& document) {
    const auto& schema = document.at("schemaVersion");
    if (!schema.is_number_integer() ||
        (schema != 1 && schema != 2 && schema != 3 && schema != 4 && schema != 5 && schema != 6 &&
            schema != 7 && schema != project_schema_version)) {
        throw std::runtime_error("This project schema version is unsupported.");
    }
    Project project{document.at("id").get<std::string>(), document.at("name").get<std::string>(), {}, {}};
    if (schema != 1) {
        project.characters = read_characters(document.at("characterDefinitions"), schema.get<int>());
    }
    if (schema >= 3) {
        project.stages = read_stages(document.at("stageDefinitions"), schema >= 8);
    }
    if (schema >= 7) {
        project.actions = read_layout(document.value("inputActions", Json::array()));
        for (const auto& character : project.characters) {
            for (const auto& command : character.commands) {
                for (const auto& action : command.actions)
                    if (!find_action(project.actions, action))
                        throw std::runtime_error("A command references a missing input action.");
                for (const auto& action : command.sequence)
                    if (!find_action(project.actions, action))
                        throw std::runtime_error("A command sequence references a missing input action.");
            }
            for (const auto& transition : character.gameplay.transitions)
                if (!transition.action.empty() && !find_action(project.actions, transition.action))
                    throw std::runtime_error("A state transition references a missing input action.");
        }
    }
    if (schema >= 8) project.game = read_game(document.value("game", Json::object()), project);
    validate(project);
    return project;
}

void write_document(const fs::path& path, const Json& document, bool replace) {
    const fs::path target = fs::absolute(path);
    const auto bytes = document.dump(2) + "\n";
    const StagingDirectory stage(target.parent_path());
    const fs::path pending = stage.path / "manifest";
    std::ofstream output(pending, std::ios::binary);
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    output.close();
#ifdef _WIN32
    const DWORD flags = replace ? MOVEFILE_REPLACE_EXISTING : 0;
    if (!MoveFileExW(pending.c_str(), target.c_str(), flags)) {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
            "Could not publish the saved project");
    }
#else
    if (replace) {
        fs::rename(pending, target);
    } else {
        fs::create_hard_link(pending, target);
    }
#endif
}

void reject_link(const fs::path& path) {
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const auto error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
            return;
        }
        throw std::system_error(static_cast<int>(error), std::system_category(), "Could not check the sprite path");
    }
    const bool link = (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    const bool link = fs::is_symlink(fs::symlink_status(path));
#endif
    if (link) {
        throw std::runtime_error("Sprite paths cannot pass through links or junctions inside the assets folder.");
    }
}
}

std::string new_object_id() {
    return random_id();
}

fs::path path_from_utf8(const std::string& value) {
    return fs::path(std::u8string(value.begin(), value.end()));
}

std::string path_to_utf8(const fs::path& path) {
    const auto value = path.u8string();
    return {value.begin(), value.end()};
}

static fs::path asset_path(const fs::path& manifest, const std::string& relative, const char* extension) {
    const auto path = path_from_utf8(relative);
    if (!relative.starts_with("assets/") || relative.find_first_of("\\:*?<>|\r\n\t") != std::string::npos ||
        relative.find('\0') != std::string::npos ||
        path.has_root_path() || path.extension() != extension) {
        throw std::runtime_error("Asset path must reference a project file of the expected type under assets/.");
    }
    auto target = fs::absolute(manifest).lexically_normal().parent_path();
    for (const auto& component : path) {
        const auto name = path_to_utf8(component);
        if (name.empty() || name.ends_with('.') || name.ends_with(' ')) {
            throw std::runtime_error("Sprite paths must stay inside the project.");
        }
        target /= component;
        reject_link(target);
    }
    return target;
}

fs::path sprite_path(const fs::path& manifest, const std::string& relative) { return asset_path(manifest, relative, ".png"); }
fs::path sound_path(const fs::path& manifest, const std::string& relative) { return asset_path(manifest, relative, ".wav"); }

std::string import_sound(const fs::path& manifest, const fs::path& source) {
    const auto relative = "assets/" + random_id() + ".wav";
    const auto target = sound_path(manifest, relative);
    fs::create_directories(target.parent_path());
    fs::copy_file(source, target);
    return relative;
}

std::string import_sprite(const fs::path& manifest, const fs::path& source) {
    const auto relative = "assets/" + random_id() + ".png";
    const auto target = sprite_path(manifest, relative);
    fs::create_directories(target.parent_path());
    fs::copy_file(source, target);
    return relative;
}

void export_game(const fs::path& manifest, const fs::path& runtime, const fs::path& destination) {
    validate_path(manifest);
    const auto document = read_document(manifest);
    const auto project = decode(document);
    if (project.characters.empty() || project.stages.empty())
        throw std::runtime_error("Export needs at least one character and stage.");
    if (!fs::is_regular_file(runtime)) throw std::runtime_error("FirstFrame Runtime is missing beside Studio.");
    if (destination.empty()) throw std::runtime_error("Choose a new export folder.");
    const auto target = fs::absolute(destination).lexically_normal();
    if (target.filename().empty() || fs::exists(target) || !fs::is_directory(target.parent_path()))
        throw std::runtime_error("Choose a new export folder inside an existing directory.");
    reject_link(target);
    const ExportDirectory staging(target.parent_path());
    const auto package = staging.path / "package";
    fs::create_directory(package);
    fs::copy_file(runtime, package / runtime.filename());
    write_document(package / "game.ffproject", document, false);
#ifdef _WIN32
    for (const auto* dependency : {"libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"}) {
        const auto source = runtime.parent_path() / dependency;
        if (fs::is_regular_file(source)) fs::copy_file(source, package / dependency);
    }
#endif
    std::set<std::string> sprites, sounds;
    const auto clip_assets = [&](const Animation& clip) {
        for (const auto& frame : clip.frames) if (!frame.sprite.empty()) sprites.insert(frame.sprite);
    };
    for (const auto& character : project.characters) {
        for (const auto& animation : character.animations) clip_assets(animation);
        for (const auto& animation : character.custom_animations) clip_assets(animation.clip);
    }
    for (const auto& stage : project.stages) {
        if (!stage.background.empty()) sprites.insert(stage.background);
        if (!stage.foreground.empty()) sprites.insert(stage.foreground);
        if (!stage.music.empty()) sounds.insert(stage.music);
    }
    if (!project.game.hit_sound.empty()) sounds.insert(project.game.hit_sound);
    if (!project.game.block_sound.empty()) sounds.insert(project.game.block_sound);
    const auto copy_assets = [&](const auto& assets, auto resolve) {
        for (const auto& asset : assets) {
            const auto source = resolve(manifest, asset);
            if (!fs::is_regular_file(source)) throw std::runtime_error("Missing export asset: " + asset);
            const auto output = package / path_from_utf8(asset);
            fs::create_directories(output.parent_path());
            fs::copy_file(source, output);
        }
    };
    copy_assets(sprites, sprite_path);
    copy_assets(sounds, sound_path);
#ifdef _WIN32
    if (!MoveFileExW(package.c_str(), target.c_str(), 0))
        throw std::runtime_error("Could not publish the package to the selected folder.");
#else
    if (fs::exists(target)) throw std::runtime_error("The export folder already exists.");
    fs::rename(package, target);
#endif
}

Project create_project(const fs::path& manifest, const std::string& name) {
    const Project project{random_id(), name, {}, {}};
    create_project(manifest, project);
    return project;
}

void create_project(const fs::path& manifest, const Project& project) {
    validate_path(manifest);
    validate(project);
    Json document{{"schemaVersion", project_schema_version}, {"id", project.id}, {"name", project.name},
        {"characterDefinitions", write_characters(project.characters, Json::array())},
        {"stageDefinitions", write_stages(project.stages, Json::array())}};
    write_layout(document, project.actions);
    write_game(document, project.game);
    decode(document);
    write_document(manifest, document, false);
}

Project load_project(const fs::path& manifest) {
    validate_path(manifest);
    return decode(read_document(manifest));
}

namespace {
Json update_project(Json document, const Project& project) {
    validate(project);
    const auto existing = decode(document);
    if (existing.id != project.id) {
        throw std::runtime_error("The project on disk has a different ID.");
    }
    document["name"] = project.name;
    if (document["schemaVersion"] == 1 && document.contains("characterDefinitions")) {
        throw std::runtime_error("The legacy project has a conflicting characterDefinitions field.");
    }
    const auto previous = document.value("characterDefinitions", Json::array());
    if (document["schemaVersion"] < 3) {
        if (document.contains("stageDefinitions")) {
            throw std::runtime_error("The legacy project has a conflicting stageDefinitions field.");
        }
        for (const auto& character : previous) {
            if (character.contains("combat")) {
                throw std::runtime_error("A legacy character has a conflicting combat field.");
            }
            if (character.contains("spriteAppearance")) {
                throw std::runtime_error("A legacy character has a conflicting spriteAppearance field.");
            }
            for (std::size_t i = 7; i < motion_names.size(); ++i) {
                if (character.at("animations").contains(std::string(motion_names[i]))) {
                    throw std::runtime_error("A legacy character has a conflicting combat animation name.");
                }
            }
        }
    } else if (document["schemaVersion"] == 3) {
        for (const auto& character : previous) {
            const auto& combat = character.at("combat");
            if (combat.contains("advanced")) {
                throw std::runtime_error("A legacy character already uses the reserved advanced combat field.");
            }
            for (const auto action : action_names) {
                if (combat.at("attacks").at(std::string(action)).contains("advanced")) {
                    throw std::runtime_error("A legacy attack already uses the reserved advanced combat field.");
                }
            }
            for (std::size_t i = legacy_motion_count; i < motion_names.size(); ++i) {
                if (character.at("animations").contains(std::string(motion_names[i]))) {
                    throw std::runtime_error("A legacy character already uses a reserved reaction animation name.");
                }
            }
        }
    }
    if (document["schemaVersion"] >= 3 && document["schemaVersion"] < 5) {
        for (const auto& character : previous) {
            const auto& combat = character.at("combat");
            if (combat.contains("commands") || combat.contains("buttonFallback") || combat.contains("comboScaling")) {
                throw std::runtime_error("A legacy character already uses a reserved command or combo field.");
            }
            for (const auto action : action_names) {
                if (combat.at("attacks").at(std::string(action)).contains("cancelRoutes")) {
                    throw std::runtime_error("A legacy attack already uses the reserved cancel routes field.");
                }
            }
        }
    }
    if (document["schemaVersion"] < 6) {
        for (const auto& character : previous) {
            if (character.contains("script")) {
                throw std::runtime_error("A legacy character already uses the reserved script field.");
            }
        }
    }
    if (document["schemaVersion"] < 7) {
        if (document.contains("inputActions")) throw std::runtime_error("A legacy project already uses inputActions.");
        for (const auto& character : previous) {
            if (character.contains("gameplay")) throw std::runtime_error("A legacy character already uses gameplay.");
            if (character.contains("customAnimations")) throw std::runtime_error("A legacy character already uses customAnimations.");
            if (character.contains("script") && character.at("script").contains("gameplay"))
                throw std::runtime_error("A legacy script already uses gameplay.");
            if (!character.contains("combat")) continue;
            const auto& combat = character.at("combat");
            if (combat.contains("extraAttacks")) throw std::runtime_error("A legacy character already uses extraAttacks.");
            for (const auto& command : combat.value("commands", Json::array()))
                if (command.contains("input")) throw std::runtime_error("A legacy command already uses input.");
            for (const auto& attack : combat.at("attacks")) {
                if (attack.contains("gameplay")) throw std::runtime_error("A legacy attack already uses gameplay.");
                for (const auto& route : attack.value("cancelRoutes", Json::array()))
                    if (route.contains("attack") || route.contains("ability") || route.contains("luaCondition"))
                        throw std::runtime_error("A legacy cancel route uses a reserved gameplay field.");
            }
        }
    }
    if (document["schemaVersion"] < 8) {
        if (document.contains("game")) throw std::runtime_error("A legacy project already uses the reserved game field.");
        for (const auto& stage : document.value("stageDefinitions", Json::array()))
            if (stage.contains("presentation")) throw std::runtime_error("A legacy stage already uses presentation.");
    }
    document["schemaVersion"] = project_schema_version;
    write_layout(document, project.actions);
    write_game(document, project.game);
    document["characterDefinitions"] = write_characters(project.characters, previous);
    document["stageDefinitions"] = write_stages(project.stages, document.value("stageDefinitions", Json::array()));
    decode(document);
    return document;
}

fs::path recovery_path(const fs::path& manifest) {
    auto recovery = manifest;
    recovery += ".autosave";
    reject_link(recovery);
    return recovery;
}

std::string fingerprint(const Json& document) {
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char byte : document.dump()) {
        hash = (hash ^ byte) * 1099511628211ull;
    }
    return std::to_string(hash);
}

Json read_recovery(const fs::path& path, const std::string& id) {
    auto record = read_document(path);
    if (record.at("recoveryVersion") != 1 || record.at("id") != id ||
        !record.at("base").is_string() || decode(record.at("draft")).id != id) {
        throw std::runtime_error("The recovery file does not belong to this project.");
    }
    return record;
}
}

void save_project(const fs::path& manifest, const Project& project) {
    validate_path(manifest);
    write_document(manifest, update_project(read_document(manifest), project), true);
}

void validate_project_draft(const fs::path& manifest, const Project& project) {
    validate_path(manifest);
    update_project(read_document(manifest), project);
}

void save_recovery(const fs::path& manifest, const Project& saved, const Project& draft) {
    const auto original = read_document(manifest);
    if (decode(original) != saved) {
        throw std::runtime_error("The project on disk changed. Recovery could not be updated.");
    }
    const auto path = recovery_path(manifest);
    if (fs::exists(path)) {
        read_recovery(path, saved.id);
    }
    const Json record{{"recoveryVersion", 1}, {"id", saved.id}, {"base", fingerprint(original)},
        {"draft", update_project(original, draft)}};
    write_document(path, record, true);
}

std::optional<Project> load_recovery(const fs::path& manifest) {
    const auto path = recovery_path(manifest);
    if (!fs::exists(path)) {
        return std::nullopt;
    }
    const auto original = read_document(manifest);
    const auto record = read_recovery(path, decode(original).id);
    if (record.at("base") != fingerprint(original)) {
        return std::nullopt;
    }
    return decode(record.at("draft"));
}

void clear_recovery(const fs::path& manifest) {
    const auto path = recovery_path(manifest);
    if (fs::exists(path)) {
        read_recovery(path, decode(read_document(manifest)).id);
        fs::remove(path);
    }
}
}
