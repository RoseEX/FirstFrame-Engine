#pragma once
#include "simulation/character.hpp"
#include <nlohmann/json_fwd.hpp>

namespace firstframe {
std::vector<Character> read_characters(const nlohmann::json& definitions);
nlohmann::json write_characters(const std::vector<Character>& characters, const nlohmann::json& previous);
bool valid_object_id(const std::string& id);
}
