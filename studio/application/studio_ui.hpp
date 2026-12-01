#pragma once
#include <imgui.h>
#include <SDL3/SDL.h>
#include <filesystem>
#include <future>

namespace firstframe::studio_ui {
enum class Theme { Dark, Light, HighContrast };
enum class FileDialog { OpenProject, SaveProject, OpenPng };

struct Preferences {
    Theme theme = Theme::Dark;
    float scale = 1.0f;
    float font_size = 16.0f;
    int play_key = 0;
    bool tooltips = true;
    bool reduced_motion = false, distinct_boxes = false;
    ImVec4 accent{0.929f, 0.090f, 0.169f, 1};
};

void load_preferences(const std::filesystem::path& path, Preferences& preferences);
void save_preferences(const std::filesystem::path& path, const Preferences& preferences);
void configure_fonts();
void apply_theme(const Preferences& preferences, float dpi);
bool action(const char* label);
bool navigation_item(const char* label, bool selected);
void push_code_font();
void tooltip(const char* format, ...);
std::future<std::string> choose_file(FileDialog type);
bool reduced_motion();
bool distinct_boxes();
inline constexpr ImGuiKey play_keys[]{ImGuiKey_F5, ImGuiKey_F6, ImGuiKey_F7, ImGuiKey_F8};
inline constexpr const char* play_key_names[]{"F5", "F6", "F7", "F8"};
}
