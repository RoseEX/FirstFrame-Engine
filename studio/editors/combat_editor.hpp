#pragma once
#include "platform/local_input.hpp"
#include "platform/match_view.hpp"
#include "platform/match_audio.hpp"
#include "project/project.hpp"

namespace firstframe {
enum class SettingsView { Project, Game, Export };

class CombatEditor {
public:
    explicit CombatEditor(SDL_Renderer* renderer) : view_(renderer) {}
    void reset();
    void attacks(Character& character, unsigned tick_rate);
    bool commands(Character& character, const InputLayout& layout, LocalInput& input);
    void cancel_command_recording() { capture_.reset(); }
    void matrix(Character& character, const InputLayout& layout);
    void gameplay(Character& character, const InputLayout& layout);
    void scripts(Character& character);
    void stages(Project& project, const std::filesystem::path& manifest);
    void settings(Project& project, const std::filesystem::path& manifest, SettingsView view);
    void select_stage(std::size_t stage) { stage_edit_ = stage_play_ = stage; }
    void invalidate_match() { match_.reset(); audio_.clear(); }
    void pause_audio() { audio_.pause(true); }
    bool take_attack_editor_request();
    struct AnimationRequest { Motion motion; std::string custom; };
    std::optional<AnimationRequest> take_animation_request();
    void select_playtest_character(std::size_t character) { players_[0][0] = character; }
    bool playtest(const Project& project, const std::filesystem::path& manifest, unsigned ticks,
        bool window_focused, LocalInput& input, InputRules rules, bool restart);

private:
    void show(const Match& match, const std::filesystem::path& manifest, bool map = false);
    void audio_asset(const char* label, std::string& asset, const std::filesystem::path& manifest);
    MatchView view_;
    MatchAudio audio_;
    std::optional<Match> match_;
    std::size_t attack_ = 0, command_ = 0, stage_edit_ = 0, stage_play_ = 0;
    AttackContext matrix_context_ = AttackContext::Standing;
    std::string matrix_state_;
    std::array<std::size_t, 4> gameplay_selection_{};
    bool open_attack_editor_ = false;
    std::optional<AnimationRequest> animation_request_;
    bool advanced_attack_view_ = false;
    int attack_template_ = 0;
    std::string new_attack_name_;
    struct CommandCapture {
        std::string character_id, command_id;
        std::vector<std::uint8_t> motion;
        std::vector<std::string> actions;
        InputBits previous = 0;
        std::uint8_t last_direction = 5;
    };
    std::optional<CommandCapture> capture_;
    TeamSelection players_{{{{0, 1, 2}}, {{1, 0, 2}}}};
    std::string background_source_, foreground_source_, audio_source_, destination_;
    std::string diagnostic_, export_status_, event_, command_event_, cancel_event_;
    std::string script_character_, script_diagnostic_;
    std::string script_search_;
    int script_template_ = 0;
    bool script_error_ = false, auto_indent_ = true;
    bool pause_ = false, boxes_ = true, command_debug_ = true, camera_preview_ = false;
};
}
