#pragma once
#include "project/project.hpp"

namespace firstframe {
Project create_demo(const std::filesystem::path& manifest, Project project = {});
}
