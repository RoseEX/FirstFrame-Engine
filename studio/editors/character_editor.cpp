#include "editors/character_editor.hpp"
#include "application/studio_ui.hpp"
#include "editors/frame_timeline.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <cctype>
#include <cmath>
#include <exception>
#include <stdexcept>
#include <utility>

namespace firstframe {
namespace {
struct PageEntry { StudioPage page; const char* label; std::size_t workspace; };
constexpr std::array workspace_names{"Project", "Characters", "Stages", "Game", "Playtest"};
constexpr std::array pages{
    PageEntry{StudioPage::Overview, "Overview", 0}, PageEntry{StudioPage::ProjectSettings, "Settings", 0},
    PageEntry{StudioPage::Standards, "Standards", 0},
    PageEntry{StudioPage::Export, "Export", 0}, PageEntry{StudioPage::Characters, "Overview", 1},
    PageEntry{StudioPage::Animation, "Animation", 1}, PageEntry{StudioPage::Attacks, "Attacks", 1},
    PageEntry{StudioPage::Commands, "Commands", 1}, PageEntry{StudioPage::Assignments, "Assignments", 1},
    PageEntry{StudioPage::Gameplay, "Gameplay", 1}, PageEntry{StudioPage::Scripts, "Scripts", 1},
    PageEntry{StudioPage::Stages, "Stage editor", 2}, PageEntry{StudioPage::GameRules, "Game rules", 3},
    PageEntry{StudioPage::LocalMatch, "Local Match", 4}, PageEntry{StudioPage::MovementPreview, "Movement Preview", 4},
    PageEntry{StudioPage::Actions, "Actions", 4}, PageEntry{StudioPage::Controls, "Controls", 4}};

std::size_t workspace_of(StudioPage page) {
    const auto entry = std::ranges::find(pages, page, &PageEntry::page);
    return entry == pages.end() ? 0 : entry->workspace;
}

bool needs_character(StudioPage page) {
    return (workspace_of(page) == 1 && page != StudioPage::Characters) ||
        page == StudioPage::LocalMatch || page == StudioPage::MovementPreview;
}

auto open_png(const std::string& path) {
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(SDL_LoadPNG(path.c_str()), SDL_DestroySurface);
    if (!image) throw std::runtime_error(std::string("Could not load PNG: ") + SDL_GetError());
    return image;
}

constexpr std::array<const char*, 4> box_names{"Hit", "Hurt", "Push", "Throw"};
constexpr std::array<ImU32, 4> box_colors{
    IM_COL32(240, 83, 86, 255), IM_COL32(92, 176, 255, 255), IM_COL32(241, 189, 74, 255),
    IM_COL32(192, 106, 255, 255)
};
constexpr std::array<ImU32, 4> distinct_box_colors{
    IM_COL32(232, 127, 34, 255), IM_COL32(58, 181, 233, 255), IM_COL32(246, 232, 95, 255),
    IM_COL32(207, 131, 173, 255)
};

float pixels(Fixed value) {
    return static_cast<float>(value.bits()) / Fixed::scale;
}

struct Canvas {
    ImDrawList* draw;
    ImVec2 min, max, origin;
    float scale;

    ImVec2 point(float x, float y) const { return {origin.x + x * scale, origin.y - y * scale}; }
    explicit Canvas(float height, float zoom, const std::array<float, 2>& pan = {})
        : draw(ImGui::GetWindowDrawList()), min(ImGui::GetCursorScreenPos()),
          max(min.x + std::max(ImGui::GetContentRegionAvail().x, 1.0f), min.y + height),
          origin((min.x + max.x) / 2 + pan[0], min.y + height * 0.78f + pan[1]), scale(zoom) {
        ImGui::InvisibleButton("Canvas", {max.x - min.x, height}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
        draw->PushClipRect(min, max, true);
        draw->AddRectFilled(min, max, IM_COL32(20, 25, 33, 255));
        draw->AddLine({min.x, origin.y}, {max.x, origin.y}, IM_COL32(77, 89, 106, 255));
    }
    ~Canvas() { draw->PopClipRect(); }

    void box(WorldRect rect, ImU32 color, bool highlight = false, float opacity = .16f) const {
        const auto top_left = point(pixels(rect.left), pixels(rect.top));
        const auto bottom_right = point(pixels(rect.right), pixels(rect.bottom));
        draw->AddRectFilled(top_left, bottom_right, (color & 0x00ffffff) |
            (static_cast<ImU32>(opacity * 255) << 24));
        draw->AddRect(top_left, bottom_right, color, 0, highlight ? 3.0f : 1.0f);
    }

    void sprite(const AnimationFrame& frame, const SpriteAppearance& appearance,
        const SDL_FRect& region, SDL_Texture* texture,
        float x, float y, bool face_right, ImU32 tint = IM_COL32_WHITE) const {
        const auto placed = place_sprite(frame, appearance, region, x, y, face_right);
        const ImVec2 uv0{(placed.flipped ? region.x + region.w : region.x) / texture->w, region.y / texture->h};
        const ImVec2 uv1{(placed.flipped ? region.x : region.x + region.w) / texture->w,
            (region.y + region.h) / texture->h};
        draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture)),
            point(placed.left, placed.top), point(placed.left + placed.width, placed.top - placed.height), uv0, uv1, tint);
    }
};

