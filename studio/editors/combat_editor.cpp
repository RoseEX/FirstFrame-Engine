#include "editors/combat_editor.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace firstframe {
namespace {
template<class Item>
bool select_item(const char* label, const std::vector<Item>& items, std::size_t& selected) {
    selected = std::min(selected, items.size() - 1);
    bool changed = false;
    if (ImGui::BeginCombo(label, items[selected].name.c_str())) {
        for (std::size_t i = 0; i < items.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(items[i].name.c_str(), i == selected)) {
                selected = i;
                changed = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

void integer(const char* label, int& value, int lower, int upper) {
    if (ImGui::InputInt(label, &value, 1, 10)) {
        value = std::clamp(value, lower, upper);
    }
}

template<class Enum, std::size_t N>
bool choice(const char* label, Enum& selected, const std::array<std::string_view, N>& names) {
    bool changed = false;
    if (ImGui::BeginCombo(label, names[static_cast<std::size_t>(selected)].data())) {
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (ImGui::Selectable(names[i].data(), i == static_cast<std::size_t>(selected))) {
                selected = static_cast<Enum>(i);
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

void advanced_attack(AdvancedAttack& move) {
    if (!ImGui::CollapsingHeader("Advanced combat")) {
        return;
    }
    integer("Launch speed", move.launch, 0, 64);
    integer("Knockdown ticks", move.knockdown, 0, 600);
    integer("Counter damage bonus", move.counter_damage, 0, 10000);
    integer("Counter hitstun bonus", move.counter_stun, 0, 600);
    integer("Invulnerability start frame", move.invulnerable.start, 0, 1800);
    integer("Invulnerability ticks", move.invulnerable.ticks, 0, 1800);
    integer("Armor start frame", move.armor.start, 0, 1800);
    integer("Armor ticks", move.armor.ticks, 0, 1800);
    integer("Armor hits", move.armor_hits, 0, 64);
    integer("Meter cost", move.meter_cost, 0, 10000);
    integer("Meter gain on contact", move.meter_gain, 0, 10000);
    integer("Super freeze ticks", move.super_freeze, 0, 600);
    ImGui::SeparatorText("Cinematic cue");
    if (choice("Trigger", move.cue.trigger, cue_trigger_names) && move.cue.trigger != CueTrigger::Off &&
        move.cue.name.empty()) {
        move.cue.name = "Cue";
    }
    if (move.cue.trigger != CueTrigger::Off) {
        ImGui::InputText("Cue name", &move.cue.name);
        integer("Cue delay (gameplay ticks)", move.cue.delay, 0, 1800);
    }
}

std::string event_message(const MatchEvent& event) {
    const auto actor = "P" + std::to_string(event.actor);
    switch (event.kind) {
    case EventKind::Hit: return actor + " landed " + std::to_string(event.value) + " damage.";
    case EventKind::Blocked: return actor + "'s attack was blocked.";
    case EventKind::Throw: return actor + " threw the opponent.";
    case EventKind::ThrowClash: return "The throws clashed.";
    case EventKind::CounterHit: return actor + " landed a counter hit for " + std::to_string(event.value) + " damage.";
    case EventKind::Armored: return "P" + std::to_string(event.target) + " armored through the hit.";
    case EventKind::ProjectileSpawned: return actor + " launched a projectile.";
    case EventKind::SuperStarted: return actor + " triggered a super freeze.";
    case EventKind::CinematicCue: return actor + " fired cinematic cue " + event.marker + ".";
    default: return {};
    }
}
}

void CombatEditor::reset() {
    view_.clear_assets();
    match_.reset();
    attack_ = stage_edit_ = stage_play_ = 0;
    players_ = {0, 1};
    background_source_.clear();
    diagnostic_.clear();
    event_.clear();
    pause_ = false;
}

void CombatEditor::attacks(Character& character) {
    ImGui::TextUnformatted(character.name.c_str());
    integer("Maximum health", character.max_health, 1, 10000);
    if (ImGui::CollapsingHeader("Meter and wake-up")) {
        integer("Maximum meter", character.meter_max, 0, 10000);
        character.meter_start = std::min(character.meter_start, character.meter_max);
        integer("Starting meter", character.meter_start, 0, character.meter_max);
        integer("Invulnerable wake-up ticks", character.wake_up, 0, 600);
    }
    if (ImGui::Button("Fill unassigned slots with starter attacks")) {
        for (std::size_t i = 0; i < character.attacks.size(); ++i) {
            if (!character.attacks[i].enabled && character.attacks[i] == Attack{}) {
                character.attacks[i] = starter_attack(i);
            }
        }
    }

    ImGui::SeparatorText("Input priority");
    for (std::size_t i = 0; i < character.attack_priority.size(); ++i) {
        if (i > 0) {
            ImGui::SameLine();
        }
        ImGui::TextUnformatted(action_names[character.attack_priority[i]].data());
    }
    if (ImGui::BeginCombo("Logical action", action_names[attack_].data())) {
        for (std::size_t i = 0; i < action_names.size(); ++i) {
            if (ImGui::Selectable(action_names[i].data(), i == attack_)) {
                attack_ = i;
            }
        }
        ImGui::EndCombo();
    }
    auto& order = character.attack_priority;
    const auto selected = std::find(order.begin(), order.end(), static_cast<int>(attack_));
    ImGui::BeginDisabled(selected == order.begin());
    if (ImGui::Button("Raise selected action priority")) {
        std::iter_swap(selected, selected - 1);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(selected == order.end() - 1);
    if (ImGui::Button("Lower selected action priority")) {
        std::iter_swap(selected, selected + 1);
    }
    ImGui::EndDisabled();

    auto& attack = character.attacks[attack_];
    ImGui::Checkbox("Enabled", &attack.enabled);
    ImGui::InputText("Attack name", &attack.name);
    choice("Attack type", attack.advanced.kind, attack_kind_names);
    const bool projectile = attack.advanced.kind == AttackKind::Projectile;
    if (attack.advanced.kind != AttackKind::Throw) {
        choice("Guard level", attack.advanced.guard, guard_level_names);
    }
    if (projectile) {
        integer("Projectile speed", attack.advanced.projectile_speed, 1, 128);
        integer("Projectile lifetime", attack.advanced.projectile_lifetime, 1, 1800);
    }
    if (ImGui::BeginCombo("Animation", motion_names[static_cast<std::size_t>(attack.clip)].data())) {
        for (std::size_t i = 0; i < motion_names.size(); ++i) {
            if (ImGui::Selectable(motion_names[i].data(), static_cast<std::size_t>(attack.clip) == i)) {
                attack.clip = static_cast<Motion>(i);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SeparatorText("Frame data");
    integer("Startup", attack.startup, 0, 600);
    integer("Active", attack.active, 1, 600);
    integer("Recovery", attack.recovery, 0, 600);
    integer("Damage", attack.damage, 0, 10000);
    integer("Hitstun", attack.hitstun, 0, 600);
    integer("Blockstun", attack.blockstun, 0, 600);
    integer("Hitstop", attack.hitstop, 0, 600);
    integer("Knockback", attack.knockback, 0, 64);
    if (!projectile) {
        ImGui::Checkbox("Use hitboxes from animation frames", &attack.frame_hitboxes);
    }
    if (attack.frame_hitboxes && !projectile) {
        const char* category = attack.advanced.kind == AttackKind::Throw ? "Throw" : "Hit";
        ImGui::TextWrapped("Draw %s boxes in Animation & Boxes for this attack's animation.", category);
    } else {
        int box[] = {attack.hitbox.x, attack.hitbox.y, attack.hitbox.width, attack.hitbox.height};
        if (ImGui::InputInt4("Hitbox X / Y / W / H", box)) {
            attack.hitbox = {std::clamp(box[0], -4096, 4096), std::clamp(box[1], -4096, 4096),
                std::clamp(box[2], 1, 4096), std::clamp(box[3], 1, 4096)};
        }
    }
    advanced_attack(attack.advanced);
}

void CombatEditor::stages(Project& project, const std::filesystem::path& manifest) {
    if (ImGui::Button("New stage") && project.stages.size() < 128) {
        Stage stage;
        stage.id = new_object_id();
        stage.name = "Stage " + std::to_string(project.stages.size() + 1);
        project.stages.push_back(std::move(stage));
        stage_edit_ = project.stages.size() - 1;
    }
    if (project.stages.empty()) {
        return;
    }
    select_item("Stage", project.stages, stage_edit_);
    auto& stage = project.stages[stage_edit_];
    ImGui::InputText("Stage name", &stage.name);
    integer("Left boundary", stage.left, -4096, stage.right - 256);
    integer("Right boundary", stage.right, stage.left + 256, 4096);
    integer("Ground Y", stage.ground, -1024, 1024);
    stage.camera_left = std::clamp(stage.camera_left, stage.left, stage.right);
    stage.camera_right = std::clamp(stage.camera_right, stage.camera_left, stage.right);
    integer("Camera center left", stage.camera_left, stage.left, stage.camera_right);
    integer("Camera center right", stage.camera_right, stage.camera_left, stage.right);
    const int lower = stage.left + 12, upper = stage.right - 12;
    for (auto& spawn : stage.spawn) {
        spawn = std::clamp(spawn, lower, upper);
    }
    integer("Player 1 spawn", stage.spawn[0], lower, upper);
    integer("Player 2 spawn", stage.spawn[1], lower, upper);
    integer("Round seconds (0 = untimed)", stage.round_seconds, 0, 999);
    ImGui::InputText("Background PNG path", &background_source_);
    if (ImGui::Button("Import background") && !background_source_.empty()) {
        try {
            const auto source = path_from_utf8(background_source_);
            if (!std::filesystem::is_regular_file(source)) {
                throw std::runtime_error("Choose an existing PNG file.");
            }
            const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(
                SDL_LoadPNG(background_source_.c_str()), SDL_DestroySurface);
            if (!image) {
                throw std::runtime_error(SDL_GetError());
            }
            stage.background = import_sprite(manifest, source);
            diagnostic_.clear();
        } catch (const std::exception& failure) {
            diagnostic_ = failure.what();
        }
    }
    if (!stage.background.empty()) {
        ImGui::SameLine();
        if (ImGui::Button("Clear background")) {
            stage.background.clear();
        }
    }
    if (!diagnostic_.empty()) {
        ImGui::TextWrapped("%s", diagnostic_.c_str());
    }
    const Match preview({Character{}, Character{}}, {}, 1, stage);
    show(preview, manifest, true);
}

void CombatEditor::show(const Match& match, const std::filesystem::path& manifest, bool map) {
    auto* texture = view_.draw(match, manifest, boxes_, map);
    const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);
    ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture)),
        {width, width * MatchView::height / MatchView::width});
    if (!view_.diagnostic().empty()) {
        ImGui::TextWrapped("%s", view_.diagnostic().c_str());
    }
}

bool CombatEditor::playtest(const Project& project, const std::filesystem::path& manifest, unsigned ticks,
    bool window_focused, LocalInput& input, InputRules rules) {
    if (project.characters.empty() || project.stages.empty()) {
        ImGui::TextWrapped("Create a character and stage to start a local match.");
        return false;
    }
    select_item("Player 1", project.characters, players_[0]);
    select_item("Player 2", project.characters, players_[1]);
    select_item("Stage", project.stages, stage_play_);
    if (ImGui::Button(match_ ? "Restart match" : "Start local match")) {
        match_.emplace(std::array{project.characters[players_[0]], project.characters[players_[1]]},
            rules, 1, project.stages[stage_play_]);
        pause_ = false;
        event_.clear();
        input.clear();
    }
    if (!match_) {
        return false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Stop match")) {
        match_.reset();
        return false;
    }
    ImGui::SameLine();
    if (ImGui::Button(pause_ ? "Resume" : "Pause")) {
        pause_ = !pause_;
    }
    ImGui::SameLine();
    const bool step = ImGui::Button("Step tick");
    ImGui::SameLine();
    ImGui::Checkbox("Show boxes", &boxes_);

    const bool focused = window_focused && ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput;
    const unsigned steps = step ? 1u : (pause_ || !focused ? 0u : ticks);
    for (unsigned i = 0; i < steps; ++i) {
        const auto events = match_->step(input.take());
        for (const auto& entry : events.entries()) {
            auto message = event_message(entry);
            if (!message.empty()) {
                event_ = std::move(message);
            }
        }
    }
    show(*match_, manifest);
    if (boxes_) {
        for (std::size_t i = 0; i < match_->state().fighters.size(); ++i) {
            const auto& actor = match_->state().fighters[i];
            const auto motion = motion_names[static_cast<std::size_t>(actor.motion)];
            ImGui::Text("P%zu  %d HP  %d meter  %s  Frame %llu", i + 1, actor.health, actor.meter, motion.data(),
                static_cast<unsigned long long>(actor.motion_tick + 1));
        }
    }
    if (!event_.empty()) {
        ImGui::TextUnformatted(event_.c_str());
    }
    return focused;
}
}
