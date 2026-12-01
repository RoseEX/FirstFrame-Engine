#pragma once
#include "project/project.hpp"
#include <set>

namespace firstframe {
void edit_character_standards(Character& character, ProjectStandards* defaults);
void edit_stage_standards(Stage& stage, ProjectStandards* defaults);

class StandardsEditor {
public:
    void draw(Project& project);
private:
    int category_ = 0, field_ = 0;
    std::set<std::string> selected_;
};
}