bool pick_character(const char* label, const std::vector<Character>& characters, std::size_t& selected) {
    bool changed = false;
    if (ImGui::BeginCombo(label, characters[selected].name.c_str())) {
        for (std::size_t i = 0; i < characters.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(characters[i].name.c_str(), i == selected)) {
                selected = i;
                changed = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

std::uint64_t frame_start(const Animation& animation, std::size_t frame) {
    std::uint64_t start = 0;
    for (std::size_t i = 0; i < frame; ++i) {
        start += animation.frames[i].ticks;
    }
    return start;
}

void edit_rect(const char* label, Rect& rect, int limit, bool source) {
    int values[] = {rect.x, rect.y, rect.width, rect.height};
    const char* axes[]{"X", "Y", "Width", "Height"};
    ImGui::PushID(label);
    ImGui::TextUnformatted(label);
    if (ImGui::BeginTable(label, 4, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        for (int i = 0; i < 4; ++i) {
            ImGui::TableSetColumnIndex(i);
            ImGui::TextUnformatted(axes[i]);
        }
        ImGui::TableNextRow();
        for (int i = 0; i < 4; ++i) {
            ImGui::TableSetColumnIndex(i);
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::PushID(axes[i]);
            if (ImGui::InputInt("##value", &values[i], 0)) {
                const int minimum = i < 2 ? (source ? 0 : -limit) : (source ? 0 : 1);
                values[i] = std::clamp(values[i], minimum, limit);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
    rect = {values[0], values[1], values[2], values[3]};
}
}

void CharacterEditor::reset() {
    sprites_.clear();
    combat_.reset();
    standards_ = {};
    match_.reset();
    selected_ = dummy_ = motion_ = frame_ = box_ = 0;
    play_tick_ = 0;
    playing_ = drawing_ = match_paused_ = preview_focused_ = false;
    animation_active_ = play_requested_ = false;
    page_ = last_edit_page_ = StudioPage::Overview;
    last_pages_ = {StudioPage::Overview, StudioPage::Characters, StudioPage::Stages, StudioPage::GameRules,
        StudioPage::LocalMatch};
    open_palette_ = false;
    navigation_query_.clear();
    pan_ = {};
    zoom_ = 1.0f;
    box_start_.reset();
    box_edit_.reset();
    timeline_key_.clear();
    timeline_selection_.clear();
    copied_boxes_.clear();
    custom_animation_.clear();
    source_file_.clear();
    sheet_source_.clear();
    sheet_error_.clear();
    sheet_picker_ = {};
    sheet_requested_ = false;
    diagnostic_.clear();
    last_marker_.clear();
    input_.clear();
}

void CharacterEditor::refresh() {
    playing_ = false;
    match_.reset();
    combat_.invalidate_match();
    box_start_.reset();
    box_ = 0;
    input_.clear();
}

void CharacterEditor::select(std::size_t character) {
    if (selected_ != character) frame_ = box_ = 0;
    selected_ = character;
    combat_.select_playtest_character(character);
    playing_ = false;
    box_start_.reset();
    navigate(StudioPage::Animation);
}

void CharacterEditor::select_stage(std::size_t stage) {
    combat_.select_stage(stage);
    navigate(StudioPage::Stages);
}

void CharacterEditor::play() {
    navigate(StudioPage::LocalMatch);
    play_requested_ = true;
}

void CharacterEditor::open_sprite_sheet(std::string asset) {
    sheet_external_ = asset.empty();
    sheet_picker_ = {};
    sheet_source_ = std::move(asset);
    sheet_error_.clear();
    sheet_requested_ = true;
    navigate(StudioPage::Animation);
    playing_ = false;
}

void CharacterEditor::use_sprite(Project& project, const std::filesystem::path& manifest, const std::string& path) {
    if (!animation_active_ || playing_ || selected_ >= project.characters.size()) return;
    auto& frames = selected_animation(project.characters[selected_]).frames;
    if (frame_ >= frames.size()) return;
    try {
        const auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, path)));
        auto& frame = frames[frame_];
        frame.sprite = path;
        frame.source = {0, 0, 0, 0};
        frame.origin_x = texture->w / 2;
        frame.origin_y = texture->h;
        diagnostic_.clear();
    } catch (const std::exception& failure) {
        diagnostic_ = failure.what();
    }
}

void CharacterEditor::event(const SDL_Event& event) {
    const bool gameplay_key = event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ||
        event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    if (!gameplay_key || preview_focused_ || input_.capturing()) {
        input_.event(event);
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        window_focused_ = false;
        preview_focused_ = false;
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
        window_focused_ = true;
    }
}

void CharacterEditor::navigate(StudioPage page) {
    if (page_ == page) return;
    if (page_ == StudioPage::Commands) combat_.cancel_command_recording();
    if (workspace_of(page_) != 4) last_edit_page_ = page_;
    page_ = page;
    last_pages_[workspace_of(page)] = page;
    scroll_to_top_ = true;
}

void CharacterEditor::workspace_navigation() {
    ImGui::PushID("Workspace groups");
    for (std::size_t workspace = 0; workspace < workspace_names.size(); ++workspace) {
        if (workspace) ImGui::SameLine();
        if (studio_ui::navigation_item(workspace_names[workspace], workspace_of(page_) == workspace))
            navigate(last_pages_[workspace]);
    }
    ImGui::PopID();
}

void CharacterEditor::draw(Project& project, const std::filesystem::path& manifest, unsigned ticks) {
    sprites_.begin_frame();
    const bool was_focused = preview_focused_;
    preview_focused_ = false;
    animation_active_ = false;
    const bool has_character = !project.characters.empty();
    selected_ = has_character ? std::min(selected_, project.characters.size() - 1) : 0;
    if (combat_.take_attack_editor_request()) navigate(StudioPage::Attacks);
    if (auto request = combat_.take_animation_request()) {
        motion_ = static_cast<std::size_t>(request->motion);
        custom_animation_ = std::move(request->custom);
        frame_ = box_ = 0;
        playing_ = false;
        navigate(StudioPage::Animation);
    }
    if (open_palette_) {
        open_palette_ = false;
        navigation_query_.clear();
        ImGui::OpenPopup("Go to editor");
    }
    if (ImGui::BeginPopupModal("Go to editor", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(330);
        const bool confirm = ImGui::InputTextWithHint("##Editor search", "Find a workspace or editor",
            &navigation_query_, ImGuiInputTextFlags_EnterReturnsTrue);
        const auto lower = [](std::string value) {
            std::ranges::transform(value, value.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            return value;
        };
        const auto query = lower(navigation_query_);
        std::optional<StudioPage> first_result;
        for (const auto& entry : pages) {
            const auto title = std::string(workspace_names[entry.workspace]) + " / " + entry.label;
            if (lower(title).find(query) == std::string::npos) continue;
            if (!first_result) first_result = entry.page;
            if (ImGui::Selectable(title.c_str(), page_ == entry.page)) {
                navigate(entry.page);
                ImGui::CloseCurrentPopup();
            }
        }
        if (confirm && first_result) {
            navigate(*first_result);
            ImGui::CloseCurrentPopup();
        }
        if (!first_result) ImGui::TextDisabled("No matching editors.");
        if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (scroll_to_top_) {
        ImGui::SetScrollY(0);
        scroll_to_top_ = false;
    }
    const auto workspace = workspace_of(page_);
    bool first = true;
    const auto edge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    ImGui::PushID("Workspace pages");
    ImGui::PushID(static_cast<int>(workspace));
    for (const auto& entry : pages) {
        if (entry.workspace != workspace) continue;
        const auto width = ImGui::CalcTextSize(entry.label).x + ImGui::GetStyle().FramePadding.x * 2;
        if (!first && ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width <= edge)
            ImGui::SameLine();
        if (studio_ui::navigation_item(entry.label, entry.page == page_)) navigate(entry.page);
        first = false;
    }
    ImGui::PopID();
    ImGui::PopID();
    ImGui::Separator();

    const auto page = page_;
    if (!has_character && needs_character(page)) {
        ImGui::TextWrapped("Create a character to use this editor.");
        if (studio_ui::action("Go to Characters")) navigate(StudioPage::Characters);
    } else {
        switch (page) {
        case StudioPage::Overview:
            ImGui::TextWrapped("%s", project.name.c_str());
            ImGui::Text("%zu characters, %zu stages", project.characters.size(), project.stages.size());
            if (!has_character) {
                if (studio_ui::action("Create a character")) navigate(StudioPage::Characters);
            } else if (ImGui::Button("Edit animations")) navigate(StudioPage::Animation);
            if (ImGui::Button(project.stages.empty() ? "Create a stage" : "Edit stages")) navigate(StudioPage::Stages);
            if (ImGui::Button("Configure game rules")) navigate(StudioPage::GameRules);
            if (has_character && !project.stages.empty() && studio_ui::action("Playtest")) play();
            break;
        case StudioPage::ProjectSettings: combat_.settings(project, manifest, SettingsView::Project); break;
        case StudioPage::Export: combat_.settings(project, manifest, SettingsView::Export); break;
        case StudioPage::Characters: draw_character(project, manifest); break;
        case StudioPage::Animation:
            animation_active_ = true;
            draw_animation(project.characters[selected_], manifest, ticks);
            break;
        case StudioPage::Attacks: combat_.attacks(project.characters[selected_], project.game.tick_rate); break;
        case StudioPage::Commands:
            preview_focused_ = combat_.commands(project.characters[selected_], project.actions, input_) && window_focused_;
            break;
        case StudioPage::Assignments: combat_.matrix(project.characters[selected_], project.actions); break;
        case StudioPage::Gameplay: combat_.gameplay(project.characters[selected_], project.actions); break;
        case StudioPage::Scripts: combat_.scripts(project.characters[selected_]); break;
        case StudioPage::Stages: combat_.stages(project, manifest); break;
        case StudioPage::GameRules: combat_.settings(project, manifest, SettingsView::Game); break;
        case StudioPage::LocalMatch:
            if (ImGui::Button("Back to editing")) {
                navigate(last_edit_page_);
                break;
            }
            if (play_requested_) ImGui::SetWindowFocus();
            preview_focused_ = combat_.playtest(project, manifest, ticks, window_focused_, input_, rules_, play_requested_);
            play_requested_ = false;
            break;
        case StudioPage::MovementPreview: draw_movement(project, manifest, ticks); break;
        case StudioPage::Actions: draw_actions(project); break;
        case StudioPage::Controls:
            try {
                const auto layout = match_layout(project);
                input_.configure(layout);
                draw_controls(layout);
            } catch (const std::exception& failure) {
                ImGui::TextWrapped("%s", failure.what());
            }
            break;
        case StudioPage::Standards: standards_.draw(project); break;
        }
    }
    if (page_ != StudioPage::LocalMatch) combat_.pause_audio();
    if (was_focused && !preview_focused_) input_.clear();
}

void CharacterEditor::draw_character(Project& project, const std::filesystem::path& manifest) {
    if (ImGui::Button("New character") && project.characters.size() < 128) {
        archetype_ = 0;
        character_sprite_.clear();
        portrait_source_.clear();
        wizard_diagnostic_.clear();
        starting_scale_ = 100;
        character_name_ = "Character " + std::to_string(project.characters.size() + 1);
        ImGui::OpenPopup("Create Character");
    }
    if (ImGui::BeginPopupModal("Create Character", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Name", &character_name_);
        const char* archetypes[]{"Project defaults", "Balanced", "Rushdown", "Grappler", "Zoner", "Heavyweight", "Aerial", "Custom"};
        ImGui::Combo("Starting stats", &archetype_, archetypes, 8);
        ImGui::Checkbox("Add starter attacks", &starter_attacks_);
        ImGui::InputText("Initial Idle PNG (optional)", &character_sprite_);
        ImGui::InputText("Portrait PNG (optional)", &portrait_source_);
        ImGui::SetNextItemWidth(130);
        ImGui::DragInt("Sprite scale", &starting_scale_, 1, SpriteAppearance::min_scale,
            SpriteAppearance::max_scale, "%d%%", ImGuiSliderFlags_AlwaysClamp);
        if (!character_sprite_.empty()) ImGui::Checkbox("Suggest initial hurt and push boxes", &suggested_boxes_);
        ImGui::BeginDisabled(character_name_.empty() || character_name_.size() > 100);
        if (studio_ui::action("Create character")) {
            Character character;
            character.id = new_object_id();
            character.name = character_name_;
            character.sprite_appearance.scale_percent = starting_scale_;
            const auto stats = project.standards.character;
            apply_standards(character, stats, all_character_standards);
            unsigned mask = all_character_standards;
            if (archetype_ != 0) {
                constexpr std::array health{1000, 1000, 850, 1100, 950, 1300, 900, 1000};
                constexpr std::array speed{4, 4, 6, 3, 4, 2, 4, 4};
                constexpr std::array jump{11, 11, 12, 9, 10, 8, 15, 11};
                if (archetype_ != 7) {
                    character.max_health = health[archetype_];
                    character.movement.forward = Fixed::pixels(speed[archetype_]);
                    character.movement.jump = Fixed::pixels(jump[archetype_]);
                }
                mask &= ~(standard_bit(CharacterStandard::Health) | standard_bit(CharacterStandard::Forward) |
                    standard_bit(CharacterStandard::Jump));
                if (archetype_ == 7) mask = 0;
            }
            if (starter_attacks_) {
                for (std::size_t i = 0; i < character.attacks.size(); ++i)
                    character.attacks[i] = starter_attack(i);
            }
            try {
                if (!portrait_source_.empty()) {
                    open_png(portrait_source_);
                    character.portrait = import_sprite(manifest, path_from_utf8(portrait_source_));
                }
                if (!character_sprite_.empty()) {
                    const auto image = open_png(character_sprite_);
                    if (image->w > 16384 || image->h > 16384)
                        throw std::runtime_error("Choose a sprite smaller than 16384 pixels per side.");
                    auto& frame = character.animations[static_cast<std::size_t>(Motion::Idle)].frames.emplace_back();
                    frame.id = new_object_id();
                    frame.sprite = import_sprite(manifest, path_from_utf8(character_sprite_));
                    frame.origin_x = image->w / 2;
                    frame.origin_y = image->h;
                    if (suggested_boxes_) {
                        const auto w = std::clamp(image->w * starting_scale_ / 100, 1, 4096);
                        const auto h = std::clamp(image->h * starting_scale_ / 100, 1, 4096);
                        const auto push = std::min(w, 128);
                        frame.boxes = {{new_object_id(), BoxKind::Hurt, {-w / 2, 0, w, h}},
                            {new_object_id(), BoxKind::Push, {-push / 2, 0, push, std::min(h, 128)}}};
                    }
                }
                set_standard_links(project.standards.character_links, character.id, mask);
                project.characters.push_back(std::move(character));
                selected_ = project.characters.size() - 1;
                combat_.select_playtest_character(selected_);
                motion_ = frame_ = box_ = 0;
                playing_ = false;
                wizard_diagnostic_.clear();
                ImGui::CloseCurrentPopup();
            } catch (const std::exception& failure) {
                wizard_diagnostic_ = failure.what();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        if (!wizard_diagnostic_.empty()) ImGui::TextWrapped("%s", wizard_diagnostic_.c_str());
        ImGui::EndPopup();
    }
    if (project.characters.empty()) {
        ImGui::TextWrapped("Create a character to edit movement and animation.");
        return;
    }
    if (pick_character("Character", project.characters, selected_)) {
        combat_.select_playtest_character(selected_);
        motion_ = frame_ = box_ = 0;
        playing_ = false;
    }
    if (project.characters.size() < 128 && ImGui::Button("Duplicate character")) {
        auto copy = project.characters[selected_];
        const auto mask = linked_standards(project.standards.character_links, copy.id);
        copy.id = new_object_id();
        if (copy.name.size() <= 95) copy.name += " copy";
        set_standard_links(project.standards.character_links, copy.id, mask);
        project.characters.push_back(std::move(copy));
        selected_ = project.characters.size() - 1;
        motion_ = frame_ = box_ = 0;
        playing_ = false;
    }
    if (project.characters.size() < 128) ImGui::SameLine();
    if (ImGui::Button("Delete character")) ImGui::OpenPopup("Delete Character");
    bool deleted = false;
    if (ImGui::BeginPopupModal("Delete Character", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Delete %s?", project.characters[selected_].name.c_str());
        ImGui::TextUnformatted("This removes the character from the project and the playable roster.");
        if (project.game.roster.size() == 1 && project.game.roster.front() == project.characters[selected_].id &&
            project.characters.size() > 1)
            ImGui::TextUnformatted("The remaining characters will become playable.");
        if (ImGui::Button("Delete character")) {
            const auto id = project.characters[selected_].id;
            project.characters.erase(project.characters.begin() + selected_);
            project.standards.character_links.erase(id);
            std::erase(project.game.roster, id);
            selected_ = project.characters.empty() ? 0 : std::min(selected_, project.characters.size() - 1);
            combat_.select_playtest_character(selected_);
            combat_.invalidate_match();
            combat_.cancel_command_recording();
            custom_animation_.clear();
            motion_ = frame_ = box_ = 0;
            playing_ = false;
            deleted = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (deleted) return;
    auto& character = project.characters[selected_];
    ImGui::InputText("Character name", &character.name);
    if (ImGui::CollapsingHeader("Portrait")) {
        ImGui::InputText("Portrait PNG path", &portrait_source_);
        ImGui::BeginDisabled(portrait_source_.empty());
        if (ImGui::Button("Import portrait")) {
            try {
                open_png(portrait_source_);
                character.portrait = import_sprite(manifest, path_from_utf8(portrait_source_));
                portrait_source_.clear();
                wizard_diagnostic_.clear();
            } catch (const std::exception& failure) {
                wizard_diagnostic_ = failure.what();
            }
        }
        ImGui::EndDisabled();
        if (!character.portrait.empty()) {
            ImGui::SameLine();
            if (ImGui::Button("Clear portrait")) character.portrait.clear();
            if (!character.portrait.empty()) {
                try {
                    const auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, character.portrait)));
                    const auto scale = 116.f / std::max(texture->w, texture->h);
                    ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture)),
                        {texture->w * scale, texture->h * scale});
                } catch (const std::exception& failure) {
                    ImGui::TextWrapped("%s", failure.what());
                }
            }
        }
        if (!wizard_diagnostic_.empty()) ImGui::TextWrapped("%s", wizard_diagnostic_.c_str());
    }
    edit_character_standards(character, &project.standards);
}

Animation& CharacterEditor::selected_animation(Character& character) {
    const auto index = gameplay_index(character.custom_animations, custom_animation_);
    return index == no_attack ? character.animations[motion_] : character.custom_animations[index].clip;
}

void CharacterEditor::draw_animation(Character& character, const std::filesystem::path& manifest, unsigned ticks) {
    auto custom = gameplay_index(character.custom_animations, custom_animation_);
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * .50f, 260.0f));
    if (ImGui::BeginCombo("Animation", custom == no_attack ? motion_names[motion_].data() :
        character.custom_animations[custom].name.c_str())) {
        for (std::size_t i = 0; i < motion_names.size(); ++i) {
            if (ImGui::Selectable(motion_names[i].data(), custom == no_attack && motion_ == i)) {
                motion_ = i;
                custom_animation_.clear();
                frame_ = box_ = 0;
                playing_ = false;
            }
        }
        for (const auto& clip : character.custom_animations) {
            ImGui::PushID(clip.id.c_str());
            if (ImGui::Selectable(clip.name.c_str(), custom_animation_ == clip.id)) {
                custom_animation_ = clip.id;
                frame_ = box_ = 0;
                playing_ = false;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Animation tools")) ImGui::OpenPopup("Animation tools");
    bool remove_animation = false;
    if (ImGui::BeginPopup("Animation tools")) {
        ImGui::BeginDisabled(character.custom_animations.size() >= 256);
        const bool create = ImGui::MenuItem("New custom animation");
        const bool duplicate = ImGui::MenuItem("Duplicate this animation");
        if (create || duplicate) {
            NamedAnimation clip;
            clip.id = new_object_id();
            clip.name = "Animation " + std::to_string(character.custom_animations.size() + 1);
            if (duplicate) {
                clip.clip = selected_animation(character);
                const auto source_name = custom == no_attack ? std::string(motion_names[motion_]) :
                    character.custom_animations[custom].name;
                if (source_name.size() <= 95) clip.name = source_name + " copy";
                for (auto& frame : clip.clip.frames) {
                    frame.id = new_object_id();
                    for (auto& box : frame.boxes) box.id = new_object_id();
                }
            }
            custom_animation_ = clip.id;
            character.custom_animations.push_back(std::move(clip));
            frame_ = box_ = 0;
            playing_ = false;
        }
        ImGui::EndDisabled();
        const auto custom_selected = gameplay_index(character.custom_animations, custom_animation_) != no_attack;
        const bool can_clear = !selected_animation(character).frames.empty();
        ImGui::Separator();
        remove_animation = ImGui::MenuItem(custom_selected ? "Delete custom animation" : "Clear animation frames", nullptr,
            false, custom_selected || can_clear);
        ImGui::EndPopup();
    }
    if (remove_animation) ImGui::OpenPopup("Remove Animation");
    if (ImGui::BeginPopupModal("Remove Animation", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        custom = gameplay_index(character.custom_animations, custom_animation_);
        const bool custom_selected = custom != no_attack;
        if (custom_selected) {
            ImGui::Text("Delete %s?", character.custom_animations[custom].name.c_str());
            ImGui::TextUnformatted("Attacks and abilities using this clip will use their motion slot.");
        } else {
            ImGui::Text("Clear all frames from %s?", motion_names[motion_].data());
        }
        if (ImGui::Button(custom_selected ? "Delete animation" : "Clear frames")) {
            if (custom_selected) {
                for (auto& attack : character.attacks)
                    if (attack.animation == custom_animation_) attack.animation.clear();
                for (auto& ability : character.gameplay.abilities)
                    if (ability.animation == custom_animation_) ability.animation.clear();
                character.custom_animations.erase(character.custom_animations.begin() + custom);
                custom_animation_.clear();
            } else selected_animation(character).frames.clear();
            frame_ = box_ = 0;
            timeline_selection_.clear();
            box_edit_.reset();
            playing_ = false;
            combat_.invalidate_match();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (const auto index = gameplay_index(character.custom_animations, custom_animation_); index != no_attack)
        ImGui::InputText("Animation name", &character.custom_animations[index].name);
    auto& animation = selected_animation(character);
    const auto timeline_key = character.id + (custom_animation_.empty() ? std::to_string(motion_) : custom_animation_);
    if (timeline_key_ != timeline_key) {
        timeline_key_ = timeline_key;
        timeline_selection_.clear();
        box_edit_.reset();
        fit_requested_ = true;
        auto_fit_ = true;
    }
    if (!animation.frames.empty()) frame_ = std::min(frame_, animation.frames.size() - 1);
    if (ImGui::Button("Import sprite sheet")) {
        open_sprite_sheet(animation.frames.empty() ? "" : animation.frames[frame_].sprite);
    }
    ImGui::SameLine();
    if (ImGui::Button(playing_ ? "Pause animation" : "Play animation") && !animation.frames.empty()) {
        playing_ = !playing_;
        play_tick_ = frame_start(animation, frame_);
        box_start_.reset();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Loop", &animation.loop);

    if (playing_) {
        play_tick_ += ticks;
        const auto next_frame = sample(animation, play_tick_).index;
        if (frame_ != next_frame) {
            box_ = 0;
        }
        frame_ = next_frame;
    }
    slice_sheet(animation, manifest);
    ImGui::BeginDisabled(playing_);
    if (ImGui::Button("Add frame") && animation.frames.size() < 256) {
        AnimationFrame created;
        created.id = new_object_id();
        animation.frames.push_back(std::move(created));
        frame_ = animation.frames.size() - 1;
        box_ = 0;
    }
    if (animation.frames.empty()) {
        ImGui::EndDisabled();
        ImGui::Spacing();
        ImGui::TextDisabled("Import a sprite sheet or add a frame to start this animation.");
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button("Previous frame") && frame_ > 0) {
        --frame_;
        box_ = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button("Next frame") && frame_ + 1 < animation.frames.size()) {
        ++frame_;
        box_ = 0;
    }
    ImGui::SameLine();
    ImGui::Text("%zu / %zu", frame_ + 1, animation.frames.size());
    ImGui::SameLine();
    if (ImGui::Button("Frame tools")) ImGui::OpenPopup("Frame tools");
    if (ImGui::BeginPopup("Frame tools")) {
        if (ImGui::MenuItem("Duplicate frame", nullptr, false, animation.frames.size() < 256)) {
            auto copy = animation.frames[frame_];
            copy.id = new_object_id();
            for (auto& box : copy.boxes) box.id = new_object_id();
            ++frame_;
            animation.frames.insert(animation.frames.begin() + frame_, std::move(copy));
        }
        if (ImGui::MenuItem("Move earlier", nullptr, false, frame_ > 0)) {
            std::swap(animation.frames[frame_], animation.frames[frame_ - 1]);
            --frame_;
        }
        if (ImGui::MenuItem("Move later", nullptr, false, frame_ + 1 < animation.frames.size())) {
            std::swap(animation.frames[frame_], animation.frames[frame_ + 1]);
            ++frame_;
        }
        if (ImGui::MenuItem("Remove frame")) {
            animation.frames.erase(animation.frames.begin() + frame_);
            frame_ = animation.frames.empty() ? 0 : std::min(frame_, animation.frames.size() - 1);
            box_ = 0;
        }
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();
    if (animation.frames.empty()) return;
    draw_frame_canvas(animation, character.sprite_appearance, manifest);
    draw_timeline(animation, manifest);
}

void CharacterEditor::inspector(Project& project, const std::filesystem::path& manifest) {
    if (selected_ >= project.characters.size() || workspace_of(page_) != 1) return;
    auto& character = project.characters[selected_];
    if (!animation_active_) {
        const auto linked = linked_standards(project.standards.character_links, character.id);
        const auto& defaults = project.standards.character;
        const bool shared_meter = (linked & standard_bit(CharacterStandard::Meter)) != 0;
        ImGui::SeparatorText("Selected character");
        ImGui::TextWrapped("%s", character.name.c_str());
        ImGui::Text("%d health", linked & standard_bit(CharacterStandard::Health) ? defaults.health : character.max_health);
        ImGui::Text("%d / %d starting meter", shared_meter ? defaults.meter_start : character.meter_start,
            shared_meter ? defaults.meter_max : character.meter_max);
        ImGui::Text("%zu commands", character.commands.size());
        if (page_ != StudioPage::Characters && ImGui::Button("Edit character standards"))
            navigate(StudioPage::Characters);
        return;
    }
    auto& frames = selected_animation(character).frames;
    if (frame_ < frames.size()) {
        ImGui::SeparatorText("Animation frame");
        draw_frame_properties(frames[frame_], character.sprite_appearance, manifest);
    }
}

void CharacterEditor::slice_sheet(Animation& animation, const std::filesystem::path& manifest) {
    if (sheet_requested_) {
        ImGui::OpenPopup("Import Sprite Sheet");
        sheet_requested_ = false;
        sheet_start_ = 1;
        sheet_ticks_ = animation.frames.empty() ? 6 : animation.frames[frame_].ticks;
    }
    const auto work = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSize({std::clamp(work.x - 24, 240.0f, 960.0f),
        std::clamp(work.y - 24, 240.0f, 660.0f)}, ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Import Sprite Sheet", nullptr, ImGuiWindowFlags_NoSavedSettings)) return;
    if (sheet_picker_.valid() && sheet_picker_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            auto file = sheet_picker_.get();
            if (!file.empty()) {
                sheet_external_ = true;
                sheet_source_ = std::move(file);
            }
        } catch (const std::exception& failure) {
            sheet_error_ = failure.what();
        }
    }
    if (ImGui::RadioButton("External PNG", sheet_external_)) {
        if (!sheet_external_) sheet_source_.clear();
        sheet_external_ = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Project asset", !sheet_external_)) {
        if (sheet_external_) sheet_source_ = animation.frames.empty() ? "" : animation.frames[frame_].sprite;
        sheet_external_ = false;
    }
    ImGui::SetNextItemWidth(sheet_external_ ? -104.f : -FLT_MIN);
    ImGui::InputTextWithHint("##Sheet source", sheet_external_ ? "Path to a PNG file" : "assets/sheet.png", &sheet_source_);
    if (sheet_external_) {
        ImGui::SameLine();
        ImGui::BeginDisabled(sheet_picker_.valid());
        if (ImGui::Button("Browse…")) {
            sheet_picker_ = studio_ui::choose_file(studio_ui::FileDialog::OpenPng);
        }
        ImGui::EndDisabled();
    }
    SDL_Texture* texture = nullptr;
    std::string source_error;
    if (!sheet_source_.empty()) {
        try {
            const auto path = sheet_external_ ? path_from_utf8(sheet_source_) : sprite_path(manifest, sheet_source_);
            texture = sprites_.load(path_to_utf8(path));
        } catch (const std::exception& failure) {
            source_error = failure.what();
        }
    }
    const bool blank = animation.frames.size() == 1 && animation.frames[0].sprite.empty() &&
        animation.frames[0].boxes.empty() && animation.frames[0].marker.empty();
    const float panel_height = std::max(80.0f, ImGui::GetContentRegionAvail().y - 66);
    const float settings_width = std::min(308.0f, ImGui::GetContentRegionAvail().x * 0.46f);
    if (ImGui::BeginChild("Slice settings", {settings_width, panel_height}, ImGuiChildFlags_Borders)) {
        const auto input = [](const char* label, int& value, int lower, int upper) {
            ImGui::SetNextItemWidth(83.0f);
            if (ImGui::InputInt(label, &value, 1)) value = std::clamp(value, lower, upper);
        };
        ImGui::SeparatorText("Grid");
        input("Columns", sheet_grid_.columns, 1, 256);
        input("Rows", sheet_grid_.rows, 1, 256);
        if (ImGui::TreeNode("Margins and spacing")) {
            input("Left and right margin", sheet_grid_.margin_x, 0, 16384);
            input("Top and bottom margin", sheet_grid_.margin_y, 0, 16384);
            input("Column spacing", sheet_grid_.spacing_x, 0, 16384);
            input("Row spacing", sheet_grid_.spacing_y, 0, 16384);
            ImGui::TreePop();
        }
        ImGui::SeparatorText("Frames");
        ImGui::Checkbox("Read columns first", &sheet_grid_.column_first);
        const auto total = sheet_grid_.columns * sheet_grid_.rows;
        input("First cell", sheet_start_, 1, total);
        sheet_start_ = std::clamp(sheet_start_, 1, total);
        const auto remaining = std::min(256, total - sheet_start_ + 1);
        input("Frame count", sheet_frames_, 1, remaining);
        if (ImGui::SmallButton("All remaining cells")) sheet_frames_ = remaining;
        sheet_frames_ = std::clamp(sheet_frames_, 1, remaining);
        input("Ticks per frame", sheet_ticks_, 1, 600);
        const char* pivots[]{"Bottom center", "Center", "Top left", "Custom (pixels)"};
        ImGui::SetNextItemWidth(155);
        ImGui::Combo("Origin", &sheet_pivot_, pivots, 4);
        if (sheet_pivot_ == 3) {
            input("Origin X", sheet_origin_x_, -16384, 16384);
            input("Origin Y", sheet_origin_y_, -16384, 16384);
        }
        if (blank) ImGui::Checkbox("Replace the blank frame", &sheet_replace_blank_);
    }
    ImGui::EndChild();
    const Rect first_cell = texture ? sheet_grid_.cell(0, texture->w, texture->h) : Rect{};
    const bool valid_grid = texture && first_cell.width > 0 && first_cell.height > 0 &&
        texture->w <= 16384 && texture->h <= 16384;
    ImGui::SameLine();
    if (ImGui::BeginChild("Sheet preview", {0, panel_height}, ImGuiChildFlags_Borders)) {
        if (texture) {
            ImGui::Text("%d x %d px", texture->w, texture->h);
            if (valid_grid) {
                ImGui::SameLine();
                ImGui::TextDisabled("%d x %d px cells", first_cell.width, first_cell.height);
            }
            const auto room = ImGui::GetContentRegionAvail();
            const float scale = std::max(0.001f, std::min(room.x / texture->w, room.y / texture->h));
            const auto at = ImGui::GetCursorScreenPos();
            const ImVec2 size{texture->w * scale, texture->h * scale};
            ImGui::InvisibleButton("Sheet image", size);
            auto* draw = ImGui::GetWindowDrawList();
            const ImVec2 end{at.x + size.x, at.y + size.y};
            draw->AddRectFilled(at, end, IM_COL32(29, 33, 40, 255));
            draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture)), at, end);
            if (valid_grid) {
                const int pitch_x = first_cell.width + sheet_grid_.spacing_x;
                const int pitch_y = first_cell.height + sheet_grid_.spacing_y;
                if (ImGui::IsItemClicked()) {
                    const auto mouse = ImGui::GetMousePos();
                    const int x = static_cast<int>((mouse.x - at.x) / scale) - sheet_grid_.margin_x;
                    const int y = static_cast<int>((mouse.y - at.y) / scale) - sheet_grid_.margin_y;
                    if (x >= 0 && y >= 0 && x / pitch_x < sheet_grid_.columns && y / pitch_y < sheet_grid_.rows &&
                        x % pitch_x < first_cell.width && y % pitch_y < first_cell.height)
                        sheet_start_ = sheet_grid_.index(x / pitch_x, y / pitch_y) + 1;
                }
                for (int col = 0; col <= sheet_grid_.columns; ++col) {
                    const float x = at.x + (sheet_grid_.margin_x + col * pitch_x -
                        (col == sheet_grid_.columns ? sheet_grid_.spacing_x : 0)) * scale;
                    draw->AddLine({x, at.y}, {x, end.y}, IM_COL32(255, 255, 255, 94));
                }
                for (int row = 0; row <= sheet_grid_.rows; ++row) {
                    const float y = at.y + (sheet_grid_.margin_y + row * pitch_y -
                        (row == sheet_grid_.rows ? sheet_grid_.spacing_y : 0)) * scale;
                    draw->AddLine({at.x, y}, {end.x, y}, IM_COL32(255, 255, 255, 94));
                }
                sheet_frames_ = std::min(sheet_frames_, sheet_grid_.columns * sheet_grid_.rows - sheet_start_ + 1);
                for (int index = sheet_start_ - 1; index < sheet_start_ - 1 + sheet_frames_; ++index) {
                    const auto rect = sheet_grid_.cell(index, texture->w, texture->h);
                    const ImVec2 min{at.x + rect.x * scale, at.y + rect.y * scale};
                    const ImVec2 max{min.x + rect.width * scale, min.y + rect.height * scale};
                    draw->AddRectFilled(min, max, IM_COL32(221, 65, 87, 67));
                    draw->AddRect(min, max, IM_COL32(255, 105, 121, 255));
                }
                studio_ui::tooltip("Click a cell to choose the first frame.");
            }
        } else {
            ImGui::TextWrapped("%s", source_error.empty() ? "Choose a PNG to preview the grid." : source_error.c_str());
        }
    }
    ImGui::EndChild();
    const auto kept = blank && sheet_replace_blank_ ? 0 : animation.frames.size();
    const auto capacity_ok = kept + sheet_frames_ <= 256;
    ImGui::BeginDisabled(!valid_grid || !capacity_ok);
    if (ImGui::Button("Import frames")) {
        try {
            const auto asset = sheet_external_ ? import_sprite(manifest, path_from_utf8(sheet_source_)) : sheet_source_;
            std::vector<AnimationFrame> frames;
            frames.reserve(sheet_frames_);
            for (int index = 0; index < sheet_frames_; ++index) {
                auto& frame = frames.emplace_back();
                frame.id = new_object_id();
                frame.sprite = asset;
                frame.source = sheet_grid_.cell(sheet_start_ - 1 + index, texture->w, texture->h);
                frame.origin_x = sheet_pivot_ == 3 ? sheet_origin_x_ : sheet_pivot_ == 2 ? 0 : frame.source.width / 2;
                frame.origin_y = sheet_pivot_ == 3 ? sheet_origin_y_ :
                    sheet_pivot_ == 2 ? 0 : sheet_pivot_ == 1 ? frame.source.height / 2 : frame.source.height;
                frame.ticks = sheet_ticks_;
            }
            if (kept == 0) animation.frames = std::move(frames);
            else {
                animation.frames.reserve(kept + frames.size());
                for (auto& frame : frames) animation.frames.push_back(std::move(frame));
            }
            frame_ = kept;
            box_ = 0;
            box_start_.reset();
            diagnostic_.clear();
            ImGui::CloseCurrentPopup();
        } catch (const std::exception& failure) {
            sheet_error_ = failure.what();
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    if (!sheet_error_.empty()) ImGui::TextWrapped("%s", sheet_error_.c_str());
    else if (!capacity_ok) ImGui::TextWrapped("This animation can hold at most 256 frames.");
    else if (texture && !valid_grid) ImGui::TextWrapped("Choose margins and spacing that leave an even grid of whole pixels.");
    ImGui::EndPopup();
}

void CharacterEditor::draw_frame_properties(AnimationFrame& frame, SpriteAppearance& appearance,
    const std::filesystem::path& manifest) {
    ImGui::BeginDisabled(playing_);
    const auto label_space = ImGui::CalcTextSize("Event marker").x + ImGui::GetStyle().ItemInnerSpacing.x + 12;
    ImGui::PushItemWidth(-std::max(104.f, label_space));
    ImGui::DragInt("Frame ticks", &frame.ticks, 1, 1, 600, "%d", ImGuiSliderFlags_AlwaysClamp);
    ImGui::InputText("Event marker", &frame.marker);
    ImGui::EndDisabled();

    ImGui::SetNextItemWidth(95.0f);
    ImGui::DragInt("Sprite scale", &appearance.scale_percent, 1.0f, SpriteAppearance::min_scale,
        SpriteAppearance::max_scale, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    for (const int percent : {12, 25, 50, 100}) {
        if (percent != 12) ImGui::SameLine();
        if (ImGui::SmallButton((std::to_string(percent) + "%").c_str())) {
            appearance.scale_percent = percent;
        }
    }
    ImGui::Checkbox("Flip horizontally", &appearance.flip_horizontal);
    studio_ui::tooltip("Use this when the source art faces left. Fighters still turn to face their opponent.");

    ImGui::BeginDisabled(playing_);
    if (ImGui::CollapsingHeader("Sprite", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Button("Drop an asset here", {-1, 0});
        if (ImGui::BeginDragDropTarget()) {
            if (const auto* payload = ImGui::AcceptDragDropPayload("FF_SPRITE_PATH")) {
                try {
                    if (payload->DataSize < 2) throw std::runtime_error("Choose a project PNG.");
                    const std::string asset(static_cast<const char*>(payload->Data), payload->DataSize - 1);
                    const auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, asset)));
                    frame.sprite = asset;
                    frame.source = {0, 0, 0, 0};
                    frame.origin_x = texture->w / 2;
                    frame.origin_y = texture->h;
                    diagnostic_.clear();
                } catch (const std::exception& failure) {
                    diagnostic_ = failure.what();
                }
            }
            ImGui::EndDragDropTarget();
        }
        ImGui::InputText("PNG path", &source_file_);
        ImGui::BeginDisabled(source_file_.empty());
        if (ImGui::Button("Import PNG")) {
            try {
                const auto source = path_from_utf8(source_file_);
                if (!std::filesystem::is_regular_file(source)) {
                    throw std::runtime_error("Choose an existing PNG file to import.");
                }
                std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(
                    SDL_LoadPNG(source_file_.c_str()), SDL_DestroySurface);
                if (!image) {
                    throw std::runtime_error(std::string("Could not import PNG: ") + SDL_GetError());
                }
                frame.sprite = import_sprite(manifest, source);
                frame.source = {0, 0, 0, 0};
                frame.origin_x = image->w / 2;
                frame.origin_y = image->h;
                diagnostic_.clear();
            } catch (const std::exception& failure) {
                diagnostic_ = failure.what();
            }
        }
        ImGui::EndDisabled();
        if (!frame.sprite.empty()) {
            ImGui::TextWrapped("%s", frame.sprite.c_str());
            edit_rect("Source crop (px)", frame.source, 16384, true);
            int origin[] = {frame.origin_x, frame.origin_y};
            if (ImGui::InputInt2("Origin X / Y", origin)) {
                frame.origin_x = std::clamp(origin[0], -16384, 16384);
                frame.origin_y = std::clamp(origin[1], -16384, 16384);
            }
            int preset = 0;
            const char* presets[]{"Set pivot…", "Bottom center", "Center", "Top left"};
            if (ImGui::Combo("##Pivot preset", &preset, presets, 4) && preset != 0) {
                try {
                    const auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, frame.sprite)));
                    const auto region = sprite_region(frame, *texture);
                    frame.origin_x = preset == 3 ? 0 : static_cast<int>(region.w) / 2;
                    frame.origin_y = preset == 3 ? 0 : static_cast<int>(region.h) / (preset == 2 ? 2 : 1);
                    diagnostic_.clear();
                } catch (const std::exception& failure) {
                    diagnostic_ = failure.what();
                }
            }
            if (ImGui::Button("Remove sprite reference")) {
                frame.sprite.clear();
            }
        }
    }
    if (ImGui::CollapsingHeader("Collision Boxes", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::Button("Copy boxes")) {
            copied_boxes_ = frame.boxes;
        }
        ImGui::SameLine();
        if (ImGui::Button("Paste boxes") && !copied_boxes_.empty() &&
            frame.boxes.size() + copied_boxes_.size() <= 64) {
            for (auto copied : copied_boxes_) {
                copied.id = new_object_id();
                frame.boxes.push_back(std::move(copied));
            }
        }
        for (std::size_t i = 0; i < frame.boxes.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            const std::string label = std::string(box_names[static_cast<std::size_t>(frame.boxes[i].kind)]) +
                " " + std::to_string(i + 1);
            if (ImGui::Selectable(label.c_str(), box_ == i)) {
                box_ = i;
            }
            ImGui::PopID();
        }
        if (!frame.boxes.empty()) {
            box_ = std::min(box_, frame.boxes.size() - 1);
            auto& box = frame.boxes[box_];
            int category = static_cast<int>(box.kind);
            if (ImGui::Combo("Category", &category, box_names.data(), box_names.size())) {
                box.kind = static_cast<BoxKind>(category);
                if (box.kind == BoxKind::Push) {
                    box.rect = {std::clamp(box.rect.x, -128, 128), std::clamp(box.rect.y, -128, 128),
                        std::min(box.rect.width, 128), std::min(box.rect.height, 128)};
                }
            }
            ImGui::PushID(box.id.c_str());
            edit_rect("Box bounds", box.rect, box.kind == BoxKind::Push ? 128 : 4096, false);
            ImGui::PopID();
            if (ImGui::Button("Duplicate box") && frame.boxes.size() < 64) {
                auto copy = box;
                copy.id = new_object_id();
                frame.boxes.push_back(std::move(copy));
                box_ = frame.boxes.size() - 1;
            }
            ImGui::SameLine();
            if (ImGui::Button("Remove box")) {
                frame.boxes.erase(frame.boxes.begin() + box_);
                box_ = frame.boxes.empty() ? 0 : std::min(box_, frame.boxes.size() - 1);
            }
        }
    }
    ImGui::PopItemWidth();
    ImGui::EndDisabled();
    if (!diagnostic_.empty()) {
        ImGui::TextWrapped("%s", diagnostic_.c_str());
    }
}

void CharacterEditor::draw_timeline(Animation& animation, const std::filesystem::path& manifest) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Timeline");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(125);
    ImGui::SliderFloat("Timeline zoom", &timeline_zoom_, .85f, 1.65f, "%.2fx");
    studio_ui::tooltip("Shift-click a frame to select a range.");
    ImGui::SameLine();
    ImGui::BeginDisabled(playing_);
    if (ImGui::SmallButton("Select all frames"))
        for (const auto& frame : animation.frames) timeline_selection_.insert(frame.id);
    ImGui::EndDisabled();
    std::erase_if(timeline_selection_, [&](const auto& id) {
        return std::ranges::find(animation.frames, id, &AnimationFrame::id) == animation.frames.end();
    });
    const auto selected = frame_timeline(animation, frame_, playing_, timeline_zoom_, timeline_selection_,
        [&](const AnimationFrame& frame, ImVec2 center) {
        if (frame.sprite.empty()) return;
        try {
            auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, frame.sprite)));
            const auto region = sprite_region(frame, *texture);
            const float scale = 44.0f * timeline_zoom_ / std::max(region.w, region.h);
            const ImVec2 half{region.w * scale / 2, region.h * scale / 2};
            ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture)),
                {center.x - half.x, center.y - half.y}, {center.x + half.x, center.y + half.y},
                {region.x / texture->w, region.y / texture->h},
                {(region.x + region.w) / texture->w, (region.y + region.h) / texture->h});
        } catch (const std::exception&) {
            ImGui::GetWindowDrawList()->AddText({center.x - 4, center.y - 6},
                ImGui::GetColorU32(ImGuiCol_TextDisabled), "!");
        }
    });
    if (selected) {
        timeline_selection_.clear();
        if (ImGui::GetIO().KeyShift) {
            for (auto index = std::min(frame_, *selected); index <= std::max(frame_, *selected); ++index)
                timeline_selection_.insert(animation.frames[index].id);
        }
        frame_ = *selected;
        box_ = 0;
        playing_ = false;
        box_start_.reset();
        box_edit_.reset();
    }
    if (timeline_selection_.size() < 2 || playing_) return;
    ImGui::Text("%zu frames selected", timeline_selection_.size());
    const auto apply = [&](auto edit) {
        for (auto& frame : animation.frames)
            if (timeline_selection_.contains(frame.id)) edit(frame);
    };
    ImGui::SetNextItemWidth(110);
    if (ImGui::InputInt("Batch ticks", &batch_ticks_)) batch_ticks_ = std::clamp(batch_ticks_, 1, 600);
    ImGui::SameLine();
    if (ImGui::Button("Apply timing")) apply([&](auto& frame) { frame.ticks = batch_ticks_; });
    int origin[]{batch_origin_x_, batch_origin_y_};
    ImGui::SetNextItemWidth(170);
    if (ImGui::InputInt2("Batch origin", origin)) {
        batch_origin_x_ = std::clamp(origin[0], -16384, 16384);
        batch_origin_y_ = std::clamp(origin[1], -16384, 16384);
    }
    ImGui::SameLine();
    if (ImGui::Button("Apply origin")) apply([&](auto& frame) {
        frame.origin_x = batch_origin_x_;
        frame.origin_y = batch_origin_y_;
    });
    ImGui::BeginDisabled(copied_boxes_.empty());
    if (ImGui::Button("Copy clipboard boxes to frames")) ImGui::OpenPopup("Apply collision boxes");
    ImGui::EndDisabled();
    if (ImGui::BeginPopupModal("Apply collision boxes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Replace the collision boxes on %zu selected frames with the copied boxes?", timeline_selection_.size());
        if (studio_ui::action("Replace boxes")) {
            apply([&](auto& frame) {
                frame.boxes = copied_boxes_;
                for (auto& box : frame.boxes) box.id = new_object_id();
            });
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void CharacterEditor::draw_frame_canvas(Animation& animation, const SpriteAppearance& appearance,
    const std::filesystem::path& manifest) {
    auto& frame = animation.frames[frame_];
    const auto& colors = studio_ui::distinct_boxes() ? distinct_box_colors : box_colors;
    ImGui::Checkbox("Draw boxes", &drawing_);
    ImGui::SameLine();
    int category = static_cast<int>(draw_kind_);
    ImGui::SetNextItemWidth(ImGui::CalcTextSize("Throw").x + ImGui::GetFrameHeight() + 14);
    if (ImGui::Combo("Brush", &category, box_names.data(), box_names.size())) {
        draw_kind_ = static_cast<BoxKind>(category);
    }
    const auto timeline_height = 68 * timeline_zoom_ + 46 + ImGui::GetFrameHeightWithSpacing();
    const float viewport_height = std::clamp(ImGui::GetContentRegionAvail().y - timeline_height,
        118.0f, 620.0f * ImGui::GetStyle().FontScaleMain);
    const bool compact_row = ImGui::GetContentRegionAvail().x > 500 * ImGui::GetStyle().FontScaleMain;
    if (compact_row) ImGui::SameLine();
    ImGui::SetNextItemWidth(110);
    if (ImGui::SliderFloat("Zoom", &zoom_, 0.05f, 4.0f, "%.2fx")) auto_fit_ = false;
    ImGui::SameLine();
    if (ImGui::Button("Fit")) {
        auto_fit_ = true;
        fit_requested_ = true;
    }
    const auto viewport_width = ImGui::GetContentRegionAvail().x;
    const std::array viewport_size{viewport_width, viewport_height};
    if (std::exchange(fit_requested_, false) || (auto_fit_ && fitted_size_ != viewport_size)) {
        fitted_size_ = viewport_size;
        pan_ = {};
        zoom_ = 1.0f;
        if (!frame.sprite.empty()) {
            try {
                const auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, frame.sprite)));
                const auto region = sprite_region(frame, *texture);
                const auto sprite = place_sprite(frame, appearance, region, 0, 0, true);
                zoom_ = std::clamp(std::min(viewport_width * 0.86f / sprite.width,
                    viewport_height * 0.86f / sprite.height), 0.05f, 4.0f);
                pan_[0] = -(sprite.left + sprite.width / 2) * zoom_;
                pan_[1] = -viewport_height * 0.28f + (sprite.top - sprite.height / 2) * zoom_;
            } catch (const std::exception& failure) {
                diagnostic_ = failure.what();
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("View options")) ImGui::OpenPopup("View options");
    if (ImGui::BeginPopup("View options")) {
        ImGui::Checkbox("Onion skin", &onion_skin_);
        ImGui::Checkbox("Checkerboard", &checkerboard_);
        ImGui::Checkbox("Label selected collision box", &collision_labels_);
        ImGui::SetNextItemWidth(76);
        if (ImGui::InputInt("Snap pixels", &snap_pixels_, 0)) snap_pixels_ = std::clamp(snap_pixels_, 1, 64);
        ImGui::SliderFloat("Box fill opacity", &box_opacity_, 0, .6f, "%.2f");
        ImGui::SeparatorText("Collision box visibility");
        for (std::size_t i = 0; i < box_names.size(); ++i) ImGui::Checkbox(box_names[i], &visible_boxes_[i]);
        ImGui::EndPopup();
    }

    std::string error;
    {
        const Canvas canvas(viewport_height, zoom_, pan_);
        const bool start_box = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Middle) && !box_start_ && !box_edit_) {
            auto_fit_ = false;
            const auto delta = ImGui::GetIO().MouseDelta;
            pan_[0] += delta.x;
            pan_[1] += delta.y;
        }
        studio_ui::tooltip("Middle-drag to pan. Use Fit to recenter.");
        for (float y = canvas.min.y; checkerboard_ && y < canvas.max.y; y += 16) {
            for (float x = canvas.min.x; x < canvas.max.x; x += 16) {
                if ((static_cast<int>((y - canvas.min.y) / 16) + static_cast<int>((x - canvas.min.x) / 16)) % 2 == 0) {
                    canvas.draw->AddRectFilled({x, y}, {x + 16, y + 16}, IM_COL32(29, 31, 37, 255));
                }
            }
        }
        canvas.draw->AddLine({canvas.min.x, canvas.origin.y}, {canvas.max.x, canvas.origin.y}, IM_COL32(86, 91, 104, 255));
        canvas.draw->AddLine({canvas.origin.x, canvas.min.y}, {canvas.origin.x, canvas.max.y}, IM_COL32(86, 91, 104, 255));
        const auto draw_sprite = [&](const AnimationFrame& pose, ImU32 tint) {
            if (pose.sprite.empty()) return;
            try {
                auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, pose.sprite)));
                canvas.sprite(pose, appearance, sprite_region(pose, *texture), texture, 0, 0, true, tint);
            } catch (const std::exception& failure) {
                error = failure.what();
            }
        };
        if (onion_skin_ && !playing_) {
            if (frame_ > 0) draw_sprite(animation.frames[frame_ - 1], IM_COL32(115, 174, 255, 95));
            if (frame_ + 1 < animation.frames.size()) draw_sprite(animation.frames[frame_ + 1], IM_COL32(255, 139, 154, 78));
        }
        draw_sprite(frame, IM_COL32_WHITE);
        for (std::size_t i = 0; i < frame.boxes.size(); ++i) {
            const auto& box = frame.boxes[i];
            const auto kind = static_cast<std::size_t>(box.kind);
            if (visible_boxes_[kind]) {
                const auto world = place_box(box.rect, {}, {}, true);
                canvas.box(world, colors[kind], box_ == i, box_opacity_);
                if (collision_labels_ && box_ == i) {
                    const auto at = canvas.point(pixels(world.left), pixels(world.top));
                    canvas.draw->AddText({at.x, at.y - ImGui::GetTextLineHeight()}, colors[kind], box_names[kind]);
                }
                if (!drawing_ && !playing_ && box_ == i) {
                    for (auto x : {world.left, world.right}) for (auto y : {world.top, world.bottom}) {
                        const auto at = canvas.point(pixels(x), pixels(y));
                        canvas.draw->AddRectFilled({at.x - 3, at.y - 3}, {at.x + 3, at.y + 3}, colors[kind]);
                    }
                }
            }
        }
        canvas.draw->AddCircleFilled(canvas.origin, 3, IM_COL32(236, 240, 247, 255));

        if (!drawing_ || playing_) {
            box_start_.reset();
        } else {
            const auto mouse = ImGui::GetIO().MousePos;
            const auto bounded = ImVec2(std::clamp(mouse.x, canvas.min.x, canvas.max.x),
                std::clamp(mouse.y, canvas.min.y, canvas.max.y));
            if (start_box) {
                box_start_ = {bounded.x, bounded.y};
            }
            if (box_start_) {
                const auto start = *box_start_;
                const auto color = colors[static_cast<std::size_t>(draw_kind_)];
                canvas.draw->AddRect({std::min(start[0], bounded.x), std::min(start[1], bounded.y)},
                    {std::max(start[0], bounded.x), std::max(start[1], bounded.y)}, color);
                if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) || !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    const int limit = draw_kind_ == BoxKind::Push ? 128 : 4096;
                    if (frame.boxes.size() < 64 && std::abs(start[0] - bounded.x) > 2 &&
                        std::abs(start[1] - bounded.y) > 2) {
                        auto snap = [limit, step = snap_pixels_](float value) {
                            return std::clamp(static_cast<int>(std::lround(value / step)) * step, -limit, limit);
                        };
                        const auto a = canvas.point(0, 0);
                        const int x = snap((std::min(start[0], bounded.x) - a.x) / zoom_);
                        const int y = snap((a.y - std::max(start[1], bounded.y)) / zoom_);
                        const int w = std::max(1, snap(std::abs(start[0] - bounded.x) / zoom_));
                        const int h = std::max(1, snap(std::abs(start[1] - bounded.y) / zoom_));
                        frame.boxes.push_back({new_object_id(), draw_kind_, {x, y, w, h}});
                        box_ = frame.boxes.size() - 1;
                    }
                    box_start_.reset();
                }
            }
        }
        if (drawing_ || playing_) box_edit_.reset();
        else {
            const auto mouse = ImGui::GetMousePos();
            if (start_box) {
                for (std::size_t reverse = frame.boxes.size(); reverse > 0; --reverse) {
                    const auto index = reverse - 1;
                    const auto& box = frame.boxes[index];
                    if (!visible_boxes_[static_cast<std::size_t>(box.kind)]) continue;
                    const auto world = place_box(box.rect, {}, {}, true);
                    const auto top_left = canvas.point(pixels(world.left), pixels(world.top));
                    const auto bottom_right = canvas.point(pixels(world.right), pixels(world.bottom));
                    int corner = -1;
                    if (index == box_) {
                        for (int c = 0; c < 4; ++c) {
                            const float x = c & 1 ? bottom_right.x : top_left.x;
                            const float y = c & 2 ? bottom_right.y : top_left.y;
                            if (std::abs(mouse.x - x) <= 6 && std::abs(mouse.y - y) <= 6) corner = c;
                        }
                    }
                    const bool inside = mouse.x >= top_left.x && mouse.x <= bottom_right.x &&
                        mouse.y >= top_left.y && mouse.y <= bottom_right.y;
                    if (corner >= 0 || inside) {
                        box_ = index;
                        box_edit_ = BoxEdit{box.id, box.rect, {mouse.x, mouse.y}, corner};
                        break;
                    }
                }
            }
            if (box_edit_) {
                const auto selected = std::ranges::find(frame.boxes, box_edit_->id, &CollisionBox::id);
                if (selected == frame.boxes.end()) box_edit_.reset();
                else {
                    const auto edit = *box_edit_;
                    const auto snap = [step = snap_pixels_](float value) {
                        return static_cast<int>(std::lround(value / step)) * step;
                    };
                    const auto dx = snap((mouse.x - edit.start[0]) / zoom_);
                    const auto dy = snap((edit.start[1] - mouse.y) / zoom_);
                    const int limit = selected->kind == BoxKind::Push ? 128 : 4096;
                    Rect rect = edit.original;
                    if (edit.corner < 0) {
                        rect.x = std::clamp(rect.x + dx, -limit, limit);
                        rect.y = std::clamp(rect.y + dy, -limit, limit);
                    } else {
                        if (edit.corner & 1) rect.width = std::clamp(rect.width + dx, 1, limit);
                        else {
                            const auto change = std::clamp(dx, std::max(-limit - rect.x, rect.width - limit),
                                std::min(limit - rect.x, rect.width - 1));
                            rect.x += change;
                            rect.width -= change;
                        }
                        if (!(edit.corner & 2)) rect.height = std::clamp(rect.height + dy, 1, limit);
                        else {
                            const auto change = std::clamp(dy, std::max(-limit - rect.y, rect.height - limit),
                                std::min(limit - rect.y, rect.height - 1));
                            rect.y += change;
                            rect.height -= change;
                        }
                    }
                    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                        selected->rect = rect;
                        box_edit_.reset();
                    } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) box_edit_.reset();
                    else canvas.box(place_box(rect, {}, {}, true), colors[static_cast<std::size_t>(selected->kind)],
                        true, box_opacity_);
                }
            }
        }
    }
    if (!error.empty()) {
        ImGui::TextWrapped("%s", error.c_str());
    }
}

