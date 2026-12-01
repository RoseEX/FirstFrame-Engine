#pragma once
#include "core/tick_clock.hpp"
#include "editors/combat_editor.hpp"
#include "editors/sprite_sheet.hpp"
#include "editors/standards_editor.hpp"
#include "platform/local_input.hpp"
#include "platform/sprites.hpp"
#include "project/project.hpp"

#include <optional>
#include <future>

namespace firstframe {
enum class StudioPage {
    Overview, ProjectSettings, Standards, Export, Characters, Animation, Attacks, Commands,
    Assignments, Gameplay, Scripts, Stages, GameRules, LocalMatch, MovementPreview, Actions, Controls
};

class CharacterEditor {
public:
    explicit CharacterEditor(SDL_Renderer* renderer) : sprites_(renderer), combat_(renderer) {}
    void reset();
    void event(const SDL_Event& event);
    void draw(Project& project, const std::filesystem::path& manifest, unsigned ticks);
    void workspace_navigation();
    void navigate(StudioPage page);
    void search_editors() { open_palette_ = true; }
    void inspector(Project& project, const std::filesystem::path& manifest);
    void refresh();
    void select(std::size_t character);
    void select_stage(std::size_t stage);
    void play();
    void open_project_settings() { navigate(StudioPage::ProjectSettings); }
    void open_sprite_sheet(std::string asset = {});
    std::size_t selected() const { return selected_; }
    bool editing_frame() const { return animation_active_; }
    void use_sprite(Project& project, const std::filesystem::path& manifest, const std::string& path);

private:
    void draw_character(Project& project, const std::filesystem::path& manifest);
    void draw_animation(Character& character, const std::filesystem::path& manifest, unsigned ticks);
    Animation& selected_animation(Character& character);
    void slice_sheet(Animation& animation, const std::filesystem::path& manifest);
    void draw_frame_properties(AnimationFrame& frame, SpriteAppearance& appearance, const std::filesystem::path& manifest);
    void draw_timeline(Animation& animation, const std::filesystem::path& manifest);
    void draw_frame_canvas(Animation& animation, const SpriteAppearance& appearance,
        const std::filesystem::path& manifest);
    void draw_movement(const Project& project, const std::filesystem::path& manifest, unsigned ticks);
    void draw_controls(const InputLayout& actions);
    void draw_actions(Project& project);

    SpriteCache sprites_;
    LocalInput input_;
    CombatEditor combat_;
    StandardsEditor standards_;
    std::optional<Match> match_;
    std::size_t selected_ = 0, dummy_ = 0, motion_ = 0, frame_ = 0, box_ = 0;
    std::optional<std::array<float, 2>> box_start_;
    struct BoxEdit { std::string id; Rect original; std::array<float, 2> start; int corner; };
    std::optional<BoxEdit> box_edit_;
    std::vector<CollisionBox> copied_boxes_;
    std::string source_file_, diagnostic_, last_marker_;
    std::string custom_animation_;
    std::string timeline_key_;
    std::set<std::string> timeline_selection_;
    std::string character_name_;
    std::string character_sprite_, portrait_source_, wizard_diagnostic_;
    int starting_scale_ = 100;
    bool suggested_boxes_ = true;
    std::string navigation_query_;
    int archetype_ = 0;
    bool starter_attacks_ = true;
    SpriteSheetGrid sheet_grid_;
    std::future<std::string> sheet_picker_;
    std::string sheet_source_, sheet_error_;
    int sheet_start_ = 1, sheet_frames_ = 1, sheet_ticks_ = 6, sheet_pivot_ = 0;
    int sheet_origin_x_ = 0, sheet_origin_y_ = 0;
    bool sheet_requested_ = false, sheet_external_ = true, sheet_replace_blank_ = true;
    std::uint64_t play_tick_ = 0;
    float zoom_ = 1.0f;
    float timeline_zoom_ = 1.0f;
    int batch_ticks_ = 6, batch_origin_x_ = 0, batch_origin_y_ = 0;
    int snap_pixels_ = 1;
    bool onion_skin_ = false, checkerboard_ = true;
    bool collision_labels_ = true;
    bool fit_requested_ = false;
    bool auto_fit_ = true;
    std::array<float, 2> fitted_size_{};
    float box_opacity_ = .22f;
    std::array<float, 2> pan_{};
    bool playing_ = false, drawing_ = false, show_boxes_ = true;
    StudioPage page_ = StudioPage::Overview, last_edit_page_ = StudioPage::Overview;
    std::array<StudioPage, 5> last_pages_{StudioPage::Overview, StudioPage::Characters, StudioPage::Stages,
        StudioPage::GameRules, StudioPage::LocalMatch};
    bool animation_active_ = false, play_requested_ = false;
    bool open_palette_ = false, scroll_to_top_ = false;
    bool preview_focused_ = false, match_paused_ = false, window_focused_ = true;
    std::array<bool, 4> visible_boxes_{true, true, true, true};
    BoxKind draw_kind_ = BoxKind::Hurt;
    InputRules rules_{};
};
}
