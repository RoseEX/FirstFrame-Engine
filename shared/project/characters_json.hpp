#pragma once
#include "simulation/character.hpp"
#include "simulation/stage.hpp"
#include <nlohmann/json_fwd.hpp>

namespace firstframe {
std::vector<Character> read_characters(const nlohmann::json& definitions, int schema);
nlohmann::json write_characters(const std::vector<Character>& characters, const nlohmann::json& previous);
std::vector<Stage> read_stages(const nlohmann::json& definitions, bool extended);
nlohmann::json write_stages(const std::vector<Stage>& stages, const nlohmann::json& previous);
bool valid_object_id(const std::string& id);
}
