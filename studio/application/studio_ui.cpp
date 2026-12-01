#include "application/studio_ui.hpp"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <fstream>
#include <iomanip>

namespace firstframe::studio_ui {
namespace {
ImFont* code_font = nullptr;
bool tooltips_enabled = true;
bool minimize_motion = false, use_distinct_boxes = false;

ImVec4 mix(ImVec4 a, ImVec4 b, float weight) {
    return {std::lerp(a.x, b.x, weight), std::lerp(a.y, b.y, weight), std::lerp(a.z, b.z, weight), 1};
}
}

void load_preferences(const std::filesystem::path& path, Preferences& preferences) {
    if (path.empty()) return;
    std::ifstream input(path);
    int theme = 0;
    Preferences loaded;
    if (input >> theme >> loaded.scale >> loaded.accent.x >> loaded.accent.y >> loaded.accent.z &&
        theme >= 0 && theme <= static_cast<int>(Theme::HighContrast) &&
        std::isfinite(loaded.scale) && loaded.scale >= .75f && loaded.scale <= 2.f &&
        std::clamp(loaded.accent.x, 0.f, 1.f) == loaded.accent.x &&
        std::clamp(loaded.accent.y, 0.f, 1.f) == loaded.accent.y &&
        std::clamp(loaded.accent.z, 0.f, 1.f) == loaded.accent.z) {
        loaded.theme = static_cast<Theme>(theme);
        float size = loaded.font_size;
        int key = loaded.play_key, tips = 1;
        if (input >> size >> key >> tips) {
            if (size >= 12 && size <= 26) loaded.font_size = size;
            if (key >= 0 && key < static_cast<int>(std::size(play_keys))) loaded.play_key = key;
            loaded.tooltips = tips != 0;
            int motion = 0, boxes = 0;
            if (input >> motion >> boxes) {
                loaded.reduced_motion = motion != 0;
                loaded.distinct_boxes = boxes != 0;
            }
        }
        preferences = loaded;
    }
}

void save_preferences(const std::filesystem::path& path, const Preferences& preferences) {
    if (path.empty()) return;
    std::ofstream output(path);
    output << std::setprecision(7) << static_cast<int>(preferences.theme) << ' ' << preferences.scale << ' '
        << preferences.accent.x << ' ' << preferences.accent.y << ' ' << preferences.accent.z << ' '
        << preferences.font_size << ' ' << preferences.play_key << ' ' << preferences.tooltips << ' '
        << preferences.reduced_motion << ' ' << preferences.distinct_boxes << '\n';
}

void configure_fonts() {
    auto& io = ImGui::GetIO();
    ImFont* text = nullptr;
#ifdef _WIN32
    // Load the installed system font without redistributing it.
    if (std::filesystem::is_regular_file("C:/Windows/Fonts/segoeui.ttf"))
        text = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", 16.0f);
#endif
    if (!text) text = io.Fonts->AddFontDefaultVector();
    io.FontDefault = text;
    code_font = io.Fonts->AddFontDefaultBitmap();
}

void apply_theme(const Preferences& preferences, float dpi) {
    tooltips_enabled = preferences.tooltips;
    minimize_motion = preferences.reduced_motion;
    use_distinct_boxes = preferences.distinct_boxes;
    auto& style = ImGui::GetStyle();
    style = ImGuiStyle{};
    const bool light = preferences.theme == Theme::Light;
    const bool high = preferences.theme == Theme::HighContrast;
    if (light) ImGui::StyleColorsLight(&style);
    else ImGui::StyleColorsDark(&style);
    style.FontSizeBase = preferences.font_size;
    style.FontScaleMain = preferences.scale;
    style.FontScaleDpi = dpi > 0 ? dpi : 1;
    style.WindowPadding = {14, 12};
    style.FramePadding = {10, 6};
    style.ItemSpacing = {9, 8};
    style.ItemInnerSpacing = {7, 5};
    style.WindowRounding = 7;
    style.ChildRounding = 6;
    style.FrameRounding = 5;
    style.GrabRounding = 4;
    style.TabRounding = 5;
    style.PopupRounding = 7;
    style.DockingSeparatorSize = 2;
    style.ScaleAllSizes(std::min(1.5f, preferences.scale));

    const ImVec4 background = light ? ImVec4{.92f, .92f, .93f, 1} : high ?
        ImVec4{0, 0, 0, 1} : ImVec4{.063f, .063f, .071f, 1};
    const ImVec4 panel = light ? ImVec4{.98f, .98f, .99f, 1} : high ?
        ImVec4{.06f, .06f, .07f, 1} : ImVec4{.094f, .094f, .110f, 1};
    const ImVec4 control = light ? ImVec4{.88f, .88f, .9f, 1} : high ?
        ImVec4{.15f, .15f, .17f, 1} : ImVec4{.145f, .145f, .169f, 1};
    const ImVec4 text = light ? ImVec4{.09f, .09f, .11f, 1} : ImVec4{.957f, .957f, .961f, 1};
    const ImVec4 subdued = light ? ImVec4{.36f, .36f, .40f, 1} : high ?
        ImVec4{.84f, .84f, .87f, 1} : ImVec4{.631f, .631f, .667f, 1};
    const auto selected = mix(control, preferences.accent, light ? .16f : .32f);
    const auto hovered = mix(control, text, .10f);
    auto& colors = style.Colors;
    colors[ImGuiCol_Text] = text;
    colors[ImGuiCol_TextDisabled] = subdued;
    colors[ImGuiCol_WindowBg] = panel;
    colors[ImGuiCol_ChildBg] = background;
    colors[ImGuiCol_PopupBg] = panel;
    colors[ImGuiCol_MenuBarBg] = background;
    colors[ImGuiCol_DockingEmptyBg] = background;
    colors[ImGuiCol_Border] = mix(panel, text, high ? .65f : .17f);
    colors[ImGuiCol_Separator] = colors[ImGuiCol_Border];
    colors[ImGuiCol_FrameBg] = control;
    colors[ImGuiCol_FrameBgHovered] = hovered;
    colors[ImGuiCol_FrameBgActive] = selected;
    colors[ImGuiCol_Button] = control;
    colors[ImGuiCol_ButtonHovered] = hovered;
    colors[ImGuiCol_ButtonActive] = selected;
    colors[ImGuiCol_Header] = selected;
    colors[ImGuiCol_HeaderHovered] = hovered;
    colors[ImGuiCol_HeaderActive] = mix(control, preferences.accent, .46f);
    colors[ImGuiCol_TitleBg] = background;
    colors[ImGuiCol_TitleBgActive] = control;
    colors[ImGuiCol_Tab] = background;
    colors[ImGuiCol_TabHovered] = hovered;
    colors[ImGuiCol_TabSelected] = selected;
    colors[ImGuiCol_TabDimmed] = background;
    colors[ImGuiCol_TabDimmedSelected] = control;
    colors[ImGuiCol_TabSelectedOverline] = preferences.accent;
    colors[ImGuiCol_TabDimmedSelectedOverline] = hovered;
    colors[ImGuiCol_CheckMark] = light ? mix(preferences.accent, text, .32f) : mix(preferences.accent, text, .37f);
    colors[ImGuiCol_CheckboxSelectedBg] = selected;
    colors[ImGuiCol_TextSelectedBg] = selected;
    colors[ImGuiCol_SliderGrab] = colors[ImGuiCol_CheckMark];
    colors[ImGuiCol_SliderGrabActive] = preferences.accent;
    colors[ImGuiCol_NavCursor] = high ? ImVec4{1, .84f, .22f, 1} : colors[ImGuiCol_CheckMark];
}

bool action(const char* label) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header));
    const bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor();
    return clicked;
}

