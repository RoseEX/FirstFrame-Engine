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

Project decode(const Json& document) {
    const auto& schema = document.at("schemaVersion");
    if (!schema.is_number_integer() ||
        (schema != 1 && schema != 2 && schema != 3 && schema != 4 && schema != 5 && schema != 6 &&
            schema != project_schema_version)) {
        throw std::runtime_error("This project schema version is unsupported.");
    }
    Project project{document.at("id").get<std::string>(), document.at("name").get<std::string>(), {}, {}};
    if (schema != 1) {
        project.characters = read_characters(document.at("characterDefinitions"), schema.get<int>());
    }
    if (schema >= 3) {
        project.stages = read_stages(document.at("stageDefinitions"));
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

fs::path sprite_path(const fs::path& manifest, const std::string& relative) {
    const auto path = path_from_utf8(relative);
    if (!relative.starts_with("assets/") || relative.find_first_of("\\:*?<>|\r\n\t") != std::string::npos ||
        relative.find('\0') != std::string::npos ||
        path.has_root_path() || path.extension() != ".png") {
        throw std::runtime_error("Sprite paths must reference a project PNG under assets/.");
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

std::string import_sprite(const fs::path& manifest, const fs::path& source) {
    const auto relative = "assets/" + random_id() + ".png";
    const auto target = sprite_path(manifest, relative);
    fs::create_directories(target.parent_path());
    fs::copy_file(source, target);
    return relative;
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
    document["schemaVersion"] = project_schema_version;
    write_layout(document, project.actions);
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
