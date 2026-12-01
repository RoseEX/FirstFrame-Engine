#pragma once
#include <cstddef>
#include <string>

namespace firstframe {
inline constexpr std::size_t max_team_members = 3;
inline constexpr char built_in_tag_action[] = "tag";
inline constexpr int max_tag_cooldown = 3600;

struct TagRules {
    bool enabled = false;
    int size = 2;
    bool manual = true, replace_on_ko = true;
    int cooldown = 180;
    std::string action = built_in_tag_action;
    bool operator==(const TagRules&) const = default;
};
}
