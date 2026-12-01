#pragma once
#include "simulation/character.hpp"
#include "simulation/stage.hpp"
#include <filesystem>
#include <string>

namespace firstframe {
struct Project {
    std::string id;
    std::string name;
    std::vector<Character> characters;
    std::vector<Stage> stages;
    bool operator==(const Project&) const = default;
};

inline constexpr int project_schema_version = 5;

std::string new_object_id();
std::filesystem::path path_from_utf8(const std::string& value);
std::string path_to_utf8(const std::filesystem::path& path);
std::filesystem::path sprite_path(const std::filesystem::path& manifest, const std::string& relative);
std::string import_sprite(const std::filesystem::path& manifest, const std::filesystem::path& source);
Project create_project(const std::filesystem::path& manifest, const std::string& name);
void create_project(const std::filesystem::path& manifest, const Project& project);
Project load_project(const std::filesystem::path& manifest);
void save_project(const std::filesystem::path& manifest, const Project& project);
}
