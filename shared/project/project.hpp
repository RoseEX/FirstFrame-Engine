#pragma once
#include <filesystem>
#include <string>

namespace firstframe {
struct Project {
    std::string id;
    std::string name;
};

inline constexpr int project_schema_version = 1;

std::filesystem::path path_from_utf8(const std::string& value);
std::string path_to_utf8(const std::filesystem::path& path);
Project create_project(const std::filesystem::path& manifest, const std::string& name);
Project load_project(const std::filesystem::path& manifest);
void save_project(const std::filesystem::path& manifest, const Project& project);
}