void CharacterEditor::draw_movement(const Project& project, const std::filesystem::path& manifest, unsigned ticks) {
    ImGui::Text("Player 1: %s", project.characters[selected_].name.c_str());
    pick_character("Player 2", project.characters, dummy_);
    if (ImGui::Button("Start / reset preview") || (match_ && match_->tick_rate() != project.game.tick_rate)) {
        auto characters = std::array{project.standards.resolve(project.characters[selected_]),
            project.standards.resolve(project.characters[dummy_])};
        for (auto& character : characters) {
            character.script.enabled = false;
            for (auto& attack : character.attacks) {
                attack.enabled = false;
            }
        }
        match_.emplace(std::move(characters), rules_, 1, Stage{}, project.actions, project.game.tick_rate);
        input_.configure(project.actions);
        match_paused_ = false;
        last_marker_.clear();
        input_.clear();
    }
    if (!match_) {
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button(match_paused_ ? "Resume" : "Pause")) {
        match_paused_ = !match_paused_;
    }
    ImGui::SameLine();
    const bool step = ImGui::Button("Step tick");
    ImGui::SameLine();
    ImGui::Checkbox("Overlay boxes", &show_boxes_);
    preview_focused_ = window_focused_ && ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput;
    const auto steps = step ? 1u : (match_paused_ || !preview_focused_ ? 0u : ticks);
    for (unsigned tick = 0; tick < steps; ++tick) {
        const auto events = match_->step(input_.take());
        for (const auto& event : events.entries()) {
            if (event.kind == EventKind::AnimationMarker) {
                last_marker_ = "P" + std::to_string(event.actor) + ": " + event.marker;
            }
        }
    }

    std::string error;
    {
        const float scale = std::max(0.01f, ImGui::GetContentRegionAvail().x / 980.0f);
        const Canvas canvas(230, scale);
        for (std::size_t i = 0; i < match_->state().fighters.size(); ++i) {
            const auto& actor = match_->state().fighters[i];
            const auto* frame = match_->frame(i);
            bool rendered = false;
            if (frame && !frame->sprite.empty()) {
                try {
                    auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, frame->sprite)));
                    canvas.sprite(*frame, match_->character(i).sprite_appearance, sprite_region(*frame, *texture), texture,
                        pixels(actor.x), pixels(actor.y), actor.face_right);
                    rendered = true;
                } catch (const std::exception& failure) {
                    error = failure.what();
                }
            }
            if (!rendered) {
                const int height = actor.motion == Motion::Crouch ? 42 : 80;
                canvas.box(place_box({-12, 0, 24, height}, actor.x, actor.y, actor.face_right),
                    i == 0 ? box_colors[1] : box_colors[0], true);
            }
            if (show_boxes_ && frame) {
                for (const auto& box : frame->boxes) {
                    canvas.box(place_box(box.rect, actor.x, actor.y, actor.face_right),
                        box_colors[static_cast<std::size_t>(box.kind)]);
                }
            }
            const auto p = canvas.point(pixels(actor.x), pixels(actor.y));
            canvas.draw->AddCircleFilled(p, 3, IM_COL32(235, 239, 248, 255));
        }
    }
    if (!error.empty()) {
        ImGui::TextWrapped("%s", error.c_str());
    }
    const auto& state = match_->state();
    ImGui::Text("Tick %llu", static_cast<unsigned long long>(state.tick));
    for (std::size_t i = 0; i < state.fighters.size(); ++i) {
        const auto& actor = state.fighters[i];
        ImGui::Text("P%zu  %s  X %.2f  Y %.2f   %s%s%s%s", i + 1,
            motion_names[static_cast<std::size_t>(actor.motion)].data(), pixels(actor.x), pixels(actor.y),
            actor.input.held().has(Control::Light) ? "L " : "",
            actor.input.held().has(Control::Medium) ? "M " : "",
            actor.input.held().has(Control::Heavy) ? "H " : "",
            actor.input.held().has(Control::Special) ? "S" : "");
    }
    ImGui::TextUnformatted(last_marker_.c_str());
}

