#pragma once
#include "core/tick_clock.hpp"
#include "editors/combat_editor.hpp"
#include "platform/local_input.hpp"
#include "platform/sprites.hpp"
#include "project/project.hpp"

#include <optional>

namespace firstframe {

class CharacterEditor {
public:
    explicit CharacterEditor(SDL_Renderer* renderer) : sprites_(renderer), combat_(renderer) {}
    void reset();
    void event(const SDL_Event& event);
    void draw(Project& project, const std::filesystem::path& manifest, unsigned ticks);
    void inspector(Project& project, const std::filesystem::path& manifest);
    void refresh();
    void select(std::size_t character);
    void select_stage(std::size_t stage);
    void play();
    std::size_t selected() const { return selected_; }
    bool editing_frame() const { return animation_active_; }
    void use_sprite(Project& project, const std::filesystem::path& manifest, const std::string& path);

private:
    void draw_character(Project& project);
    void draw_animation(Character& character, const std::filesystem::path& manifest, unsigned ticks);
    Animation& selected_animation(Character& character);
    void slice_sheet(Animation& animation, const std::filesystem::path& manifest);
    void draw_frame_properties(AnimationFrame& frame, SpriteAppearance& appearance, const std::filesystem::path& manifest);
    void draw_timeline(Animation& animation, const std::filesystem::path& manifest);
    void draw_frame_canvas(AnimationFrame& frame, const SpriteAppearance& appearance,
        const std::filesystem::path& manifest);
    void draw_movement(const Project& project, const std::filesystem::path& manifest, unsigned ticks);
    void draw_controls(const InputLayout& actions);
    void draw_actions(Project& project);

    SpriteCache sprites_;
    LocalInput input_;
    CombatEditor combat_;
    std::optional<Match> match_;
    std::size_t selected_ = 0, dummy_ = 0, motion_ = 0, frame_ = 0, box_ = 0;
    std::optional<std::array<float, 2>> box_start_;
    std::vector<CollisionBox> copied_boxes_;
    std::string source_file_, diagnostic_, last_marker_;
    std::string custom_animation_;
    int sheet_columns_ = 1, sheet_rows_ = 1, sheet_frames_ = 1;
    std::uint64_t play_tick_ = 0;
    float zoom_ = 1.0f;
    bool playing_ = false, drawing_ = false, show_boxes_ = true;
    bool animation_active_ = false, open_animation_ = false, open_stages_ = false, play_requested_ = false;
    bool preview_focused_ = false, match_paused_ = false, window_focused_ = true;
    std::array<bool, 4> visible_boxes_{true, true, true, true};
    BoxKind draw_kind_ = BoxKind::Hurt;
    InputRules rules_{};
};
}
