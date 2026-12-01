#include "editors/character_editor.hpp"
#include "editors/frame_timeline.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <stdexcept>
#include <utility>

namespace firstframe {
namespace {

constexpr std::array<const char*, 4> box_names{"Hit", "Hurt", "Push", "Throw"};
constexpr std::array<ImU32, 4> box_colors{
    IM_COL32(240, 83, 86, 255), IM_COL32(92, 176, 255, 255), IM_COL32(241, 189, 74, 255),
    IM_COL32(192, 106, 255, 255)
};

float pixels(Fixed value) {
    return static_cast<float>(value.bits()) / Fixed::scale;
}

struct Canvas {
    ImDrawList* draw;
    ImVec2 min, max, origin;
    float scale;

    ImVec2 point(float x, float y) const { return {origin.x + x * scale, origin.y - y * scale}; }
    explicit Canvas(float height, float zoom)
        : draw(ImGui::GetWindowDrawList()), min(ImGui::GetCursorScreenPos()),
          max(min.x + std::max(ImGui::GetContentRegionAvail().x, 1.0f), min.y + height),
          origin((min.x + max.x) / 2, min.y + height * 0.78f), scale(zoom) {
        ImGui::InvisibleButton("Canvas", {max.x - min.x, height});
        draw->PushClipRect(min, max, true);
        draw->AddRectFilled(min, max, IM_COL32(20, 25, 33, 255));
        draw->AddLine({min.x, origin.y}, {max.x, origin.y}, IM_COL32(77, 89, 106, 255));
    }
    ~Canvas() { draw->PopClipRect(); }

    void box(WorldRect rect, ImU32 color, bool highlight = false) const {
        const auto top_left = point(pixels(rect.left), pixels(rect.top));
        const auto bottom_right = point(pixels(rect.right), pixels(rect.bottom));
        draw->AddRectFilled(top_left, bottom_right, (color & 0x00ffffff) | 0x28000000);
        draw->AddRect(top_left, bottom_right, color, 0, highlight ? 3.0f : 1.0f);
    }

    void sprite(const AnimationFrame& frame, const SpriteAppearance& appearance,
        const SDL_FRect& region, SDL_Texture* texture,
        float x, float y, bool face_right) const {
        const auto placed = place_sprite(frame, appearance, region, x, y, face_right);
        const ImVec2 uv0{(placed.flipped ? region.x + region.w : region.x) / texture->w, region.y / texture->h};
        const ImVec2 uv1{(placed.flipped ? region.x : region.x + region.w) / texture->w,
            (region.y + region.h) / texture->h};
        draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture)),
            point(placed.left, placed.top), point(placed.left + placed.width, placed.top - placed.height), uv0, uv1);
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

void edit_fixed(const char* label, Fixed& value, float min, float max) {
    auto number = pixels(value);
    if (ImGui::DragFloat(label, &number, 0.025f, min, max, "%.3f", ImGuiSliderFlags_AlwaysClamp) &&
        std::isfinite(number)) {
        value = Fixed::raw(static_cast<std::int32_t>(std::lround(static_cast<double>(number) * Fixed::scale)));
    }
}

std::uint64_t frame_start(const Animation& animation, std::size_t frame) {
    std::uint64_t start = 0;
    for (std::size_t i = 0; i < frame; ++i) {
        start += animation.frames[i].ticks;
    }
    return start;
}

void edit_rect(Rect& rect, int limit, bool source) {
    int values[] = {rect.x, rect.y, rect.width, rect.height};
    if (ImGui::InputInt4("X / Y / W / H", values)) {
        const int low = source ? 0 : -limit;
        const int size_min = source ? 0 : 1;
        rect = {std::clamp(values[0], low, limit), std::clamp(values[1], low, limit),
            std::clamp(values[2], size_min, limit), std::clamp(values[3], size_min, limit)};
    }
}
}

