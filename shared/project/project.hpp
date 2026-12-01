#pragma once
#include "simulation/character.hpp"
#include "simulation/stage.hpp"
#include "project/game_settings.hpp"
#include <filesystem>
#include <optional>
#include <string>

namespace firstframe {
struct Project {
    std::string id;
    std::string name;
    std::vector<Character> characters;
    std::vector<Stage> stages;
    InputLayout actions;
    GameSettings game;
    bool operator==(const Project&) const = default;
};

inline constexpr int project_schema_version = 8;

std::string new_object_id();
std::filesystem::path path_from_utf8(const std::string& value);
std::string path_to_utf8(const std::filesystem::path& path);
std::filesystem::path sprite_path(const std::filesystem::path& manifest, const std::string& relative);
std::filesystem::path sound_path(const std::filesystem::path& manifest, const std::string& relative);
std::string import_sound(const std::filesystem::path& manifest, const std::filesystem::path& source);
std::string import_sprite(const std::filesystem::path& manifest, const std::filesystem::path& source);
Project create_project(const std::filesystem::path& manifest, const std::string& name);
void create_project(const std::filesystem::path& manifest, const Project& project);
Project load_project(const std::filesystem::path& manifest);
void save_project(const std::filesystem::path& manifest, const Project& project);
void export_game(const std::filesystem::path& manifest, const std::filesystem::path& runtime,
    const std::filesystem::path& destination);
void validate_project_draft(const std::filesystem::path& manifest, const Project& project);
void save_recovery(const std::filesystem::path& manifest, const Project& saved, const Project& draft);
std::optional<Project> load_recovery(const std::filesystem::path& manifest);
void clear_recovery(const std::filesystem::path& manifest);
}
