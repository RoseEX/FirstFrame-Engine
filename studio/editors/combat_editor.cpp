#include "editors/combat_editor.hpp"
#include "application/studio_ui.hpp"
#include "editors/standards_editor.hpp"
#include "platform/desktop.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace firstframe {
namespace {
constexpr std::array<std::string_view, 10> directions{"Off", "1 Down-back", "2 Down", "3 Down-forward",
    "4 Back", "5 Neutral", "6 Forward", "7 Up-back", "8 Up", "9 Up-forward"};
constexpr std::array<std::string_view, 9> charge_directions{directions[0], directions[1], directions[2],
    directions[3], directions[4], directions[6], directions[7], directions[8], directions[9]};
constexpr std::array<std::string_view, 9> motion_directions{directions[1], directions[2], directions[3],
    directions[4], directions[5], directions[6], directions[7], directions[8], directions[9]};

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
    const auto& style = ImGui::GetStyle();
    const auto available = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(label).x - style.ItemInnerSpacing.x - 6;
    const auto minimum = ImGui::GetFrameHeight() * 2.1f;
    ImGui::SetNextItemWidth(std::clamp(available, minimum, std::max(minimum, 160 * style.FontScaleMain)));
    if (ImGui::InputInt(label, &value, 1, 10)) {
        value = std::clamp(value, lower, upper);
    }
}

