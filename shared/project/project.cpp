#include "project/project.hpp"

#include <nlohmann/json.hpp>

#include <fstream>
#include <random>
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
    if (project.id.size() != 32 ||
        project.id.find_first_not_of("0123456789abcdef") != std::string::npos) {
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
    return Json::parse(input);
}

Project decode(const Json& document) {
    const auto& schema = document.at("schemaVersion");
    if (!schema.is_number_integer() || schema != project_schema_version) {
        throw std::runtime_error("This project schema version is unsupported.");
    }
    Project project{document.at("id").get<std::string>(), document.at("name").get<std::string>()};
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
}

fs::path path_from_utf8(const std::string& value) {
    return fs::path(std::u8string(value.begin(), value.end()));
}

std::string path_to_utf8(const fs::path& path) {
    const auto value = path.u8string();
    return {value.begin(), value.end()};
}

Project create_project(const fs::path& manifest, const std::string& name) {
    validate_path(manifest);
    const Project project{random_id(), name};
    validate(project);
    write_document(manifest, Json{{"schemaVersion", project_schema_version},
        {"id", project.id}, {"name", project.name}}, false);
    return project;
}

Project load_project(const fs::path& manifest) {
    validate_path(manifest);
    return decode(read_document(manifest));
}

void save_project(const fs::path& manifest, const Project& project) {
    validate_path(manifest);
    validate(project);
    auto document = read_document(manifest);
    if (decode(document).id != project.id) {
        throw std::runtime_error("The project on disk has a different ID.");
    }
    document["name"] = project.name;
    write_document(manifest, document, true);
}
}