void CharacterEditor::reset() {
    sprites_.clear();
    combat_.reset();
    match_.reset();
    selected_ = dummy_ = motion_ = frame_ = box_ = 0;
    play_tick_ = 0;
    playing_ = drawing_ = match_paused_ = preview_focused_ = false;
    animation_active_ = open_animation_ = open_stages_ = play_requested_ = false;
    box_start_.reset();
    copied_boxes_.clear();
    custom_animation_.clear();
    source_file_.clear();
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
    playing_ = false;
    box_start_.reset();
    open_animation_ = true;
}

void CharacterEditor::select_stage(std::size_t stage) {
    combat_.select_stage(stage);
    open_stages_ = true;
}

void CharacterEditor::play() { play_requested_ = true; }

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

void CharacterEditor::draw(Project& project, const std::filesystem::path& manifest, unsigned ticks) {
    sprites_.begin_frame();
    const bool was_focused = preview_focused_;
    preview_focused_ = false;
    animation_active_ = false;
    bool local_match_open = false;
    selected_ = project.characters.empty() ? 0 : std::min(selected_, project.characters.size() - 1);
    const auto tabs = ImGuiTabBarFlags_TabListPopupButton | ImGuiTabBarFlags_FittingPolicyScroll;
    if (ImGui::BeginTabBar("Character tools", tabs)) {
        if (ImGui::BeginTabItem("Characters")) {
            draw_character(project);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Project Settings")) {
            combat_.settings(project, manifest);
            ImGui::EndTabItem();
        }
        if (!project.characters.empty() && ImGui::BeginTabItem("Animation",
                nullptr, open_animation_ ? ImGuiTabItemFlags_SetSelected : 0)) {
            animation_active_ = true;
            draw_animation(project.characters[selected_], manifest, ticks);
            ImGui::EndTabItem();
        }
        open_animation_ = false;
        if (!project.characters.empty() && ImGui::BeginTabItem("Movement Preview")) {
            draw_movement(project, manifest, ticks);
            ImGui::EndTabItem();
        }
        const auto open_attack_editor = combat_.take_attack_editor_request();
        if (!project.characters.empty() && ImGui::BeginTabItem("Attacks", nullptr,
                open_attack_editor ? ImGuiTabItemFlags_SetSelected : 0)) {
            combat_.attacks(project.characters[selected_]);
            ImGui::EndTabItem();
        }
        if (!project.characters.empty() && ImGui::BeginTabItem("Commands")) {
            combat_.commands(project.characters[selected_], project.actions);
            ImGui::EndTabItem();
        }
        if (!project.characters.empty() && ImGui::BeginTabItem("Assignments")) {
            combat_.matrix(project.characters[selected_], project.actions);
            ImGui::EndTabItem();
        }
        if (!project.characters.empty() && ImGui::BeginTabItem("Gameplay")) {
            combat_.gameplay(project.characters[selected_], project.actions);
            ImGui::EndTabItem();
        }
        if (!project.characters.empty() && ImGui::BeginTabItem("Scripts")) {
            combat_.scripts(project.characters[selected_]);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Stages", nullptr, open_stages_ ? ImGuiTabItemFlags_SetSelected : 0)) {
            combat_.stages(project, manifest);
            ImGui::EndTabItem();
        }
        open_stages_ = false;
        if (!project.characters.empty() && ImGui::BeginTabItem("Local Match", nullptr,
                play_requested_ ? ImGuiTabItemFlags_SetSelected : 0)) {
            local_match_open = true;
            if (play_requested_) ImGui::SetWindowFocus();
            preview_focused_ = combat_.playtest(project, manifest, ticks, window_focused_, input_, rules_, play_requested_);
            play_requested_ = false;
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Actions")) {
            draw_actions(project);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Controls")) {
            input_.configure(project.actions);
            draw_controls(project.actions);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (!local_match_open) combat_.pause_audio();
    if (was_focused && !preview_focused_) {
        input_.clear();
    }
}

void CharacterEditor::draw_character(Project& project) {
    if (ImGui::Button("New character") && project.characters.size() < 128) {
        Character character;
        character.id = new_object_id();
        character.name = "Character " + std::to_string(project.characters.size() + 1);
        project.characters.push_back(std::move(character));
        selected_ = project.characters.size() - 1;
        motion_ = frame_ = box_ = 0;
        playing_ = false;
    }
    if (project.characters.empty()) {
        ImGui::TextWrapped("Create a character to edit movement and animation.");
        return;
    }
    if (pick_character("Character", project.characters, selected_)) {
        motion_ = frame_ = box_ = 0;
        playing_ = false;
    }
    auto& character = project.characters[selected_];
    ImGui::InputText("Character name", &character.name);
    ImGui::SeparatorText("Movement");
    edit_fixed("Forward / tick", character.movement.forward, 0, 64);
    edit_fixed("Backward / tick", character.movement.backward, 0, 64);
    edit_fixed("Jump / tick", character.movement.jump, 0, 64);
    edit_fixed("Gravity / tick", character.movement.gravity, 1.0f / Fixed::scale, 32);
}

Animation& CharacterEditor::selected_animation(Character& character) {
    const auto index = gameplay_index(character.custom_animations, custom_animation_);
    return index == no_attack ? character.animations[motion_] : character.custom_animations[index].clip;
}

void CharacterEditor::draw_animation(Character& character, const std::filesystem::path& manifest, unsigned ticks) {
    ImGui::TextUnformatted(character.name.c_str());
    const auto custom = gameplay_index(character.custom_animations, custom_animation_);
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
    if (character.custom_animations.size() < 256 && ImGui::Button("New custom animation")) {
        auto& clip = character.custom_animations.emplace_back();
        clip.id = new_object_id();
        clip.name = "Animation " + std::to_string(character.custom_animations.size());
        custom_animation_ = clip.id;
        frame_ = box_ = 0;
        playing_ = false;
    }
    if (const auto index = gameplay_index(character.custom_animations, custom_animation_); index != no_attack)
        ImGui::InputText("Animation name", &character.custom_animations[index].name);
    auto& animation = selected_animation(character);
    if (!animation.frames.empty()) frame_ = std::min(frame_, animation.frames.size() - 1);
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
    if (ImGui::Button("Duplicate frame") && animation.frames.size() < 256) {
        auto copy = animation.frames[frame_];
        copy.id = new_object_id();
        for (auto& box : copy.boxes) {
            box.id = new_object_id();
        }
        ++frame_;
        animation.frames.insert(animation.frames.begin() + frame_, std::move(copy));
    }
    ImGui::SameLine();
    if (ImGui::Button("Earlier") && frame_ > 0) {
        std::swap(animation.frames[frame_], animation.frames[frame_ - 1]);
        --frame_;
    }
    ImGui::SameLine();
    if (ImGui::Button("Later") && frame_ + 1 < animation.frames.size()) {
        std::swap(animation.frames[frame_], animation.frames[frame_ + 1]);
        ++frame_;
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove frame")) {
        animation.frames.erase(animation.frames.begin() + frame_);
        frame_ = animation.frames.empty() ? 0 : std::min(frame_, animation.frames.size() - 1);
        box_ = 0;
        ImGui::EndDisabled();
        return;
    }
    ImGui::EndDisabled();
    if (!playing_) slice_sheet(animation, manifest);
    draw_frame_canvas(animation.frames[frame_], character.sprite_appearance, manifest);
    draw_timeline(animation, manifest);
}

void CharacterEditor::inspector(Project& project, const std::filesystem::path& manifest) {
    if (!animation_active_ || selected_ >= project.characters.size()) return;
    auto& character = project.characters[selected_];
    auto& frames = selected_animation(character).frames;
    if (frame_ < frames.size()) {
        ImGui::SeparatorText("Animation frame");
        draw_frame_properties(frames[frame_], character.sprite_appearance, manifest);
    }
}

void CharacterEditor::slice_sheet(Animation& animation, const std::filesystem::path& manifest) {
    if (animation.frames[frame_].sprite.empty()) return;
    if (ImGui::Button("Slice sprite sheet")) ImGui::OpenPopup("Sprite sheet grid");
    if (!ImGui::BeginPopup("Sprite sheet grid")) return;
    ImGui::InputInt("Columns", &sheet_columns_);
    ImGui::InputInt("Rows", &sheet_rows_);
    ImGui::InputInt("Frames to append", &sheet_frames_);
    sheet_columns_ = std::clamp(sheet_columns_, 1, 256);
    sheet_rows_ = std::clamp(sheet_rows_, 1, 256);
    sheet_frames_ = std::clamp(sheet_frames_, 1, std::min(256, sheet_columns_ * sheet_rows_));
    if (ImGui::Button("Append frames") && animation.frames.size() + sheet_frames_ <= 256) {
        try {
            const auto& original = animation.frames[frame_];
            const auto asset = original.sprite;
            const int duration = original.ticks;
            const auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, asset)));
            if (texture->w % sheet_columns_ || texture->h % sheet_rows_)
                throw std::runtime_error("The image must divide evenly into the selected rows and columns.");
            const int width = texture->w / sheet_columns_;
            const int height = texture->h / sheet_rows_;
            const auto first = animation.frames.size();
            for (int index = 0; index < sheet_frames_; ++index) {
                auto& frame = animation.frames.emplace_back();
                frame.id = new_object_id();
                frame.sprite = asset;
                frame.source = {(index % sheet_columns_) * width, (index / sheet_columns_) * height, width, height};
                frame.origin_x = width / 2;
                frame.origin_y = height;
                frame.ticks = duration;
            }
            frame_ = first;
            box_ = 0;
            diagnostic_.clear();
            ImGui::CloseCurrentPopup();
        } catch (const std::exception& failure) {
            diagnostic_ = failure.what();
        }
    }
    if (!diagnostic_.empty()) ImGui::TextWrapped("%s", diagnostic_.c_str());
    ImGui::EndPopup();
}

