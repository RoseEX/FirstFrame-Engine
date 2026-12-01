#pragma once
#include "simulation/character.hpp"
#include "simulation/stage.hpp"
#include "simulation/match.hpp"
#include "project/game_settings.hpp"
#include "project/standards.hpp"
#include <filesystem>
#include <map>
#include <optional>
#include <string>

namespace firstframe {
struct AssetFolder {
    std::string name, parent;
    bool operator==(const AssetFolder&) const = default;
};

struct Project {
    std::string id;
    std::string name;
    std::vector<Character> characters;
    std::vector<Stage> stages;
    InputLayout actions;
    GameSettings game;
    ProjectStandards standards;
    std::map<std::string, std::string, std::less<>> asset_labels;
    std::map<std::string, AssetFolder, std::less<>> asset_folders;
    std::map<std::string, std::string, std::less<>> asset_locations;
    bool operator==(const Project&) const = default;
};

inline constexpr int project_schema_version = 11;
inline constexpr std::size_t max_asset_folders = 4096;
bool valid_asset_folder_name(std::string_view name);

using TeamSelection = std::array<std::array<std::size_t, max_team_members>, 2>;
InputLayout match_layout(const Project& project);
Match project_match(const Project& project, const TeamSelection& selection, std::size_t stage,
    InputRules rules = {}, std::uint32_t seed = 1);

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
