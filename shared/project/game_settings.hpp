#pragma once
#include "core/tick_clock.hpp"
#include "simulation/stage.hpp"
#include "simulation/tag_team.hpp"
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace firstframe {
enum class TextureFilter { Linear, Nearest };
enum class DisplayScaling { Fit, Integer, Stretch, Fill };
inline constexpr std::array<std::string_view, 2> filter_names{"Linear", "Nearest"};
inline constexpr std::array<std::string_view, 4> scaling_names{"Fit", "Integer", "Stretch", "Fill"};

struct DisplaySettings {
    int render_width = 1920, render_height = 1080;
    int window_width = 1280, window_height = 720;
    int aspect_width = 16, aspect_height = 9;
    TextureFilter pixel_filter = TextureFilter::Nearest, art_filter = TextureFilter::Linear;
    DisplayScaling scaling = DisplayScaling::Fit;
    bool fullscreen = false;
    int logical_width() const { return (540 * aspect_width + aspect_height / 2) / aspect_height; }
    bool operator==(const DisplaySettings&) const = default;
};

struct GameSettings {
    DisplaySettings display;
    unsigned tick_rate = simulation_hz;
    int round_seconds = -1, rounds_to_win = 1;
    bool show_menu = false, show_hud = true, show_stage = true, show_hints = true, hit_effects = false;
    std::string title, start_label = "Start match", quit_label = "Exit";
    std::array<std::uint8_t, 3> menu_background{20, 22, 29}, menu_accent{103, 172, 238};
    std::vector<std::string> roster, stages;
    int music_volume = 70, effects_volume = 85;
    std::string hit_sound, block_sound;
    TagRules tag;
    bool operator==(const GameSettings&) const = default;
    Stage match_stage(Stage stage) const {
        if (round_seconds >= 0) stage.round_seconds = round_seconds;
        return stage;
    }
};
}