void CharacterEditor::draw_actions(Project& project) {
    auto& actions = project.actions;
    if (actions.empty()) {
        ImGui::TextWrapped("The project uses the default Light, Medium, Heavy and Special layout.");
        const auto start = [&](std::size_t count) {
            static constexpr std::array names{"Light", "Medium", "Heavy", "Special", "Extra 1", "Extra 2"};
            static constexpr std::array first{"F", "G", "H", "J", "K", "L"};
            static constexpr std::array second{"Keypad 1", "Keypad 2", "Keypad 3", "Keypad 4", "Keypad 5", "Keypad 6"};
            static constexpr std::array pad{"west", "north", "east", "south", "leftshoulder", "rightshoulder"};
            for (std::size_t index = 0; index < count; ++index) {
                auto id = index < action_names.size() ? std::string(action_names[index]) : new_object_id();
                actions.push_back({std::move(id), names[index], {first[index], second[index]}, pad[index]});
            }
        };
        if (ImGui::Button("Three buttons")) start(3);
        ImGui::SameLine();
        if (ImGui::Button("Four buttons")) start(4);
        ImGui::SameLine();
        if (ImGui::Button("Six buttons")) start(6);
        ImGui::SameLine();
        if (ImGui::Button("Custom layout")) actions.push_back({new_object_id(), "Action"});
    }
    if (!actions.empty() && actions.size() < action_capacity && ImGui::Button("Add action"))
        actions.push_back({new_object_id(), "Action " + std::to_string(actions.size() + 1)});
    for (auto action = actions.begin(); action != actions.end();) {
        ImGui::PushID(action->id.c_str());
        bool remove = false;
        const auto label = action->name.substr(0, action->name.find("##")) + "###Action";
        if (ImGui::CollapsingHeader(label.c_str())) {
            ImGui::InputText("Name", &action->name);
            ImGui::InputText("P1 default key", &action->keys[0]);
            ImGui::InputText("P2 default key", &action->keys[1]);
            ImGui::InputText("Default gamepad button", &action->button);
            ImGui::TextWrapped("ID %s", action->id.c_str());
            const bool referenced = std::ranges::any_of(project.characters, [&](const Character& character) {
                return std::ranges::any_of(character.commands, [&](const Command& command) {
                    return std::ranges::find(command.actions, action->id) != command.actions.end() ||
                        std::ranges::find(command.sequence, action->id) != command.sequence.end();
                });
            }) || std::ranges::any_of(project.characters, [&](const Character& character) {
                return std::ranges::any_of(character.gameplay.transitions, [&](const StateTransition& rule) {
                    return rule.action == action->id;
                });
            });
            ImGui::BeginDisabled(referenced || actions.size() == 1);
            remove = ImGui::Button("Remove action");
            ImGui::EndDisabled();
        }
        ImGui::PopID();
        action = remove ? actions.erase(action) : std::next(action);
    }
}

