#pragma once
#include "simulation/character.hpp"
#include "simulation/stage.hpp"
#include <map>
#include <string_view>

namespace firstframe {
enum class CharacterStandard : unsigned { Health, Meter, WakeUp, Forward, Backward, Jump, Gravity };
enum class StageStandard : unsigned { Geometry, RoundTime, Zoom, CameraOffset, Parallax };
inline constexpr std::array<std::string_view, 7> character_standard_names{
    "health", "meter", "wakeUp", "forward", "backward", "jump", "gravity"};
inline constexpr std::array<std::string_view, 5> stage_standard_names{
    "geometry", "roundTime", "zoom", "cameraOffset", "parallax"};
using StandardLinks = std::map<std::string, unsigned, std::less<>>;

struct CharacterStandards {
    int health = 1000, meter_max = 0, meter_start = 0, wake_up = 0;
    Movement movement;
    bool operator==(const CharacterStandards&) const = default;
};

struct ProjectStandards {
    CharacterStandards character;
    Stage stage;
    StandardLinks character_links, stage_links;
    bool operator==(const ProjectStandards&) const = default;

    Character resolve(const Character& definition) const;
    Stage resolve(const Stage& definition) const;
};

unsigned linked_standards(const StandardLinks& links, std::string_view id);
void set_standard_links(StandardLinks& links, const std::string& id, unsigned mask);
void apply_standards(Character& definition, const CharacterStandards& defaults, unsigned mask);
void apply_standards(Stage& definition, const Stage& defaults, unsigned mask);
constexpr unsigned standard_bit(CharacterStandard field) { return 1u << static_cast<unsigned>(field); }
constexpr unsigned standard_bit(StageStandard field) { return 1u << static_cast<unsigned>(field); }
inline constexpr unsigned all_character_standards = (1u << character_standard_names.size()) - 1;
inline constexpr unsigned all_stage_standards = (1u << stage_standard_names.size()) - 1;
}
