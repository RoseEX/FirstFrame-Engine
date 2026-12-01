#include "editors/standards_editor.hpp"
#include "application/studio_ui.hpp"
#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace firstframe {
namespace {
constexpr const char* character_labels[]{"Health", "Meter", "Wake-up", "Forward speed", "Backward speed", "Jump speed", "Gravity"};
constexpr const char* stage_labels[]{"Geometry", "Round time", "Camera zoom", "Vertical offset", "Parallax"};

void integer(const char* label, int& value, int lower, int upper) {
    ImGui::SetNextItemWidth(125 * ImGui::GetStyle().FontScaleMain);
    if (ImGui::InputInt(label, &value)) value = std::clamp(value, lower, upper);
}

void fixed(const char* label, Fixed& value, float min, float max) {
    auto amount = static_cast<float>(value.bits()) / Fixed::scale;
    ImGui::SetNextItemWidth(125 * ImGui::GetStyle().FontScaleMain);
    if (ImGui::DragFloat(label, &amount, .025f, min, max, "%.3f", ImGuiSliderFlags_AlwaysClamp) && std::isfinite(amount))
        value = Fixed::raw(static_cast<std::int32_t>(std::lround(static_cast<double>(amount) * Fixed::scale)));
}

template<class Definition, class Defaults, class Draw>
void property(const char* name, unsigned bit, Definition& authored, Definition& effective,
    const Defaults* defaults, StandardLinks* links, Draw draw) {
    ImGui::PushID(name);
    bool linked = false;
    if (links) {
        const auto mask = linked_standards(*links, authored.id);
        linked = (mask & bit) != 0;
        const auto label = std::string("Use project default for ") + name;
        if (ImGui::Checkbox(label.c_str(), &linked)) {
            set_standard_links(*links, authored.id, linked ? mask | bit : mask & ~bit);
            if (!linked) apply_standards(authored, *defaults, bit);
        }
    }
    ImGui::BeginDisabled(linked);
    draw(linked ? effective : authored);
    ImGui::EndDisabled();
    ImGui::PopID();
}

void geometry(Stage& stage) {
    integer("Left boundary", stage.left, -4096, stage.right - 256);
    integer("Right boundary", stage.right, stage.left + 256, 4096);
    integer("Ground Y", stage.ground, -1024, 1024);
    stage.camera_left = std::clamp(stage.camera_left, stage.left, stage.right);
    stage.camera_right = std::clamp(stage.camera_right, stage.camera_left, stage.right);
    integer("Camera center left", stage.camera_left, stage.left, stage.camera_right);
    integer("Camera center right", stage.camera_right, stage.camera_left, stage.right);
    const int lower = stage.left + 12, upper = stage.right - 12;
    for (auto& spawn : stage.spawn) spawn = std::clamp(spawn, lower, upper);
    integer("Player 1 spawn", stage.spawn[0], lower, upper);
    integer("Player 2 spawn", stage.spawn[1], lower, upper);
}

std::string value(const Character& character, CharacterStandard field) {
    switch (field) {
    case CharacterStandard::Health: return std::to_string(character.max_health);
    case CharacterStandard::Meter: return std::to_string(character.meter_start) + " / " + std::to_string(character.meter_max);
    case CharacterStandard::WakeUp: return std::to_string(character.wake_up) + " ticks";
    case CharacterStandard::Forward: return std::to_string(character.movement.forward.bits() / static_cast<float>(Fixed::scale));
    case CharacterStandard::Backward: return std::to_string(character.movement.backward.bits() / static_cast<float>(Fixed::scale));
    case CharacterStandard::Jump: return std::to_string(character.movement.jump.bits() / static_cast<float>(Fixed::scale));
    case CharacterStandard::Gravity: return std::to_string(character.movement.gravity.bits() / static_cast<float>(Fixed::scale));
    }
    return {};
}

std::string value(const Stage& stage, StageStandard field) {
    switch (field) {
    case StageStandard::Geometry:
        return "Edges " + std::to_string(stage.left) + " / " + std::to_string(stage.right) +
            " | ground " + std::to_string(stage.ground) +
            " | camera " + std::to_string(stage.camera_left) + " / " + std::to_string(stage.camera_right) +
            " | spawns " + std::to_string(stage.spawn[0]) + " / " + std::to_string(stage.spawn[1]);
    case StageStandard::RoundTime: return stage.round_seconds ? std::to_string(stage.round_seconds) + " s" : "Untimed";
    case StageStandard::Zoom: return std::to_string(stage.camera_zoom) + "%";
    case StageStandard::CameraOffset: return std::to_string(stage.camera_offset);
    case StageStandard::Parallax: return std::to_string(stage.parallax) + "%";
    }
    return {};
}
}