void CharacterEditor::draw_frame_properties(AnimationFrame& frame, SpriteAppearance& appearance,
    const std::filesystem::path& manifest) {
    ImGui::BeginDisabled(playing_);
    ImGui::PushItemWidth(-104);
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
    ImGui::SetItemTooltip("Use this when the source art faces left. Fighters still turn to face their opponent.");

    ImGui::BeginDisabled(playing_);
    if (ImGui::CollapsingHeader("Sprite", ImGuiTreeNodeFlags_DefaultOpen)) {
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
            edit_rect(frame.source, 16384, true);
            int origin[] = {frame.origin_x, frame.origin_y};
            if (ImGui::InputInt2("Origin X / Y", origin)) {
                frame.origin_x = std::clamp(origin[0], -16384, 16384);
                frame.origin_y = std::clamp(origin[1], -16384, 16384);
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
            edit_rect(box.rect, box.kind == BoxKind::Push ? 128 : 4096, false);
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
    ImGui::SeparatorText("Timeline");
    const auto selected = frame_timeline(animation, frame_, playing_, [&](const AnimationFrame& frame, ImVec2 center) {
        if (frame.sprite.empty()) return;
        try {
            auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, frame.sprite)));
            const auto region = sprite_region(frame, *texture);
            const float scale = 36.0f / std::max(region.w, region.h);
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
        frame_ = *selected;
        box_ = 0;
        playing_ = false;
        box_start_.reset();
    }
}

void CharacterEditor::draw_frame_canvas(AnimationFrame& frame, const SpriteAppearance& appearance,
    const std::filesystem::path& manifest) {
    ImGui::Checkbox("Draw boxes", &drawing_);
    ImGui::SameLine();
    int category = static_cast<int>(draw_kind_);
    ImGui::SetNextItemWidth(100);
    if (ImGui::Combo("Brush", &category, box_names.data(), box_names.size())) {
        draw_kind_ = static_cast<BoxKind>(category);
    }
    const float viewport_height = std::clamp(ImGui::GetContentRegionAvail().y - 180.0f, 148.0f, 480.0f);
    ImGui::SetNextItemWidth(125);
    ImGui::SliderFloat("Zoom", &zoom_, 0.05f, 4.0f, "%.2fx");
    ImGui::SameLine();
    if (ImGui::Button("Fit")) {
        zoom_ = 1.0f;
        if (!frame.sprite.empty()) {
            try {
                const auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, frame.sprite)));
                const auto region = sprite_region(frame, *texture);
                const float art_scale = appearance.scale_percent / 100.0f;
                zoom_ = std::clamp(std::min(ImGui::GetContentRegionAvail().x / (region.w * art_scale * 1.2f),
                    viewport_height * 0.74f / (region.h * art_scale)), 0.05f, 4.0f);
            } catch (const std::exception& failure) {
                diagnostic_ = failure.what();
            }
        }
    }
    for (std::size_t i = 0; i < box_names.size(); ++i) {
        if (i != 0) {
            ImGui::SameLine();
        }
        ImGui::Checkbox(box_names[i], &visible_boxes_[i]);
    }

    std::string error;
    {
        const Canvas canvas(viewport_height, zoom_);
        for (float y = canvas.min.y; y < canvas.max.y; y += 16) {
            for (float x = canvas.min.x; x < canvas.max.x; x += 16) {
                if ((static_cast<int>((y - canvas.min.y) / 16) + static_cast<int>((x - canvas.min.x) / 16)) % 2 == 0) {
                    canvas.draw->AddRectFilled({x, y}, {x + 16, y + 16}, IM_COL32(29, 31, 37, 255));
                }
            }
        }
        canvas.draw->AddLine({canvas.min.x, canvas.origin.y}, {canvas.max.x, canvas.origin.y}, IM_COL32(86, 91, 104, 255));
        canvas.draw->AddLine({canvas.origin.x, canvas.min.y}, {canvas.origin.x, canvas.max.y}, IM_COL32(86, 91, 104, 255));
        if (!frame.sprite.empty()) {
            try {
                auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, frame.sprite)));
                canvas.sprite(frame, appearance, sprite_region(frame, *texture), texture, 0, 0, true);
            } catch (const std::exception& failure) {
                error = failure.what();
            }
        }
        for (std::size_t i = 0; i < frame.boxes.size(); ++i) {
            const auto& box = frame.boxes[i];
            const auto kind = static_cast<std::size_t>(box.kind);
            if (visible_boxes_[kind]) {
                canvas.box(place_box(box.rect, {}, {}, true), box_colors[kind], box_ == i);
            }
        }
        canvas.draw->AddCircleFilled(canvas.origin, 3, IM_COL32(236, 240, 247, 255));

        if (!drawing_ || playing_) {
            box_start_.reset();
        } else {
            const auto mouse = ImGui::GetIO().MousePos;
            const auto bounded = ImVec2(std::clamp(mouse.x, canvas.min.x, canvas.max.x),
                std::clamp(mouse.y, canvas.min.y, canvas.max.y));
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                box_start_ = {bounded.x, bounded.y};
            }
            if (box_start_) {
                const auto start = *box_start_;
                const auto color = box_colors[static_cast<std::size_t>(draw_kind_)];
                canvas.draw->AddRect({std::min(start[0], bounded.x), std::min(start[1], bounded.y)},
                    {std::max(start[0], bounded.x), std::max(start[1], bounded.y)}, color);
                if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) || !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    const int limit = draw_kind_ == BoxKind::Push ? 128 : 4096;
                    if (frame.boxes.size() < 64 && std::abs(start[0] - bounded.x) > 2 &&
                        std::abs(start[1] - bounded.y) > 2) {
                        auto snap = [limit](float value) {
                            return std::clamp(static_cast<int>(std::lround(value)), -limit, limit);
                        };
                        const auto a = canvas.point(0, 0);
                        const int x = snap((std::min(start[0], bounded.x) - a.x) / zoom_);
                        const int y = snap((a.y - std::max(start[1], bounded.y)) / zoom_);
                        const int w = std::clamp(static_cast<int>(std::lround(std::abs(start[0] - bounded.x) / zoom_)), 1, limit);
                        const int h = std::clamp(static_cast<int>(std::lround(std::abs(start[1] - bounded.y) / zoom_)), 1, limit);
                        frame.boxes.push_back({new_object_id(), draw_kind_, {x, y, w, h}});
                        box_ = frame.boxes.size() - 1;
                    }
                    box_start_.reset();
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
        auto characters = std::array{project.characters[selected_], project.characters[dummy_]};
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