bool navigation_item(const char* label, bool selected) {
    if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header));
    const bool clicked = ImGui::Button(label);
    if (selected) ImGui::PopStyleColor();
    return clicked;
}

void push_code_font() { ImGui::PushFont(code_font, 14); }
bool reduced_motion() { return minimize_motion; }
bool distinct_boxes() { return use_distinct_boxes; }

void tooltip(const char* format, ...) {
    if (!tooltips_enabled || !ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) return;
    va_list arguments;
    va_start(arguments, format);
    ImGui::SetTooltipV(format, arguments);
    va_end(arguments);
}

std::future<std::string> choose_file(FileDialog type) {
    static constexpr SDL_DialogFileFilter png{"PNG image", "png"}, project{"FirstFrame project", "ffproject"};
    auto result = std::make_unique<std::promise<std::string>>();
    auto future = result->get_future();
    const auto callback = [](void* data, const char* const* files, int) {
        const std::unique_ptr<std::promise<std::string>> reply(static_cast<std::promise<std::string>*>(data));
        try {
            reply->set_value(files && files[0] ? files[0] : "");
        } catch (...) {
            reply->set_exception(std::current_exception());
        }
    };
    auto* window = SDL_GetKeyboardFocus();
    if (type == FileDialog::SaveProject)
        SDL_ShowSaveFileDialog(callback, result.release(), window, &project, 1, nullptr);
    else SDL_ShowOpenFileDialog(callback, result.release(), window, type == FileDialog::OpenPng ? &png : &project,
        1, nullptr, false);
    return future;
}
}