void edit_character_standards(Character& character, ProjectStandards* defaults) {
    Character effective;
    if (defaults) apply_standards(effective, defaults->character, all_character_standards);
    const auto edit = [&](CharacterStandard field, auto draw) {
        property(character_labels[static_cast<unsigned>(field)], standard_bit(field), character, effective,
            defaults ? &defaults->character : nullptr, defaults ? &defaults->character_links : nullptr, draw);
    };
    edit(CharacterStandard::Health, [](auto& ch) { integer("Maximum health", ch.max_health, 1, 10000); });
    edit(CharacterStandard::Meter, [](auto& ch) {
        integer("Maximum meter", ch.meter_max, 0, 10000);
        ch.meter_start = std::min(ch.meter_start, ch.meter_max);
        integer("Starting meter", ch.meter_start, 0, ch.meter_max);
    });
    edit(CharacterStandard::WakeUp, [](auto& ch) { integer("Invulnerable wake-up ticks", ch.wake_up, 0, 600); });
    ImGui::SeparatorText("Movement");
    edit(CharacterStandard::Forward, [](auto& ch) { fixed("Forward / tick", ch.movement.forward, 0, 64); });
    edit(CharacterStandard::Backward, [](auto& ch) { fixed("Backward / tick", ch.movement.backward, 0, 64); });
    edit(CharacterStandard::Jump, [](auto& ch) { fixed("Jump / tick", ch.movement.jump, 0, 64); });
    edit(CharacterStandard::Gravity,
        [](auto& ch) { fixed("Gravity / tick", ch.movement.gravity, 1.0f / Fixed::scale, 32); });
}

void edit_stage_standards(Stage& stage, ProjectStandards* defaults) {
    Stage effective;
    if (defaults) apply_standards(effective, defaults->stage, all_stage_standards);
    const auto edit = [&](StageStandard field, auto draw) {
        property(stage_labels[static_cast<unsigned>(field)], standard_bit(field), stage, effective,
            defaults ? &defaults->stage : nullptr, defaults ? &defaults->stage_links : nullptr, draw);
    };
    edit(StageStandard::Geometry, geometry);
    edit(StageStandard::RoundTime, [](auto& value) { integer("Round seconds (0 = untimed)", value.round_seconds, 0, 999); });
    edit(StageStandard::Zoom, [](auto& value) { integer("Camera zoom (%)", value.camera_zoom, 25, 300); });
    edit(StageStandard::CameraOffset, [](auto& value) { integer("Vertical camera offset", value.camera_offset, -240, 240); });
    edit(StageStandard::Parallax, [](auto& value) { integer("Background parallax (%)", value.parallax, 0, 200); });
}

void StandardsEditor::draw(Project& project) {
    auto& defaults = project.standards;
    ImGui::TextWrapped("New characters and stages use these defaults. Existing entries can keep their values or link to a default.");
    if (ImGui::CollapsingHeader("Character defaults", ImGuiTreeNodeFlags_DefaultOpen)) {
        Character character;
        apply_standards(character, defaults.character, all_character_standards);
        edit_character_standards(character, nullptr);
        defaults.character = {character.max_health, character.meter_max, character.meter_start, character.wake_up,
            character.movement};
    }
    if (ImGui::CollapsingHeader("Stage defaults")) edit_stage_standards(defaults.stage, nullptr);
    if (!ImGui::CollapsingHeader("Apply to existing entries")) return;
    const char* categories[]{"Characters", "Stages"};
    if (ImGui::Combo("Entries", &category_, categories, 2)) {
        selected_.clear();
        field_ = 0;
    }
    if (ImGui::Combo("Standard", &field_, category_ == 0 ? character_labels : stage_labels,
            category_ == 0 ? static_cast<int>(std::size(character_labels)) : static_cast<int>(std::size(stage_labels))))
        selected_.clear();
    const auto bulk = [&](const auto& items, auto field, auto& links, const auto& standard) {
        const auto bit = standard_bit(field);
        const auto changed = [&](const auto& item) { return selected_.contains(item.id) && !(linked_standards(links, item.id) & bit); };
        if (ImGui::Button("Select all unlinked")) {
            for (const auto& item : items) if (!(linked_standards(links, item.id) & bit)) selected_.insert(item.id);
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear selection")) selected_.clear();
        if (ImGui::BeginTable("Preview", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {
            ImGui::TableSetupColumn("Entry");
            ImGui::TableSetupColumn("Current");
            ImGui::TableSetupColumn("Project default");
            ImGui::TableHeadersRow();
            for (const auto& item : items) {
                ImGui::PushID(item.id.c_str());
                ImGui::TableNextColumn();
                const bool linked = (linked_standards(links, item.id) & bit) != 0;
                bool selected = changed(item);
                ImGui::BeginDisabled(linked);
                if (ImGui::Checkbox("##select", &selected)) {
                    if (selected) selected_.insert(item.id);
                    else selected_.erase(item.id);
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::TextWrapped("%s", item.name.c_str());
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", linked ? "Linked" : value(item, field).c_str());
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", value(standard, field).c_str());
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        const auto count = std::ranges::count_if(items, changed);
        const auto button = "Link " + std::to_string(count) + " selected to project default";
        ImGui::BeginDisabled(count == 0);
        if (studio_ui::action(button.c_str())) {
            for (const auto& item : items) {
                if (changed(item)) set_standard_links(links, item.id, linked_standards(links, item.id) | bit);
            }
            selected_.clear();
        }
        ImGui::EndDisabled();
    };
    if (category_ == 0) {
        Character standard;
        apply_standards(standard, defaults.character, all_character_standards);
        bulk(project.characters, static_cast<CharacterStandard>(field_), defaults.character_links, standard);
    } else {
        bulk(project.stages, static_cast<StageStandard>(field_), defaults.stage_links, defaults.stage);
    }
}
}