void CharacterEditor::draw_controls(const InputLayout& actions) {
    constexpr const char* policies[] = {"Neutral", "Left / Down wins", "Right / Up wins"};
    int horizontal = static_cast<int>(rules_.horizontal);
    int vertical = static_cast<int>(rules_.vertical);
    if (ImGui::Combo("Opposite horizontal inputs", &horizontal, policies, 3)) {
        rules_.horizontal = static_cast<Opposites>(horizontal);
    }
    if (ImGui::Combo("Opposite vertical inputs", &vertical, policies, 3)) {
        rules_.vertical = static_cast<Opposites>(vertical);
    }
    ImGui::TextWrapped("Select a mapping and press a key or gamepad button. Escape cancels. Reset the preview to apply opposite-input policy changes.");
    if (input_.capturing()) {
        ImGui::TextUnformatted("Waiting for a key or gamepad button...");
    }
    if (ImGui::BeginTable("Bindings", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableSetupColumn("Action");
        ImGui::TableSetupColumn("Player 1");
        ImGui::TableSetupColumn("Player 2");
        ImGui::TableHeadersRow();
        const auto count = actions.empty() ? control_names.size() : direction_count + actions.size();
        for (std::size_t row = 0; row < count; ++row) {
            const bool fixed = actions.empty() || row < direction_count;
            const auto control = fixed ? row :
                static_cast<std::size_t>(*find_action(actions, actions[row - direction_count].id));
            ImGui::PushID(static_cast<int>(control));
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(fixed ? control_names[control] : actions[row - direction_count].name.c_str());
            for (std::size_t player = 0; player < input_.keys.size(); ++player) {
                ImGui::PushID(static_cast<int>(player));
                ImGui::TableSetColumnIndex(static_cast<int>(player + 1));
                const auto key = SDL_GetScancodeName(input_.keys[player][control]);
                const auto button = SDL_GetGamepadStringForButton(input_.buttons[player][control]);
                if (ImGui::Button((std::string(key ? key : "?") + " / " + (button ? button : "?")).c_str())) {
                    input_.capture(player, control);
                }
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}
}