void edit_color(const char* label, std::array<std::uint8_t, 3>& color) {
    float channels[]{color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f};
    if (ImGui::ColorEdit3(label, channels)) {
        for (std::size_t i = 0; i < color.size(); ++i)
            color[i] = static_cast<std::uint8_t>(std::clamp(channels[i], 0.0f, 1.0f) * 255 + 0.5f);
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

bool choose_attack(const char* label, const Character& character, std::string& id) {
    const auto selected = attack_index(character, id);
    bool changed = false;
    if (ImGui::BeginCombo(label, selected < character.attacks.size() ? character.attacks[selected].name.c_str() : "Select attack")) {
        for (MoveIndex move = 0; move < character.attacks.size(); ++move) {
            const auto stable_id = std::string(attack_id(character, move));
            ImGui::PushID(stable_id.c_str());
            const auto label = move < action_names.size() ?
                stable_id + "  " + character.attacks[move].name : character.attacks[move].name;
            if (ImGui::Selectable(label.c_str(), move == selected)) {
                id = stable_id;
                changed = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

std::string_view command_attack(const Command& command) {
    if (!command.destination.empty()) return command.destination;
    if (command.target < action_names.size()) return action_names[command.target];
    return {};
}

void choose_command_destination(const Character& character, Command& command) {
    const auto attack = attack_index(character, command_attack(command));
    const auto ability = gameplay_index(character.gameplay.abilities, command.ability);
    std::string preview = "None";
    if (ability != no_attack) preview = "Ability: " + character.gameplay.abilities[ability].name;
    else if (attack != no_attack) preview = "Attack: " + character.attacks[attack].name;
    if (!ImGui::BeginCombo("Destination", preview.c_str())) return;
    const auto set = [&](std::string_view attack_id, std::string_view ability_id) {
        command.target = no_command_target;
        command.destination = attack_id;
        command.ability = ability_id;
    };
    if (ImGui::Selectable("None", attack == no_attack && ability == no_attack)) set({}, {});
    ImGui::SeparatorText("Attacks");
    for (MoveIndex index = 0; index < character.attacks.size(); ++index) {
        const auto id = attack_id(character, index);
        const auto label = (index < action_names.size() ? std::string(id) + "  " : "") + character.attacks[index].name;
        ImGui::PushID(id.data(), id.data() + id.size());
        if (ImGui::Selectable(label.c_str(), ability == no_attack && attack == index)) set(id, {});
        ImGui::PopID();
    }
    if (!character.gameplay.abilities.empty()) {
        ImGui::SeparatorText("Movement abilities");
        for (const auto& item : character.gameplay.abilities) {
            ImGui::PushID(item.id.c_str());
            if (ImGui::Selectable(item.name.c_str(), command.ability == item.id)) set({}, item.id);
            ImGui::PopID();
        }
    }
    ImGui::EndCombo();
}

template<class Item>
bool choose_id(const char* label, const std::vector<Item>& items, std::string& id, const char* empty = "None") {
    const auto selected = std::ranges::find(items, id, &Item::id);
    bool changed = false;
    if (ImGui::BeginCombo(label, selected == items.end() ? empty : selected->name.c_str())) {
        if (ImGui::Selectable(empty, id.empty())) { id.clear(); changed = true; }
        for (const auto& item : items) {
            ImGui::PushID(item.id.c_str());
            if (ImGui::Selectable(item.name.c_str(), item.id == id)) { id = item.id; changed = true; }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

void resource_gate(const Character& character, ResourceGate& gate) {
    if (choose_id("Resource", character.gameplay.resources, gate.id) && gate.id.empty()) gate.cost = 0;
    const auto index = gameplay_index(character.gameplay.resources, gate.id);
    if (index != no_attack) {
        gate.cost = std::min(gate.cost, character.gameplay.resources[index].maximum);
        integer("Resource cost", gate.cost, 0, character.gameplay.resources[index].maximum);
    }
}

constexpr const char* attack_templates[]{"Custom", "Light normal", "Medium normal", "Heavy normal", "Special",
    "Super", "Grab", "Launcher", "Overhead", "Low", "Air attack", "Dash attack", "Counterattack", "Projectile"};

Attack template_attack(int selected) {
    if (selected >= 1 && selected <= 4) return starter_attack(selected - 1);
    Attack attack;
    switch (selected) {
    case 5: attack.damage = 180; attack.advanced.super_freeze = 25; break;
    case 6: attack.advanced.kind = AttackKind::Throw; attack.startup = 4; break;
    case 7: attack.advanced.launch = 11; break;
    case 8: attack.advanced.guard = GuardLevel::High; break;
    case 9: attack.advanced.guard = GuardLevel::Low; break;
    case 10: attack.required_context = AttackContext::Airborne; break;
    case 11: attack.required_context = AttackContext::Dash; attack.hitbox.x += 16; attack.recovery = 14; break;
    case 12: attack.advanced.counter_damage = 50; attack.advanced.counter_stun = 10; break;
    case 13: attack.advanced.kind = AttackKind::Projectile; break;
    default: break;
    }
    return attack;
}

void attack_frame_data(Attack& attack, unsigned tick_rate) {
    if (ImGui::BeginTable("Frame timings", 3, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextColumn();
        integer("Startup", attack.startup, 0, 600);
        ImGui::TableNextColumn();
        integer("Active", attack.active, 1, 600);
        ImGui::TableNextColumn();
        integer("Recovery", attack.recovery, 0, 600);
        ImGui::EndTable();
    }

    constexpr std::array colors{IM_COL32(70, 96, 142, 255), IM_COL32(173, 36, 59, 255), IM_COL32(47, 105, 86, 255)};
    constexpr std::array names{"Startup", "Active", "Recovery"};
    const std::array lengths{attack.startup, attack.active, attack.recovery};
    ImGui::Text("%d frames at %u Hz", attack.length(), tick_rate);
    const auto right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    for (std::size_t phase = 0; phase < lengths.size(); ++phase) {
        const auto label = std::string(names[phase]) + " " + std::to_string(lengths[phase]);
        const auto size = ImGui::GetTextLineHeight() * .65f;
        const auto& style = ImGui::GetStyle();
        if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + size + style.ItemInnerSpacing.x +
            ImGui::CalcTextSize(label.c_str()).x <= right) ImGui::SameLine();
        const auto at = ImGui::GetCursorScreenPos();
        const auto top = at.y + (ImGui::GetTextLineHeight() - size) * .5f;
        ImGui::GetWindowDrawList()->AddRectFilled({at.x, top}, {at.x + size, top + size}, colors[phase], 2);
        ImGui::Dummy({size, ImGui::GetTextLineHeight()});
        ImGui::SameLine(0, style.ItemInnerSpacing.x);
        ImGui::TextUnformatted(label.c_str());
    }
    if (attack.length() == 0) return;

    const auto cell = ImGui::CalcTextSize("1799").x + ImGui::GetStyle().FramePadding.x * 2;
    const auto gap = std::max(2.f, ImGui::GetStyle().ItemInnerSpacing.x * .5f);
    const auto stride = cell + gap;
    const auto height = ImGui::GetFrameHeight();
    const auto width = stride * attack.length() - gap;
    const auto scrollbar = width > ImGui::GetContentRegionAvail().x ? ImGui::GetStyle().ScrollbarSize : 0.f;
    ImGui::SetNextWindowContentSize({width, height});
    if (ImGui::BeginChild("Frame strip", {0, height + scrollbar}, ImGuiChildFlags_None,
        ImGuiWindowFlags_HorizontalScrollbar)) {
        const auto at = ImGui::GetCursorScreenPos();
        auto* draw = ImGui::GetWindowDrawList();
        const auto first = std::max(0, static_cast<int>((draw->GetClipRectMin().x - at.x) / stride));
        const auto last = std::min(attack.length(), static_cast<int>((draw->GetClipRectMax().x - at.x) / stride) + 1);
        const auto phase_at = [&](int frame) {
            return frame < attack.startup ? 0 : frame < attack.startup + attack.active ? 1 : 2;
        };
        for (int frame = first; frame < last; ++frame) {
            const auto number = std::to_string(frame);
            const auto x = at.x + frame * stride;
            draw->AddRectFilled({x, at.y}, {x + cell, at.y + height}, colors[phase_at(frame)], 3);
            const auto label = ImGui::CalcTextSize(number.c_str());
            draw->AddText({x + (cell - label.x) * .5f, at.y + (height - label.y) * .5f},
                IM_COL32_WHITE, number.c_str());
        }
        ImGui::Dummy({width, height});
        if (ImGui::IsItemHovered()) {
            const auto x = ImGui::GetMousePos().x - at.x;
            const auto frame = static_cast<int>(x / stride);
            if (frame >= 0 && frame < attack.length() && x - frame * stride < cell)
                studio_ui::tooltip("Frame %d | %s", frame, names[phase_at(frame)]);
        }
    }
    ImGui::EndChild();
}

InputLayout named_actions(const InputLayout& layout) {
    if (!layout.empty()) return layout;
    InputLayout defaults;
    for (const auto id : action_names) defaults.push_back({std::string(id), std::string(id)});
    return defaults;
}

void cancel_routes(const Character& character, Attack& attack) {
    if (!ImGui::CollapsingHeader("Cancel routes")) {
        return;
    }
    ImGui::TextWrapped("A route makes its destination available before recovery ends. Frames start at 0.");
    auto& routes = attack.cancels;
    if (routes.size() < max_cancel_routes && ImGui::Button("Add cancel route")) {
        routes.emplace_back();
        routes.back().id = new_object_id();
    }
    for (auto route = routes.begin(); route != routes.end();) {
        ImGui::PushID(route->id.c_str());
        ImGui::SeparatorText("Route");
        auto destination = route->destination.empty() ? std::string(action_names[route->target]) : route->destination;
        if (choose_attack("Destination attack", character, destination)) {
            route->destination = destination;
            route->ability.clear();
        }
        if (choose_id("Destination ability", character.gameplay.abilities, route->ability) && !route->ability.empty())
            route->destination.clear();
        choice("Requires", route->condition, cancel_condition_names);
        integer("First frame", route->first, 0, 1799);
        integer("Window (ticks)", route->ticks, 1, 1800);
        ImGui::InputText("Lua condition", &route->lua_condition);
        const bool remove = ImGui::Button("Remove route");
        ImGui::PopID();
        route = remove ? routes.erase(route) : std::next(route);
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
    case EventKind::CommandMatched: return actor + " matched " + event.marker + ".";
    case EventKind::AttackCanceled: return actor + " canceled " + event.marker +
        " at frame " + std::to_string(event.frame) + ".";
    case EventKind::ScriptFault: return actor + " script disabled. " + event.marker;
    default: return {};
    }
}
}

void CombatEditor::reset() {
    view_.clear_assets();
    invalidate_match();
    attack_ = command_ = stage_edit_ = stage_play_ = 0;
    players_ = {{{{0, 1, 2}}, {{1, 0, 2}}}};
    background_source_.clear();
    foreground_source_.clear();
    audio_source_.clear();
    destination_.clear();
    export_status_.clear();
    diagnostic_.clear();
    event_.clear();
    command_event_.clear();
    cancel_event_.clear();
    script_character_.clear();
    script_diagnostic_.clear();
    matrix_state_.clear();
    gameplay_selection_ = {};
    pause_ = false;
    camera_preview_ = false;
    animation_request_.reset();
    cancel_command_recording();
}

void CombatEditor::attacks(Character& character, unsigned tick_rate) {
    ImGui::TextUnformatted(character.name.c_str());
    if (ImGui::Button("Fill unassigned slots with starter attacks")) {
        for (std::size_t i = 0; i < action_names.size(); ++i) {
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
    attack_ = std::min(attack_, character.attacks.size() - 1);
    auto active_id = std::string(attack_id(character, static_cast<MoveIndex>(attack_)));
    if (choose_attack("Attack", character, active_id)) attack_ = attack_index(character, active_id);
    if (ImGui::Button("New attack")) {
        new_attack_name_ = "Attack " + std::to_string(character.attacks.size() + 1);
        attack_template_ = 0;
        ImGui::OpenPopup("Create Attack");
    }
    if (ImGui::BeginPopupModal("Create Attack", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::Combo("Template", &attack_template_, attack_templates, std::size(attack_templates)))
            new_attack_name_ = attack_templates[attack_template_];
        ImGui::InputText("Attack name", &new_attack_name_);
        ImGui::BeginDisabled(new_attack_name_.empty() || new_attack_name_.size() > 100);
        if (studio_ui::action("Create attack")) {
            auto attack = template_attack(attack_template_);
            attack.id = new_object_id();
            attack.name = new_attack_name_;
            attack.enabled = true;
            character.attacks.push_back(std::move(attack));
            attack_ = character.attacks.size() - 1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Duplicate attack")) {
        auto attack = character.attacks[attack_];
        attack.id = new_object_id();
        if (attack.name.size() <= 95) attack.name += " copy";
        character.attacks.push_back(std::move(attack));
        attack_ = character.attacks.size() - 1;
    }
    const bool template_slot = attack_ < action_names.size();
    const auto* remove_label = template_slot ? "Clear attack slot" : "Delete attack";
    ImGui::SameLine();
    if (ImGui::Button(remove_label)) ImGui::OpenPopup("Remove Attack");
    if (ImGui::BeginPopupModal("Remove Attack", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("%s %s?", remove_label, character.attacks[attack_].name.c_str());
        ImGui::TextUnformatted("Command assignments and incoming cancel routes to this attack will be cleared.");
        if (ImGui::Button(remove_label)) {
            const auto removed_id = std::string(attack_id(character, static_cast<MoveIndex>(attack_)));
            for (auto& command : character.commands) {
                if (command.destination == removed_id || (command.ability.empty() && command_attack(command) == removed_id)) {
                    command.target = no_command_target;
                    command.destination.clear();
                }
            }
            for (auto& move : character.attacks) {
                for (auto& route : move.cancels)
                    if (!route.ability.empty() && route.destination == removed_id) route.destination.clear();
                std::erase_if(move.cancels, [&](const CancelRoute& route) {
                    return route.ability.empty() && (route.destination.empty() ?
                        route.target == attack_ : route.destination == removed_id);
                });
            }
            if (template_slot) character.attacks[attack_] = Attack{};
            else {
                character.attacks.erase(character.attacks.begin() + attack_);
                attack_ = std::min(attack_, character.attacks.size() - 1);
            }
            invalidate_match();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    auto& order = character.attack_priority;
    const auto selected = std::find(order.begin(), order.end(), static_cast<int>(attack_));
    ImGui::BeginDisabled(selected == order.end() || selected == order.begin());
    if (ImGui::Button("Raise selected action priority")) {
        std::iter_swap(selected, selected - 1);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(selected == order.end() || selected == order.end() - 1);
    if (ImGui::Button("Lower selected action priority")) {
        std::iter_swap(selected, selected + 1);
    }
    ImGui::EndDisabled();

    auto& attack = character.attacks[attack_];
    const auto id = std::string(attack_id(character, static_cast<MoveIndex>(attack_)));
    if (ImGui::SmallButton("Copy attack ID")) ImGui::SetClipboardText(id.c_str());
    ImGui::Checkbox("Enabled", &attack.enabled);
    ImGui::InputText("Attack name", &attack.name);
    ImGui::Checkbox("Show advanced properties", &advanced_attack_view_);
    choice("Required attack context", attack.required_context, attack_context_names);
    if (advanced_attack_view_) {
        choose_id("Moveset", character.gameplay.movesets, attack.moveset, "Any moveset");
        resource_gate(character, attack.resource);
        ImGui::Checkbox("Allow Lua to request in air", &attack.airborne_script);
        choose_id("Required state", character.gameplay.states, attack.required_state, "Any state");
        integer("Minimum combo hits", attack.minimum_combo, 0, 65535);
        integer("Maximum combo hits (0 for any)", attack.maximum_combo, 0, 65535);
        ImGui::InputText("Lua attack condition", &attack.lua_condition);
    }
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
    choose_id("Custom animation", character.custom_animations, attack.animation, "Use motion slot");
    if (ImGui::SmallButton("Open animation editor")) animation_request_ = AnimationRequest{attack.clip, attack.animation};
    const auto clip = gameplay_index(character.custom_animations, attack.animation);
    const auto& animation = clip == no_attack ? character.animations[static_cast<std::size_t>(attack.clip)] :
        character.custom_animations[clip].clip;
    if (attack.enabled && animation.frames.empty())
        ImGui::TextWrapped("This attack has an empty animation. Assign a clip or add frames in Animation.");
    ImGui::SeparatorText("Frame data");
    attack_frame_data(attack, tick_rate);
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
        ImGui::TextWrapped("Draw %s boxes in Animation for this attack's animation.", category);
    } else {
        int box[] = {attack.hitbox.x, attack.hitbox.y, attack.hitbox.width, attack.hitbox.height};
        if (ImGui::InputInt4("Hitbox X / Y / W / H", box)) {
            attack.hitbox = {std::clamp(box[0], -4096, 4096), std::clamp(box[1], -4096, 4096),
                std::clamp(box[2], 1, 4096), std::clamp(box[3], 1, 4096)};
        }
    }
    if (advanced_attack_view_) {
        advanced_attack(attack.advanced);
        cancel_routes(character, attack);
        if (!attack.cancels.empty() && ImGui::TreeNode("Cancel destinations")) {
            std::optional<std::size_t> destination_to_open;
            for (const auto& route : attack.cancels) {
                if (!route.ability.empty()) {
                    const auto ability = gameplay_index(character.gameplay.abilities, route.ability);
                    if (ability != no_attack) ImGui::BulletText("%s to %s (%d–%d t)", attack.name.c_str(),
                        character.gameplay.abilities[ability].name.c_str(), route.first, route.first + route.ticks - 1);
                    continue;
                }
                const auto to = route.destination.empty() ? static_cast<MoveIndex>(route.target) :
                    attack_index(character, route.destination);
                if (to >= character.attacks.size()) continue;
                const auto label = attack.name + " to " + character.attacks[to].name + " (" + std::to_string(route.first) +
                    "–" + std::to_string(route.first + route.ticks - 1) + " t)";
                ImGui::PushID(route.id.c_str());
                if (ImGui::Selectable(label.c_str())) destination_to_open = to;
                ImGui::PopID();
            }
            if (destination_to_open) attack_ = *destination_to_open;
            ImGui::TreePop();
        }
    }
}

bool CombatEditor::commands(Character& character, const InputLayout& layout, LocalInput& input) {
    ImGui::TextUnformatted(character.name.c_str());
    ImGui::Checkbox("Allow direct L / M / H / S attacks", &character.button_fallback);
    integer("Damage drop per combo hit (%)", character.combo_decay, 0, 100);
    integer("Minimum combo damage (%)", character.combo_minimum, 1, 100);
    ImGui::SeparatorText("Commands");
    auto& commands = character.commands;
    if (commands.size() < max_project_commands && ImGui::Button("Add command")) {
        commands.emplace_back();
        commands.back().id = new_object_id();
        commands.back().name = "Command " + std::to_string(commands.size());
        commands.back().actions = {layout.empty() ? "L" : layout.front().id};
        commands.back().target = no_command_target;
        command_ = commands.size() - 1;
    }
    if (commands.empty()) {
        return false;
    }
    select_item("Command", commands, command_);
    ImGui::SameLine();
    if (ImGui::Button("Remove command")) {
        commands.erase(commands.begin() + command_);
        return false;
    }
    auto& command = commands[command_];
    if (capture_ && (capture_->character_id != character.id || capture_->command_id != command.id)) capture_.reset();
    ImGui::PushID(command.id.c_str());
    ImGui::InputText("Name", &command.name);
    if (!capture_ && ImGui::Button("Record input")) {
        input.configure(layout);
        input.clear();
        capture_ = CommandCapture{character.id, command.id};
        ImGui::OpenPopup("Record Command");
    }
    if (ImGui::BeginPopupModal("Record Command", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (!capture_) {
            ImGui::CloseCurrentPopup();
        } else {
            auto& capture = *capture_;
            const auto frame = input.take()[0];
            const auto direction = numpad_direction(frame, true, {});
            if (direction != capture.last_direction && (!capture.motion.empty() || direction != 5) &&
                capture.motion.size() < max_motion_steps)
                capture.motion.push_back(direction);
            capture.last_direction = direction;
            const auto actions = named_actions(layout);
            if (std::ranges::any_of(actions, [&](const auto& action) {
                    return (frame.bits & ~capture.previous & bit(*find_action(layout, action.id))) != 0;
                })) {
                capture.actions.clear();
                for (const auto& action : actions)
                    if (frame.has(*find_action(layout, action.id))) capture.actions.push_back(action.id);
            }
            capture.previous = frame.bits;
            ImGui::TextWrapped("Use Player 1 controls. The recorder assumes your character faces right.");
            std::string motion;
            for (const auto step : capture.motion) motion += static_cast<char>('0' + step);
            ImGui::Text("Directions: %s", motion.empty() ? "None" : motion.c_str());
            std::string chord;
            for (const auto& id : capture.actions) {
                if (!chord.empty()) chord += " + ";
                const auto found = std::ranges::find(actions, id, &InputAction::id);
                chord += found->name;
            }
            ImGui::Text("Actions: %s", chord.empty() ? "None" : chord.c_str());
            ImGui::BeginDisabled(capture.motion.empty() && capture.actions.empty());
            if (studio_ui::action("Use recorded input")) {
                while (!capture.motion.empty() && capture.motion.back() == 5) capture.motion.pop_back();
                command.motion = capture.motion;
                if (!capture.actions.empty()) command.actions = capture.actions;
                capture_.reset();
                input.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel recording") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                capture_.reset();
                input.clear();
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    if (ImGui::TreeNodeEx("Input actions", ImGuiTreeNodeFlags_DefaultOpen)) {
        const auto toggle = [&](std::string_view id, const char* label) {
            const auto found = std::ranges::find(command.actions, id);
            bool checked = command.actions.empty() ? id == action_names[command.button] : found != command.actions.end();
            if (ImGui::Checkbox(label, &checked)) {
                if (command.actions.empty() && find_action(layout, action_names[command.button]))
                    command.actions.emplace_back(action_names[command.button]);
                if (checked) command.actions.emplace_back(id);
                else if (command.actions.size() > 1) std::erase(command.actions, std::string(id));
            }
        };
        if (layout.empty()) {
            for (const auto id : action_names) toggle(id, id.data());
        } else {
            for (const auto& action : layout) {
                ImGui::PushID(action.id.c_str());
                toggle(action.id, action.name.c_str());
                ImGui::PopID();
            }
        }
        ImGui::TreePop();
    }
    choose_command_destination(character, command);
    if (command.ability.empty()) {
        const auto target = attack_index(character, command_attack(command));
        if (target != no_attack && ImGui::SmallButton("Open destination attack")) {
            attack_ = target;
            open_attack_editor_ = true;
        }
    }
    choice("Context", command.context, attack_context_names);
    ImGui::InputText("Required state", &command.required_state);
    choose_id("Authored state", character.gameplay.states, command.required_state, "Any authored state");
    choose_id("Required ability", character.gameplay.abilities, command.required_ability, "Any ability");
    integer("Buffer (ticks)", command.buffer_ticks, 1, 120);
    integer("Chord tolerance (ticks)", command.chord_ticks, 0, InputState::history_size - 2);
    if (ImGui::TreeNode("Ordered action inputs")) {
        const auto actions = named_actions(layout);
        for (auto step = command.sequence.begin(); step != command.sequence.end();) {
            ImGui::PushID(static_cast<int>(step - command.sequence.begin()));
            if (choose_id("Action", actions, *step) && step->empty()) *step = actions.front().id;
            ImGui::SameLine();
            const bool remove = ImGui::SmallButton("Remove");
            ImGui::PopID();
            step = remove ? command.sequence.erase(step) : std::next(step);
        }
        if (command.sequence.size() < max_motion_steps && ImGui::Button("Add action step"))
            command.sequence.push_back(actions.front().id);
        integer("Sequence window", command.sequence_ticks, 1, InputState::history_size - 2);
        ImGui::TreePop();
    }
    ImGui::Checkbox("Permissive cardinal directions", &command.permissive);
    ImGui::InputText("Lua command condition", &command.lua_condition);
    integer("Priority (lowest wins)", command.priority, -1000, 1000);
    if (const auto conflict = std::ranges::find_if(commands, [&](const Command& candidate) {
        if (&candidate == &command || candidate.priority != command.priority || candidate.context != command.context ||
            candidate.motion != command.motion || candidate.charge_direction != command.charge_direction ||
            candidate.sequence != command.sequence || candidate.required_state != command.required_state ||
            candidate.required_ability != command.required_ability || (candidate.actions.empty() != command.actions.empty()))
            return false;
        return candidate.actions.empty() ? candidate.button == command.button :
            std::ranges::is_permutation(candidate.actions, command.actions);
    }); conflict != commands.end()) {
        ImGui::TextWrapped("Overlapping command at the same priority: %s", conflict->name.c_str());
    }
    if (ImGui::TreeNodeEx("Direction keypad", ImGuiTreeNodeFlags_DefaultOpen)) {
        constexpr std::array keys{7, 8, 9, 4, 5, 6, 1, 2, 3};
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (i % 3) ImGui::SameLine();
            ImGui::BeginDisabled(command.motion.size() >= max_motion_steps);
            if (ImGui::Button(std::to_string(keys[i]).c_str(), {42, 0}))
                command.motion.push_back(static_cast<std::uint8_t>(keys[i]));
            studio_ui::tooltip("%s", directions[keys[i]].data());
            ImGui::EndDisabled();
        }
        if (!command.motion.empty()) {
            std::string preview;
            for (const auto step : command.motion) preview += static_cast<char>('0' + step);
            ImGui::TextUnformatted(preview.c_str());
            ImGui::SameLine();
            if (ImGui::Button("Clear directions")) command.motion.clear();
        }
        ImGui::TreePop();
    }
    ImGui::TextWrapped("Directions are relative to facing. Commands with equal priority use list order.");
    if (ImGui::Button("236")) {
        command.motion = {2, 3, 6};
        command.charge_direction = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button("623")) {
        command.motion = {6, 2, 3};
        command.charge_direction = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button("[4]6")) {
        command.motion = {6};
        command.charge_direction = 4;
    }
    ImGui::SameLine();
    if (ImGui::Button("[2]8")) {
        command.motion = {8};
        command.charge_direction = 2;
    }
    for (std::size_t i = 0; i < command.motion.size();) {
        ImGui::PushID(static_cast<int>(i));
        auto& step = command.motion[i];
        auto index = static_cast<std::uint8_t>(step - 1);
        if (choice(("Step " + std::to_string(i + 1)).c_str(), index, motion_directions)) {
            step = index + 1;
        }
        ImGui::SameLine();
        const bool remove = ImGui::Button("Remove");
        ImGui::PopID();
        if (remove) {
            command.motion.erase(command.motion.begin() + i);
        } else {
            ++i;
        }
    }
    if (command.motion.size() < max_motion_steps && ImGui::Button("Add motion step")) {
        command.motion.push_back(6);
    }
    if (!command.motion.empty()) {
        integer("Motion window (ticks)", command.motion_ticks, 1, 60);
        integer("Trailing neutral (ticks)", command.end_grace, 0, 12);
    }
    auto charge = static_cast<std::uint8_t>(command.charge_direction > 5 ?
        command.charge_direction - 1 : command.charge_direction);
    if (choice("Charge direction", charge, charge_directions)) {
        command.charge_direction = charge >= 5 ? charge + 1 : charge;
    }
    if (command.charge_direction != 0) {
        integer("Charge hold (ticks)", command.charge_ticks, 1, 180);
    }
    ImGui::PopID();
    return capture_.has_value();
}

void CombatEditor::matrix(Character& character, const InputLayout& layout) {
    choice("Context", matrix_context_, attack_context_names);
    choose_id("Character state", character.gameplay.states, matrix_state_, "Any state");
    const auto actions = named_actions(layout);
    if (!ImGui::BeginTable("Assignments", static_cast<int>(actions.size()) + 1,
        ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollX | ImGuiTableFlags_SizingFixedFit)) return;
    ImGui::TableSetupColumn("Direction");
    for (const auto& action : actions) ImGui::TableSetupColumn(action.name.c_str());
    ImGui::TableHeadersRow();
    for (std::uint8_t direction = 1; direction <= 9; ++direction) {
        ImGui::PushID(direction);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(directions[direction].data());
        for (const auto& action : actions) {
            if (!ImGui::TableNextColumn()) continue;
            ImGui::PushID(action.id.c_str());
            const auto found = std::ranges::find_if(character.commands, [&](const Command& command) {
                return command.context == matrix_context_ && command.motion.size() == 1 &&
                    command.motion[0] == direction && command.actions.size() == 1 &&
                    command.actions.front() == action.id && command.required_state == matrix_state_ &&
                    command.ability.empty() && command.required_ability.empty() && !command_attack(command).empty();
            });
            auto destination = found == character.commands.end() ? std::string{} : std::string(command_attack(*found));
            ImGui::SetNextItemWidth(125);
            bool assign = choose_attack("##Assignment", character, destination);
            if (found == character.commands.end() && character.commands.size() < max_project_commands &&
                ImGui::SmallButton("Create attack")) {
                auto& attack = character.attacks.emplace_back();
                attack.id = new_object_id();
                attack.name = std::to_string(direction) + " " + action.name;
                attack.enabled = true;
                destination = attack.id;
                attack_ = character.attacks.size() - 1;
                open_attack_editor_ = true;
                assign = true;
            }
            if (assign) {
                if (found != character.commands.end()) {
                    found->destination = destination;
                } else if (character.commands.size() < max_project_commands) {
                    Command command;
                    command.id = new_object_id();
                    command.name = std::to_string(direction) + " " + action.name;
                    command.actions = {action.id};
                    command.destination = destination;
                    command.target = no_command_target;
                    command.motion = {direction};
                    command.end_grace = 0;
                    command.context = matrix_context_;
                    command.required_state = matrix_state_;
                    character.commands.push_back(std::move(command));
                }
            } else if (found != character.commands.end()) {
                if (ImGui::SmallButton("Edit attack")) {
                    const auto index = attack_index(character, destination);
                    if (index != no_attack) {
                        attack_ = index;
                        open_attack_editor_ = true;
                    }
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Remove")) character.commands.erase(found);
            }
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
}

bool CombatEditor::take_attack_editor_request() { return std::exchange(open_attack_editor_, false); }

std::optional<CombatEditor::AnimationRequest> CombatEditor::take_animation_request() {
    return std::exchange(animation_request_, std::nullopt);
}

void CombatEditor::gameplay(Character& character, const InputLayout& layout) {
    auto& data = character.gameplay;
    const auto delete_definition = [&](const char* label, auto& definitions, std::size_t index, const char* reference) {
        if (ImGui::Button(label)) ImGui::OpenPopup(label);
        if (ImGui::BeginPopupModal(label, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Delete %s?", definitions[index].name.c_str());
            if (reference) ImGui::TextWrapped("%s", reference);
            ImGui::PushID("Confirm deletion");
            ImGui::BeginDisabled(reference != nullptr);
            if (ImGui::Button(label)) {
                definitions.erase(definitions.begin() + index);
                invalidate_match();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::PopID();
            ImGui::EndPopup();
        }
    };
    ImGui::Checkbox("Default walk", &data.walk);
    ImGui::SameLine();
    ImGui::Checkbox("Default jump", &data.jump);
    ImGui::SameLine();
    ImGui::Checkbox("Default crouch", &data.crouch);
    choose_id("Initial state", data.states, data.initial_state);
    ImGui::InputText("Intro cue", &data.intro_cue);
    ImGui::InputText("Outro cue", &data.outro_cue);
    if (ImGui::CollapsingHeader("Movement abilities", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (data.abilities.size() < 128 && ImGui::Button("Add movement ability")) {
            data.abilities.emplace_back().id = new_object_id();
            gameplay_selection_[0] = data.abilities.size() - 1;
        }
        if (!data.abilities.empty()) {
            select_item("Ability", data.abilities, gameplay_selection_[0]);
            auto& ability = data.abilities[gameplay_selection_[0]];
            ImGui::InputText("Ability name", &ability.name);
            if (ImGui::SmallButton("Copy ability ID")) ImGui::SetClipboardText(ability.id.c_str());
            if (choice("Movement type", ability.kind, ability_kind_names)) {
                ability.vertical = 0;
                ability.gravity = 100;
                ability.speed = 8;
                ability.context = AttackContext::Grounded;
                switch (ability.kind) {
                case AbilityKind::AirDash:
                case AbilityKind::AirBackdash: ability.gravity = 0; ability.context = AttackContext::Airborne; break;
                case AbilityKind::Jump: ability.vertical = 11; ability.speed = 0; ability.context = AttackContext::Airborne; break;
                case AbilityKind::SuperJump: ability.vertical = 20; ability.speed = 0; break;
                case AbilityKind::FastFall: ability.vertical = -16; ability.speed = 0; ability.context = AttackContext::Airborne; break;
                case AbilityKind::Flight: ability.vertical = 4; ability.gravity = 0; break;
                case AbilityKind::Teleport: ability.distance = 64; break;
                case AbilityKind::WallJump: ability.vertical = 12; ability.context = AttackContext::Wall; break;
                case AbilityKind::Crouch: ability.speed = 0; break;
                case AbilityKind::CrouchWalk: ability.speed = 2; break;
                case AbilityKind::AirRecovery: ability.vertical = 6; ability.context = AttackContext::Airborne; break;
                default: break;
                }
            }
            ImGui::Checkbox("Enabled", &ability.enabled);
            ImGui::Checkbox("Allow attacks to interrupt", &ability.allow_attacks);
            if (ability.allow_attacks) {
                integer("Attack window start", ability.attack_start, 0, 1799);
                integer("Attack window length", ability.attack_ticks, 1, 1800);
            }
            ImGui::Checkbox("Preserve momentum", &ability.preserve_momentum);
            choice("Eligibility", ability.context, attack_context_names);
            choose_id("Required state", data.states, ability.required_state, "Any state");
            choice("Animation", ability.clip, motion_names);
            choose_id("Custom animation", character.custom_animations, ability.animation, "Use motion slot");
            integer("Speed", ability.speed, 0, 64);
            integer("Vertical speed / jump", ability.vertical, -64, 64);
            integer("Acceleration", ability.acceleration, 0, 64);
            integer("Deceleration", ability.deceleration, 0, 64);
            integer("Distance (0 for duration only)", ability.distance, 0, 4096);
            integer("Startup", ability.startup, 0, 600);
            integer("Duration", ability.duration, 1, 600);
            integer("Recovery", ability.recovery, 0, 600);
            integer("Cooldown", ability.cooldown, 0, 1800);
            integer("Uses (0 for unrestricted)", ability.uses, 0, 600);
            integer("Gravity (%)", ability.gravity, 0, 400);
            integer("Invulnerability start", ability.invulnerable_start, 0, 1800);
            integer("Invulnerability length", ability.invulnerable_ticks, 0, 1800);
            resource_gate(character, ability.resource);
            ImGui::InputText("Lua movement condition", &ability.lua_condition);
            ImGui::TextWrapped("Assign an input to this ability in Commands. Test it in Local Match.");
            const bool assigned = std::ranges::any_of(character.commands, [&](const Command& command) {
                return command.ability == ability.id || command.required_ability == ability.id;
            }) || std::ranges::any_of(character.attacks, [&](const Attack& attack) {
                return std::ranges::any_of(attack.cancels, [&](const CancelRoute& route) { return route.ability == ability.id; });
            });
            delete_definition("Delete ability", data.abilities, gameplay_selection_[0],
                assigned ? "Clear this ability from commands and cancel routes first." : nullptr);
        }
    }
    if (ImGui::CollapsingHeader("Resources")) {
        if (data.resources.size() < 32 && ImGui::Button("Add resource")) {
            data.resources.emplace_back().id = new_object_id();
            gameplay_selection_[1] = data.resources.size() - 1;
        }
        if (!data.resources.empty()) {
            select_item("Resource", data.resources, gameplay_selection_[1]);
            auto& resource = data.resources[gameplay_selection_[1]];
            ImGui::InputText("Resource name", &resource.name);
            if (ImGui::SmallButton("Copy resource ID")) ImGui::SetClipboardText(resource.id.c_str());
            integer("Capacity", resource.maximum, 1, 10000);
            resource.initial = std::min(resource.initial, resource.maximum);
            resource.on_hit = std::min(resource.on_hit, resource.maximum);
            integer("Initial value", resource.initial, 0, resource.maximum);
            integer("Gain on hit", resource.on_hit, 0, resource.maximum);
            ImGui::Checkbox("Show gauge in match", &resource.gauge);
            const auto used = [&](const auto& entry) { return entry.resource.id == resource.id; };
            const bool assigned = std::ranges::any_of(character.attacks, used) ||
                std::ranges::any_of(data.abilities, used) || std::ranges::any_of(data.transitions, used);
            delete_definition("Delete resource", data.resources, gameplay_selection_[1],
                assigned ? "Clear this resource from attacks, abilities, and transitions first." : nullptr);
        }
    }
    if (ImGui::CollapsingHeader("States and transformations")) {
        if (data.movesets.size() < 128 && ImGui::Button("Add moveset")) {
            data.movesets.emplace_back().id = new_object_id();
            gameplay_selection_[2] = data.movesets.size() - 1;
        }
        if (!data.movesets.empty()) {
            select_item("Moveset", data.movesets, gameplay_selection_[2]);
            auto& moveset = data.movesets[gameplay_selection_[2]];
            ImGui::InputText("Moveset name", &moveset.name);
            const auto used = [&](const auto& entry) { return entry.moveset == moveset.id; };
            const bool assigned = std::ranges::any_of(data.states, used) || std::ranges::any_of(character.attacks, used);
            delete_definition("Delete moveset", data.movesets, gameplay_selection_[2],
                assigned ? "Clear this moveset from states and attacks first." : nullptr);
        }
        if (data.states.size() < 128 && ImGui::Button("Add state")) {
            data.states.emplace_back().id = new_object_id();
            gameplay_selection_[3] = data.states.size() - 1;
        }
        if (!data.states.empty()) {
            select_item("State", data.states, gameplay_selection_[3]);
            auto& state = data.states[gameplay_selection_[3]];
            ImGui::InputText("State name", &state.name);
            if (ImGui::SmallButton("Copy state ID")) ImGui::SetClipboardText(state.id.c_str());
            choose_id("Active moveset", data.movesets, state.moveset);
            if (data.transitions.size() < 256 && ImGui::Button("Add transition")) {
                auto& rule = data.transitions.emplace_back();
                rule.id = new_object_id();
                rule.to = state.id;
            }
            const auto actions = named_actions(layout);
            for (auto rule = data.transitions.begin(); rule != data.transitions.end();) {
                ImGui::PushID(rule->id.c_str());
                ImGui::SeparatorText("Transition");
                choose_id("From", data.states, rule->from, "Any state");
                if (choose_id("To", data.states, rule->to) && rule->to.empty()) rule->to = state.id;
                choose_id("Activation action", actions, rule->action, "Automatic");
                choice("Context", rule->context, attack_context_names);
                integer("Maximum health", rule->maximum_health, 0, 10000);
                integer("Minimum state age", rule->minimum_age, 0, 60000);
                integer("Priority", rule->priority, -1000, 1000);
                resource_gate(character, rule->resource);
                ImGui::InputText("Lua transition condition", &rule->lua_condition);
                const bool remove = ImGui::Button("Remove transition");
                ImGui::PopID();
                rule = remove ? data.transitions.erase(rule) : std::next(rule);
            }
            const auto used = [&](const auto& entry) { return entry.required_state == state.id; };
            const bool assigned = data.initial_state == state.id || std::ranges::any_of(data.transitions,
                [&](const StateTransition& rule) { return rule.from == state.id || rule.to == state.id; }) ||
                std::ranges::any_of(character.commands, used) || std::ranges::any_of(character.attacks, used) ||
                std::ranges::any_of(data.abilities, used);
            delete_definition("Delete state", data.states, gameplay_selection_[3],
                assigned ? "Clear references to this state from the initial state, transitions, commands, attacks, and abilities first." :
                nullptr);
        }
    }
}

void CombatEditor::scripts(Character& character) {
    if (script_character_ != character.id) {
        script_character_ = character.id;
        script_diagnostic_.clear();
        script_search_.clear();
    }
    auto& script = character.script;
    ImGui::TextUnformatted(character.name.c_str());
    ImGui::Text("Lua gameplay API %d", script_api_version);
    if (!scripting_available()) {
        ImGui::TextWrapped("This build can edit and save script source. Playtesting scripts requires a Lua-enabled build.");
    }
    ImGui::Checkbox("Enable character script", &script.enabled);
    ImGui::Checkbox("Allow attack requests", &script.attacks);
    ImGui::Checkbox("Allow cinematic conditions, cues and callbacks", &script.cinematics);
    ImGui::Checkbox("Allow custom gameplay conditions and effects", &script.gameplay);
    ImGui::SeparatorText("Lua source");
    constexpr const char* templates[]{"Tick callback", "Attack condition", "Resource-gated move", "Transformation",
        "Movement ability", "State transition", "Cancel condition"};
    ImGui::SetNextItemWidth(190);
    ImGui::Combo("Template", &script_template_, templates, std::size(templates));
    const auto apply_template = [&] {
        const auto first_id = [](const auto& items, const char* fallback) {
            return items.empty() ? std::string(fallback) : items.front().id;
        };
        const auto state = first_id(character.gameplay.states, "state_id");
        const auto ability = first_id(character.gameplay.abilities, "ability_id");
        const auto resource = first_id(character.gameplay.resources, "resource_id");
        switch (script_template_) {
        case 0:
            script.source = "if ff.event == \"tick\" and ff.pressed(\"S\") then\n"
                "    ff.set(\"focus\", ff.get(\"focus\") + 1)\n    ff.transition(\"focused\")\nend\n";
            break;
        case 1:
            script.source = "if ff.event == \"condition\" and ff.condition == \"attack_ready\" then\n"
                "    return ff.health > 300\nend\n";
            break;
        case 2:
            script.source = "if ff.event == \"condition\" and ff.condition == \"has_resource\" then\n"
                "    return ff.resource(\"" + resource + "\") >= 10\nend\n";
            break;
        case 3:
        case 5:
            script.source = "if ff.event == \"tick\" and ff.pressed(\"S\") then\n"
                "    ff.change_state(\"" + state + "\")\nend\n";
            break;
        case 4:
            script.source = "if ff.event == \"tick\" and ff.pressed(\"S\") then\n"
                "    ff.move(\"" + ability + "\")\nend\n";
            break;
        case 6:
            script.source = "if ff.event == \"condition\" and ff.condition == \"allow_cancel\" then\n"
                "    return ff.held(\"S\")\nend\n";
            break;
        }
        script_diagnostic_.clear();
    };
    ImGui::SameLine();
    if (ImGui::Button("Use template")) {
        if (script.source.empty()) apply_template();
        else ImGui::OpenPopup("Replace Lua source");
    }
    if (ImGui::BeginPopupModal("Replace Lua source", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Replace this character's code with the selected template?");
        if (studio_ui::action("Replace source")) {
            apply_template();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::InputTextWithHint("##Lua search", "Find text in script", &script_search_);
    if (!script_search_.empty()) {
        std::string lines;
        for (std::size_t offset = 0, line = 1; offset < script.source.size(); ++line) {
            const auto delimiter = script.source.find('\n', offset);
            const auto row = std::string_view(script.source).substr(offset, delimiter - offset);
            if (row.find(script_search_) != row.npos) {
                if (!lines.empty()) lines += ", ";
                lines += std::to_string(line);
                if (lines.size() > 200) { lines += " …"; break; }
            }
            if (delimiter == script.source.npos) break;
            offset = delimiter + 1;
        }
        ImGui::TextWrapped("%s", lines.empty() ? "No matching lines." : ("Matching lines: " + lines).c_str());
    }
    ImGui::Checkbox("Auto-indent", &auto_indent_);
    std::array<char, max_script_source + 1> source{};
    std::ranges::copy(script.source, source.begin());
    studio_ui::push_code_font();
    const auto indent = [](ImGuiInputTextCallbackData* edit) {
        if (!(ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) ||
            edit->CursorPos < 2 || edit->Buf[edit->CursorPos - 1] != '\n') return 0;
        const auto text = std::string_view(edit->Buf, edit->CursorPos - 1);
        const auto previous_end = text.find_last_of('\n');
        const auto previous_start = previous_end == text.npos ? 0 : previous_end + 1;
        const auto line = text.substr(previous_start);
        const auto count = line.find_first_not_of(" \t");
        std::string indentation(line.substr(0, count));
        if (line.ends_with(" then") || line.ends_with(" do")) indentation += "    ";
        if (!indentation.empty()) edit->InsertChars(edit->CursorPos, indentation.c_str());
        return 0;
    };
    const auto flags = ImGuiInputTextFlags_AllowTabInput | (auto_indent_ ? ImGuiInputTextFlags_CallbackEdit : 0);
    if (ImGui::InputTextMultiline("##Lua source", source.data(), source.size(),
            {-1, ImGui::GetTextLineHeight() * 12}, flags, indent)) {
        script.source = source.data();
        script_diagnostic_.clear();
    }
    ImGui::PopFont();
    if (ImGui::Button("Validate source")) {
        script_diagnostic_ = validate_script(script.source);
        script_error_ = !script_diagnostic_.empty();
        if (script_diagnostic_.empty()) {
            script_diagnostic_ = "Source compiled. Restart Local Match to test the script.";
        }
    }
    if (!script_diagnostic_.empty()) {
        if (script_error_) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
        ImGui::TextWrapped("%s", script_diagnostic_.c_str());
        if (script_error_) ImGui::PopStyleColor();
    }
}

void CombatEditor::audio_asset(const char* label, std::string& asset, const std::filesystem::path& manifest) {
    ImGui::PushID(label);
    ImGui::Text("%s: %s", label, asset.empty() ? "(none)" : asset.c_str());
    if (ImGui::Button("Import WAV") && !audio_source_.empty()) {
        try {
            const auto source = path_from_utf8(audio_source_);
            if (std::filesystem::file_size(source) > 64 * 1024 * 1024)
                throw std::runtime_error("Choose a WAV of at most 64 MiB.");
            SDL_AudioSpec format{};
            std::uint8_t* sample = nullptr;
            std::uint32_t length = 0;
            if (!SDL_LoadWAV(audio_source_.c_str(), &format, &sample, &length))
                throw std::runtime_error(SDL_GetError());
            SDL_free(sample);
            if (!length) throw std::runtime_error("Choose a WAV with audio samples.");
            asset = import_sound(manifest, source);
            diagnostic_.clear();
        } catch (const std::exception& failure) {
            diagnostic_ = failure.what();
        }
    }
    if (!asset.empty()) {
        ImGui::SameLine();
        if (ImGui::Button("Clear")) asset.clear();
    }
    ImGui::PopID();
}

void CombatEditor::settings(Project& project, const std::filesystem::path& manifest, SettingsView view) {
    auto& game = project.game;
    auto& display = game.display;
    if (view == SettingsView::Project && ImGui::CollapsingHeader("Display", ImGuiTreeNodeFlags_DefaultOpen)) {
        constexpr std::array presets{std::array{320, 180}, std::array{640, 360}, std::array{960, 540}, std::array{1920, 1080}};
        if (ImGui::BeginCombo("Internal resolution presets", "Choose a resolution")) {
            for (const auto& size : presets) {
                const auto label = std::to_string(size[0]) + " x " + std::to_string(size[1]);
                if (ImGui::Selectable(label.c_str(), display.render_width == size[0] && display.render_height == size[1])) {
                    display.render_width = size[0];
                    display.render_height = size[1];
                }
            }
            ImGui::EndCombo();
        }
        integer("Internal width", display.render_width, 160, 4096);
        integer("Internal height", display.render_height, 90, 4096);
        integer("Startup window width", display.window_width, 160, 4096);
        integer("Startup window height", display.window_height, 90, 4096);
        int aspect[]{display.aspect_width, display.aspect_height};
        if (ImGui::InputInt2("Aspect width / height", aspect)) {
            display.aspect_width = std::clamp(aspect[0], 1, 64);
            display.aspect_height = std::clamp(aspect[1], 1, 64);
        }
        ImGui::Text("Logical coordinates %d x %d. Supported aspect range is 1:1 to 3:1.",
            display.logical_width(), MatchView::height);
        choice("Pixel-art filtering", display.pixel_filter, filter_names);
        choice("Stage art filtering", display.art_filter, filter_names);
        choice("Resolution scaling", display.scaling, scaling_names);
        ImGui::Checkbox("Start fullscreen", &display.fullscreen);
        int rate = static_cast<int>(game.tick_rate);
        integer("Fixed simulation ticks per second", rate, 15, 240);
        game.tick_rate = static_cast<unsigned>(rate);
    }
    if (view == SettingsView::Game && ImGui::CollapsingHeader("Game rules", ImGuiTreeNodeFlags_DefaultOpen)) {
        integer("Round duration (-1 = stage, 0 = untimed)", game.round_seconds, -1, 999);
        integer("Rounds to win", game.rounds_to_win, 1, 9);
        ImGui::SeparatorText("Tag Team");
        auto& tag = game.tag;
        ImGui::Checkbox("Enable Tag Team", &tag.enabled);
        if (tag.enabled) {
            integer("Fighters per team", tag.size, 2, max_team_members);
            ImGui::Checkbox("Allow manual tagging", &tag.manual);
            ImGui::Checkbox("Bring in a reserve after knockout", &tag.replace_on_ko);
            if (tag.manual) {
                integer("Tag cooldown (ticks)", tag.cooldown, 0, max_tag_cooldown);
                auto action = tag.action == built_in_tag_action ? std::string{} : tag.action;
                if (choose_id("Tag action", named_actions(project.actions), action, "Dedicated Tag action"))
                    tag.action = action.empty() ? built_in_tag_action : action;
                if (tag.action == built_in_tag_action)
                    ImGui::TextDisabled("Default Tag inputs: P1 L, P2 Keypad 5, gamepad left shoulder.");
            }
            ImGui::TextDisabled("Each side has one shared meter. Fighter health is tracked individually.");
        }
    }
    if (view == SettingsView::Game && ImGui::CollapsingHeader("Menus and HUD")) {
        ImGui::Checkbox("Launch into selection menu", &game.show_menu);
        ImGui::InputText("Game title", &game.title);
        ImGui::InputText("Start button label", &game.start_label);
        ImGui::InputText("Exit button label", &game.quit_label);
        ImGui::Checkbox("Show match HUD", &game.show_hud);
        ImGui::Checkbox("Show stage name", &game.show_stage);
        ImGui::Checkbox("Show controls hints", &game.show_hints);
        ImGui::Checkbox("Show hit and block sparks", &game.hit_effects);
        edit_color("Menu background", game.menu_background);
        edit_color("Menu selection highlight", game.menu_accent);
        const auto color = [](const auto& rgb) { return ImVec4{rgb[0] / 255.f, rgb[1] / 255.f, rgb[2] / 255.f, 1}; };
        ImGui::PushStyleColor(ImGuiCol_ChildBg, color(game.menu_background));
        if (ImGui::BeginChild("Menu preview", {0, 96}, ImGuiChildFlags_Borders)) {
            ImGui::TextUnformatted(game.title.empty() ? project.name.c_str() : game.title.c_str());
            ImGui::TextColored(color(game.menu_accent), "> %s", game.start_label.c_str());
            ImGui::Text("  %s", game.quit_label.c_str());
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
    const auto select = [](const char* label, const auto& definitions, std::vector<std::string>& ids) {
        ImGui::SeparatorText(label);
        ImGui::PushID(label);
        if (!ids.empty() && ImGui::Button("Include all")) ids.clear();
        for (const auto& entry : definitions) {
            bool included = ids.empty() || std::ranges::find(ids, entry.id) != ids.end();
            ImGui::PushID(entry.id.c_str());
            ImGui::BeginDisabled(included && (ids.empty() ? definitions.size() : ids.size()) == 1);
            if (ImGui::Checkbox("##Included", &included)) {
                if (ids.empty()) for (const auto& item : definitions) ids.push_back(item.id);
                if (included) ids.push_back(entry.id);
                else std::erase(ids, entry.id);
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextUnformatted(entry.name.c_str());
            ImGui::PopID();
        }
        ImGui::PopID();
    };
    if (view == SettingsView::Game && ImGui::CollapsingHeader("Character and stage selection")) {
        select("Playable characters", project.characters, game.roster);
        select("Playable stages", project.stages, game.stages);
    }
    if (view == SettingsView::Game && ImGui::CollapsingHeader("Audio")) {
        ImGui::SliderInt("Stage music volume", &game.music_volume, 0, 100, "%d%%");
        ImGui::SliderInt("Combat sound volume", &game.effects_volume, 0, 100, "%d%%");
        ImGui::InputText("WAV source path", &audio_source_);
        audio_asset("Hit sound", game.hit_sound, manifest);
        audio_asset("Block sound", game.block_sound, manifest);
        if (!diagnostic_.empty()) ImGui::TextWrapped("%s", diagnostic_.c_str());
    }
    if (view == SettingsView::Export) {
        ImGui::InputText("New export folder", &destination_);
        ImGui::BeginDisabled(destination_.empty());
        if (ImGui::Button("Export playable folder")) {
            try {
                if (load_project(manifest) != project) throw std::runtime_error("Save the project before exporting.");
                export_game(manifest, bundled_runtime(), path_from_utf8(destination_));
                export_status_ = "Playable folder exported.";
            } catch (const std::exception& failure) {
                export_status_ = failure.what();
            }
        }
        ImGui::EndDisabled();
        if (!export_status_.empty()) ImGui::TextWrapped("%s", export_status_.c_str());
    }
}

void CombatEditor::stages(Project& project, const std::filesystem::path& manifest) {
    if (ImGui::Button("New stage") && project.stages.size() < 128) {
        Stage stage;
        stage.id = new_object_id();
        stage.name = "Stage " + std::to_string(project.stages.size() + 1);
        apply_standards(stage, project.standards.stage, all_stage_standards);
        set_standard_links(project.standards.stage_links, stage.id, all_stage_standards);
        project.stages.push_back(std::move(stage));
        stage_edit_ = project.stages.size() - 1;
    }
    if (project.stages.empty()) {
        return;
    }
    select_item("Stage", project.stages, stage_edit_);
    if (project.stages.size() < 128 && ImGui::Button("Duplicate stage")) {
        auto copy = project.stages[stage_edit_];
        const auto mask = linked_standards(project.standards.stage_links, copy.id);
        copy.id = new_object_id();
        if (copy.name.size() <= 95) copy.name += " copy";
        set_standard_links(project.standards.stage_links, copy.id, mask);
        project.stages.push_back(std::move(copy));
        stage_edit_ = project.stages.size() - 1;
    }
    if (project.stages.size() < 128) ImGui::SameLine();
    if (ImGui::Button("Delete stage")) ImGui::OpenPopup("Delete Stage");
    bool deleted = false;
    if (ImGui::BeginPopupModal("Delete Stage", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Delete %s?", project.stages[stage_edit_].name.c_str());
        ImGui::TextUnformatted("This removes the stage from the project and the playable stage list.");
        if (project.game.stages.size() == 1 && project.game.stages.front() == project.stages[stage_edit_].id &&
            project.stages.size() > 1)
            ImGui::TextUnformatted("The remaining stages will become playable.");
        if (ImGui::Button("Delete stage")) {
            const auto id = project.stages[stage_edit_].id;
            project.stages.erase(project.stages.begin() + stage_edit_);
            project.standards.stage_links.erase(id);
            std::erase(project.game.stages, id);
            select_stage(project.stages.empty() ? 0 : std::min(stage_edit_, project.stages.size() - 1));
            invalidate_match();
            deleted = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (deleted) return;
    auto& stage = project.stages[stage_edit_];
    ImGui::InputText("Stage name", &stage.name);
    edit_stage_standards(stage, &project.standards);
    ImGui::SeparatorText("Camera and presentation");
    edit_color("Clear color", stage.clear_color);
    const auto visual_asset = [&](const char* label, std::string& path, std::string& asset) {
        ImGui::PushID(label);
        ImGui::InputText(label, &path);
        if (ImGui::Button("Import PNG") && !path.empty()) {
            try {
                const auto source = path_from_utf8(path);
                if (!std::filesystem::is_regular_file(source)) {
                    throw std::runtime_error("Choose an existing PNG file.");
                }
                const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(
                    SDL_LoadPNG(path.c_str()), SDL_DestroySurface);
                if (!image) throw std::runtime_error(SDL_GetError());
                asset = import_sprite(manifest, source);
                diagnostic_.clear();
            } catch (const std::exception& failure) {
                diagnostic_ = failure.what();
            }
        }
        if (!asset.empty()) {
            ImGui::SameLine();
            if (ImGui::Button("Clear")) asset.clear();
            else ImGui::TextUnformatted(asset.c_str());
        }
        ImGui::PopID();
    };
    visual_asset("Background PNG path", background_source_, stage.background);
    visual_asset("Foreground PNG path", foreground_source_, stage.foreground);
    ImGui::InputText("WAV source path", &audio_source_);
    audio_asset("Stage music", stage.music, manifest);
    if (!diagnostic_.empty()) {
        ImGui::TextWrapped("%s", diagnostic_.c_str());
    }
    ImGui::Checkbox("Preview gameplay camera", &camera_preview_);
    if (!camera_preview_) ImGui::TextUnformatted("Gold marks stage edges. Blue marks camera center limits.");
    try {
        auto presentation = project.game;
        presentation.show_hud = false;
        view_.configure(presentation);
        const Match preview({Character{}, Character{}}, {}, 1, project.standards.resolve(stage));
        show(preview, manifest, !camera_preview_);
    } catch (const std::exception& failure) {
        ImGui::TextWrapped("%s", failure.what());
    }
}

void CombatEditor::show(const Match& match, const std::filesystem::path& manifest, bool map) {
    auto* texture = view_.draw(match, manifest, boxes_, map);
    const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);
    ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture)),
        {width, width * MatchView::height / view_.logical_width()});
    if (!view_.diagnostic().empty()) {
        ImGui::TextWrapped("%s", view_.diagnostic().c_str());
    }
}

bool CombatEditor::playtest(const Project& project, const std::filesystem::path& manifest, unsigned ticks,
    bool window_focused, LocalInput& input, InputRules rules, bool restart) {
    if (project.characters.empty() || project.stages.empty()) {
        ImGui::TextWrapped("Create a character and stage to start a local match.");
        return false;
    }
    const auto& tag = project.game.tag;
    for (std::size_t side = 0; side < players_.size(); ++side) {
        const auto label = "Player " + std::to_string(side + 1);
        select_item(tag.enabled ? (label + " lead").c_str() : label.c_str(), project.characters, players_[side][0]);
        if (tag.enabled) {
            for (int member = 1; member < tag.size; ++member)
                select_item((label + " reserve " + std::to_string(member)).c_str(), project.characters, players_[side][member]);
        }
    }
    select_item("Stage", project.stages, stage_play_);
    if (ImGui::Button(match_ ? "Restart match" : "Start local match") || restart ||
        (match_ && (match_->tick_rate() != project.game.tick_rate || match_->tag_rules() != tag))) {
        try {
            match_ = project_match(project, players_, stage_play_, rules);
            diagnostic_.clear();
        } catch (const std::exception& failure) {
            diagnostic_ = failure.what();
            invalidate_match();
        }
        if (!match_) {
            ImGui::TextWrapped("%s", diagnostic_.c_str());
            return false;
        }
        audio_.configure(manifest, project.game, match_->stage());
        view_.reset_effects();
        input.configure(match_->layout());
        pause_ = false;
        event_.clear();
        command_event_.clear();
        cancel_event_.clear();
        input.clear();
    }
    if (!match_) {
        if (!diagnostic_.empty()) ImGui::TextWrapped("%s", diagnostic_.c_str());
        return false;
    }
    input.configure(match_->layout());
    ImGui::SameLine();
    if (ImGui::Button("Stop match")) {
        invalidate_match();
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
    ImGui::Checkbox("Command and combo debugger", &command_debug_);

    const bool focused = window_focused && ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput;
    const unsigned steps = step ? 1u : (pause_ || !focused ? 0u : ticks);
    audio_.pause(!focused || pause_);
    try {
        view_.configure(project.game);
    } catch (const std::exception& failure) {
        ImGui::TextWrapped("%s", failure.what());
        return false;
    }
    for (unsigned i = 0; i < steps; ++i) {
        const auto events = match_->step(input.take());
        audio_.events(events.entries());
        view_.advance_effects(events.entries());
        for (const auto& entry : events.entries()) {
            auto message = event_message(entry);
            if (entry.kind == EventKind::CommandMatched) {
                command_event_ = std::move(message);
            } else if (entry.kind == EventKind::AttackCanceled) {
                cancel_event_ = std::move(message);
            } else if (entry.kind == EventKind::Tagged) {
                event_ = "P" + std::to_string(entry.actor) + " tagged in " + entry.marker;
            } else if (!message.empty()) {
                event_ = std::move(message);
            }
        }
    }
    audio_.pump();
    if (!audio_.diagnostic().empty()) ImGui::TextWrapped("%s", audio_.diagnostic().c_str());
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
    if (command_debug_) {
        for (std::size_t i = 0; i < match_->state().fighters.size(); ++i) {
            const auto& input_state = match_->state().fighters[i].commands;
            const auto& opponent = match_->state().fighters[1 - i];
            std::string history;
            for (auto age = std::min<std::size_t>(input_state.size, 16); age > 0; --age) {
                history += static_cast<char>('0' + input_state.recent(age - 1));
            }
            ImGui::TextWrapped("P%zu  Directions %s  |  Combo %d hits, %d damage  |  Last hit %d%%",
                i + 1, history.c_str(), opponent.combo_hits, opponent.combo_damage, opponent.combo_scale);
            ImGui::PushID(static_cast<int>(i));
            const auto& fighter = match_->state().fighters[i];
            const auto& character = match_->character(i);
            if (ImGui::TreeNode("Command decisions")) {
                if (fighter.attack_slot != no_attack) {
                    const auto& attack = character.attacks[fighter.attack_slot];
                    ImGui::TextWrapped("Attack  %s", attack.name.c_str());
                    for (const auto& route : attack.cancels) {
                        if (route.allows(fighter.motion_tick, fighter.confirm))
                            ImGui::TextWrapped("Cancel window  frames %d–%d", route.first, route.first + route.ticks - 1);
                    }
                }
                if (fighter.gameplay.ability != no_attack) {
                    const auto& ability = character.gameplay.abilities[fighter.gameplay.ability];
                    ImGui::TextWrapped("%s  |  %s", ability.name.c_str(),
                        ability.allow_attacks ? "Attacks allowed" : "Attacks restricted");
                }
                for (const auto& entry : match_->command_feedback(i)) {
                    const auto& command = character.commands[entry.command];
                    ImGui::TextWrapped("%s  |  Priority %d  |  %s", command.name.c_str(), command.priority,
                        entry.status.data());
                }
                for (std::size_t command = 0; command < input_state.buffered.size(); ++command) {
                    if (input_state.buffered[command])
                        ImGui::TextWrapped("Buffered  %s  |  %u ticks", character.commands[command].name.c_str(),
                            static_cast<unsigned>(input_state.buffered[command]));
                }
                ImGui::TreePop();
            }
            if (fighter.gameplay.state != no_attack)
                ImGui::TextWrapped("P%zu state  %s", i + 1, character.gameplay.states[fighter.gameplay.state].name.c_str());
            ImGui::PopID();
        }
        if (!command_event_.empty()) {
            ImGui::TextWrapped("%s", command_event_.c_str());
        }
        if (!cancel_event_.empty()) {
            ImGui::TextWrapped("%s", cancel_event_.c_str());
        }
    }
    for (std::size_t i = 0; i < match_->state().fighters.size(); ++i) {
        if (!match_->character(i).script.enabled) {
            continue;
        }
        const auto& script = match_->state().fighters[i].script;
        const auto state = script_name(script.state);
        if (script.fault != ScriptFault::None) {
            ImGui::TextWrapped("P%zu  %s", i + 1, script_fault_message(script.fault).data());
        } else {
            ImGui::Text("P%zu  Script state %.*s  |  Age %u", i + 1,
                static_cast<int>(state.size()), state.data(), script.age);
        }
        for (const auto& resource : script.resources) {
            const auto name = script_name(resource.name);
            if (!name.empty()) {
                ImGui::Text("  %.*s  %d", static_cast<int>(name.size()), name.data(), resource.value);
            }
        }
    }
    return focused;
}
}
