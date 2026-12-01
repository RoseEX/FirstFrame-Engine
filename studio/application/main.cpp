#include "core/version.hpp"
#include "application/edit_history.hpp"
#include "core/tick_clock.hpp"
#include "editors/character_editor.hpp"
#include "platform/desktop.hpp"
#include "project/project.hpp"
#include "project/demo.hpp"

#include <SDL3/SDL_main.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_sdlrenderer3.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
namespace fs = std::filesystem;
using firstframe::path_from_utf8;
using firstframe::path_to_utf8;

struct Studio {
    explicit Studio(SDL_Renderer* renderer) : editor(renderer) {}
    std::string location;
    std::string new_name;
    std::string status;
    bool error = false;
    bool close_requested = false;
    fs::path active_path;
    fs::path recent_file;
    std::optional<firstframe::Project> project;
    std::optional<firstframe::Project> draft;
    std::optional<firstframe::Project> recovery, autosaved;
    firstframe::EditHistory history;
    std::chrono::steady_clock::time_point next_autosave{};
    std::vector<std::string> recent;
    firstframe::CharacterEditor editor;
    bool reset_editor = false;
    bool reset_layout = false;
    ImGuiTextFilter asset_filter;
    std::vector<std::string> assets;
    std::chrono::steady_clock::time_point refresh_assets{};
    bool show_project_file = false;

    bool dirty() const { return project && *draft != *project; }

    void revert() {
        history.record(*draft);
        draft = project;
        history.record(*draft);
        reset_editor = true;
    }

    void clear_recovery() {
        recovery.reset();
        autosaved.reset();
        try {
            firstframe::clear_recovery(active_path);
        } catch (const std::exception& failure) {
            set_status(failure.what(), true);
        }
    }

    void autosave() {
        const auto now = std::chrono::steady_clock::now();
        if (!project || recovery || now < next_autosave) return;
        next_autosave = now + std::chrono::seconds(5);
        if (!dirty()) {
            if (autosaved) clear_recovery();
        } else if (autosaved != draft) {
            try {
                firstframe::save_recovery(active_path, *project, *draft);
                autosaved = draft;
            } catch (const std::exception& failure) {
                set_status(failure.what(), true);
            }
        }
    }

    void undo(bool redo = false) {
        if (!draft) return;
        history.record(*draft);
        if (redo ? history.can_redo() : history.can_undo()) {
            if (redo) history.redo(*draft);
            else history.undo(*draft);
            editor.refresh();
            set_status(redo ? "Edit redone." : "Edit undone.");
        }
    }

    void read_recent() {
        std::ifstream input(recent_file);
        std::string entry;
        while (recent.size() < 8 && input >> std::quoted(entry)) {
            recent.push_back(entry);
        }
    }

    void set_status(std::string message, bool failed = false) {
        status = std::move(message);
        error = failed;
    }

    void activate(const fs::path& path, firstframe::Project loaded) {
        active_path = path;
        project = std::move(loaded);
        draft = project;
        history.reset(*draft);
        reset_editor = true;
        assets.clear();
        refresh_assets = {};
        show_project_file = false;
        autosaved.reset();
        next_autosave = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        recovery.reset();
        try {
            recovery = firstframe::load_recovery(path);
        } catch (const std::exception& failure) {
            set_status(failure.what(), true);
        }
        location = path_to_utf8(path);
        std::erase(recent, location);
        recent.insert(recent.begin(), location);
        if (recent.size() > 8) {
            recent.resize(8);
        }
        if (!recent_file.empty()) {
            std::ofstream output(recent_file);
            for (const auto& entry : recent) {
                output << std::quoted(entry) << '\n';
            }
            output.close();
            if (!output) {
                set_status("Project opened. Recent projects could not be saved.", true);
            }
        }
    }

    void open(bool create, bool demo = false) {
        try {
            const auto path = fs::absolute(path_from_utf8(location)).lexically_normal();
            auto loaded = demo ? firstframe::create_demo(path)
                : (create ? firstframe::create_project(path, new_name) : firstframe::load_project(path));
            set_status(demo ? "Demonstration created." : (create ? "Project created." : "Project opened."));
            activate(path, std::move(loaded));
        } catch (const std::exception& failure) {
            set_status(failure.what(), true);
        }
    }

    void save() {
        try {
            if (firstframe::load_project(active_path) != *project) {
                throw std::runtime_error("The project on disk changed. Studio kept the current draft.");
            }
            firstframe::save_project(active_path, *draft);
            project = draft;
            set_status("Project saved.");
            clear_recovery();
        } catch (const std::exception& failure) {
            set_status(failure.what(), true);
        }
    }

    void validate_draft() {
        try {
            firstframe::validate_project_draft(active_path, *draft);
            const auto validate_clip = [&](const firstframe::Animation& clip) {
                for (const auto& frame : clip.frames) {
                    if (!frame.sprite.empty() && !fs::is_regular_file(firstframe::sprite_path(active_path, frame.sprite)))
                        throw std::runtime_error("Missing animation sprite: " + frame.sprite);
                }
            };
            for (const auto& character : draft->characters) {
                for (const auto& clip : character.animations) validate_clip(clip);
                for (const auto& clip : character.custom_animations) validate_clip(clip.clip);
                if (character.script.enabled && firstframe::scripting_available()) {
                    const auto error = firstframe::validate_script(character.script.source);
                    if (!error.empty()) throw std::runtime_error(character.name + ": " + error);
                }
            }
            const auto validate_asset = [&](auto resolve, const auto& asset) {
                if (!asset.empty() && !fs::is_regular_file(resolve(active_path, asset)))
                    throw std::runtime_error("Missing asset: " + asset);
            };
            for (const auto& stage : draft->stages) {
                validate_asset(firstframe::sprite_path, stage.background);
                validate_asset(firstframe::sprite_path, stage.foreground);
                validate_asset(firstframe::sound_path, stage.music);
            }
            validate_asset(firstframe::sound_path, draft->game.hit_sound);
            validate_asset(firstframe::sound_path, draft->game.block_sound);
            set_status("Project data and assets validated.");
        } catch (const std::exception& failure) {
            set_status(failure.what(), true);
        }
    }

    void draw_assets() {
        if (!ImGui::TreeNodeEx("Assets", ImGuiTreeNodeFlags_DefaultOpen)) return;
        const auto now = std::chrono::steady_clock::now();
        if (now >= refresh_assets) {
            refresh_assets = now + std::chrono::seconds(2);
            assets.clear();
            std::error_code error_code;
            const auto directory = active_path.parent_path() / "assets";
            for (fs::directory_iterator item(directory, error_code), end; !error_code && item != end;
                item.increment(error_code)) {
                if (item->path().extension() == ".png" && item->is_regular_file(error_code)) {
                    assets.push_back("assets/" + path_to_utf8(item->path().filename()));
                }
            }
            std::ranges::sort(assets);
        }
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputTextWithHint("##Filter assets", "Filter PNGs", asset_filter.InputBuf,
                sizeof(asset_filter.InputBuf))) asset_filter.Build();
        for (const auto& asset : assets) {
            const auto* name = asset.c_str() + std::string_view("assets/").size();
            if (!asset_filter.PassFilter(name)) continue;
            if (ImGui::Selectable(name) && editor.editing_frame()) editor.use_sprite(*draft, active_path, asset);
            ImGui::SetItemTooltip("Apply to the selected animation frame\n%s", asset.c_str());
        }
        ImGui::TreePop();
    }

    bool draw(unsigned ticks) {
        bool leave_draft = false;
        const auto* viewport = ImGui::GetMainViewport();
        const auto dock = ImGui::GetID("FirstFrameStudioWorkspace");
        if (reset_layout) {
            ImGui::DockBuilderRemoveNode(dock);
            reset_layout = false;
        }
        if (!ImGui::DockBuilderGetNode(dock)) {
            ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dock, viewport->WorkSize);
            ImGuiID center = dock;
            const auto bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.15f, nullptr, &center);
            const auto left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.20f, nullptr, &center);
            const auto right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.31f, nullptr, &center);
            ImGui::DockBuilderDockWindow("Project Explorer", left);
            ImGui::DockBuilderDockWindow("Workspace", center);
            ImGui::DockBuilderDockWindow("Inspector", right);
            ImGui::DockBuilderDockWindow("Output", bottom);
            ImGui::DockBuilderFinish(dock);
        }
        ImGui::DockSpaceOverViewport(dock, viewport);

        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::MenuItem("Save", "Ctrl+S", false, dirty())) {
                    save();
                }
                if (ImGui::MenuItem("Close project", nullptr, false, project.has_value() && !dirty())) {
                    project.reset();
                    draft.reset();
                    active_path.clear();
                    recovery.reset();
                    autosaved.reset();
                    reset_editor = true;
                    set_status("Project closed.");
                }
                if (ImGui::MenuItem("Exit")) {
                    close_requested = true;
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Edit")) {
                if (ImGui::MenuItem("Undo", "Ctrl+Z", false, draft && history.can_undo())) undo();
                if (ImGui::MenuItem("Redo", "Ctrl+Y", false, draft && history.can_redo())) undo(true);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Window")) {
                if (ImGui::MenuItem("Reset workspace layout")) reset_layout = true;
                ImGui::EndMenu();
            }
            ImGui::EndMainMenuBar();
        }
        if (dirty() && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal)) {
            save();
        }
        if (!ImGui::GetIO().WantTextInput) {
            if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal)) undo();
            if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_RouteGlobal) ||
                ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal)) undo(true);
        }

        if (ImGui::Begin("Project Explorer")) {
            if (project) {
                ImGui::TextWrapped("%s", draft->name.c_str());
                if (ImGui::TreeNodeEx("Characters", ImGuiTreeNodeFlags_DefaultOpen)) {
                    for (std::size_t i = 0; i < draft->characters.size(); ++i) {
                        ImGui::PushID(static_cast<int>(i));
                        if (ImGui::Selectable(draft->characters[i].name.c_str(), editor.selected() == i)) editor.select(i);
                        ImGui::PopID();
                    }
                    ImGui::TreePop();
                }
                if (ImGui::TreeNode("Stages")) {
                    for (std::size_t i = 0; i < draft->stages.size(); ++i) {
                        ImGui::PushID(static_cast<int>(i));
                        if (ImGui::Selectable(draft->stages[i].name.c_str())) editor.select_stage(i);
                        ImGui::PopID();
                    }
                    ImGui::TreePop();
                }
                draw_assets();
            } else {
                ImGui::TextUnformatted("No project open.");
            }
            if (!recent.empty()) {
                ImGui::SeparatorText("Recent projects");
                const auto entries = recent;
                ImGui::BeginDisabled(dirty());
                for (const auto& entry : entries) {
                    ImGui::PushID(entry.c_str());
                    const auto name = path_to_utf8(path_from_utf8(entry).filename());
                    if (ImGui::Selectable(name.c_str())) {
                        location = entry;
                        open(false);
                    }
                    ImGui::SetItemTooltip("%s", entry.c_str());
                    ImGui::PopID();
                }
                ImGui::EndDisabled();
            }
        }
        ImGui::End();

        if (ImGui::Begin("Workspace")) {
            ImGui::BeginDisabled(dirty());
            if (ImGui::Button("New / Open")) show_project_file = !show_project_file;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(!dirty());
            if (ImGui::Button("Save")) save();
            ImGui::SetItemTooltip("Save project (Ctrl+S)");
            ImGui::EndDisabled();
            ImGui::SameLine();
            const bool playable = draft && !draft->characters.empty() && !draft->stages.empty();
            ImGui::BeginDisabled(!playable);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.65f, 0.13f, 0.18f, 1.0f});
            if (ImGui::Button("Play") || (playable && ImGui::Shortcut(ImGuiKey_F5, ImGuiInputFlags_RouteGlobal))) {
                editor.play();
            }
            ImGui::PopStyleColor();
            ImGui::SetItemTooltip("Start or restart Local Match (F5)");
            ImGui::EndDisabled();
            if (draft) {
                ImGui::SameLine();
                if (ImGui::Button("Validate")) validate_draft();
            }
            if (!project || show_project_file) {
                ImGui::TextWrapped("Enter an existing folder and a .ffproject filename.");
                ImGui::BeginDisabled(dirty());
                ImGui::InputText("Path", &location);
                ImGui::BeginDisabled(location.empty());
                if (ImGui::Button("Open project")) {
                    open(false);
                }
                ImGui::EndDisabled();
                ImGui::Spacing();
                ImGui::InputText("New project name", &new_name);
                ImGui::BeginDisabled(location.empty() || new_name.empty());
                if (ImGui::Button("Create project")) {
                    open(true);
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::BeginDisabled(location.empty());
                if (ImGui::Button("Create demonstration")) {
                    open(false, true);
                }
                ImGui::EndDisabled();
                ImGui::EndDisabled();
                if (dirty()) {
                    ImGui::TextWrapped("Save or revert changes in the Inspector to switch projects.");
                }
            }
            if (reset_editor) {
                editor.reset();
                reset_editor = false;
            }
            if (draft) {
                editor.draw(*draft, active_path, ticks);
            }
        }
        ImGui::End();

        if (ImGui::Begin("Inspector") && project) {
            if (ImGui::CollapsingHeader("Project", editor.editing_frame() ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::InputText("Name", &draft->name);
                ImGui::Text("Schema %d", firstframe::project_schema_version);
                if (dirty()) {
                    if (ImGui::Button("Revert to saved")) {
                        revert();
                        clear_recovery();
                    }
                }
            }
            editor.inspector(*draft, active_path);
        }
        ImGui::End();

        if (ImGui::Begin("Output")) {
            if (draft) ImGui::Text("%s  |  %s  |  %s", draft->name.c_str(),
                dirty() ? "Unsaved" : "Saved", draft->characters.empty() || draft->stages.empty() ?
                    "Setup needed" : "Playable");
            if (error) {
                ImGui::TextUnformatted("Error");
            }
            if (!status.empty()) ImGui::TextWrapped("%s", status.c_str());
        }
        ImGui::End();

        if (recovery && !close_requested) ImGui::OpenPopup("Recover unsaved edits");
        if (ImGui::BeginPopupModal("Recover unsaved edits", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("A recovery copy is available for this project.");
            if (ImGui::Button("Restore draft") && recovery) {
                draft = recovery;
                autosaved = draft;
                recovery.reset();
                history.record(*draft);
                editor.refresh();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Keep saved project")) {
                clear_recovery();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

        if (close_requested && dirty()) {
            ImGui::OpenPopup("Unsaved changes");
        }
        if (ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Save your project changes before exiting?");
            if (ImGui::Button("Save and exit")) {
                save();
                if (!dirty()) {
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Discard and exit")) {
                revert();
                clear_recovery();
                ImGui::CloseCurrentPopup();
            }
            if (ImGui::Button("Keep draft and exit")) {
                try {
                    firstframe::save_recovery(active_path, *project, *draft);
                    leave_draft = true;
                    ImGui::CloseCurrentPopup();
                } catch (const std::exception& failure) {
                    set_status(failure.what(), true);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) {
                close_requested = false;
                ImGui::CloseCurrentPopup();
            }
            if (dirty() && error) {
                ImGui::TextWrapped("%s", status.c_str());
            }
            ImGui::EndPopup();
        }
        if (draft && !ImGui::IsAnyItemActive()) history.record(*draft);
        if (!leave_draft) autosave();
        return !leave_draft && !(close_requested && !dirty());
    }
};

struct ImGuiSession {
    explicit ImGuiSession(const firstframe::Desktop& desktop) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        if (!ImGui_ImplSDL3_InitForSDLRenderer(desktop.window(), desktop.renderer())) {
            ImGui::DestroyContext();
            throw std::runtime_error("Could not initialize the Studio input backend.");
        }
        if (!ImGui_ImplSDLRenderer3_Init(desktop.renderer())) {
            ImGui_ImplSDL3_Shutdown();
            ImGui::DestroyContext();
            throw std::runtime_error("Could not initialize the Studio renderer.");
        }
    }
    ~ImGuiSession() {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }
};
}

int main(int argc, char** argv) {
    const bool create_demo = argc == 3 && std::string_view(argv[1]) == "--create-demo";
    const bool export_game = argc > 1 && std::string_view(argv[1]) == "--export-game";
    const bool smoke = argc == 2 && std::string_view(argv[1]) == "--smoke-test";
    try {
        if (create_demo) {
            firstframe::create_demo(path_from_utf8(argv[2]));
            return 0;
        }
        if (export_game) {
            if (argc != 4) throw std::runtime_error("Usage: FirstFrameStudio --export-game PROJECT.ffproject DESTINATION");
            firstframe::export_game(path_from_utf8(argv[2]), firstframe::bundled_runtime(), path_from_utf8(argv[3]));
            return 0;
        }
        const auto title = "FirstFrame Studio " + std::string(firstframe::version());
        const firstframe::Desktop desktop(title, smoke);
        Studio studio(desktop.renderer());
        std::string ini_path;
        if (!smoke) {
            if (char* preferences = SDL_GetPrefPath("FirstFrame", "Studio")) {
                const auto folder = path_from_utf8(preferences);
                SDL_free(preferences);
                ini_path = path_to_utf8(folder / "layout-009.ini");
                studio.recent_file = folder / "recent-projects.txt";
                studio.read_recent();
            }
        }
        const ImGuiSession session(desktop);
        auto& io = ImGui::GetIO();
        io.IniFilename = ini_path.empty() ? nullptr : ini_path.c_str();
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::StyleColorsDark();
        auto& style = ImGui::GetStyle();
        style.WindowPadding = {10, 8};
        style.FramePadding = {7, 4};
        style.FrameRounding = 4;
        style.TabRounding = 5;
        style.ChildRounding = 5;
        style.Colors[ImGuiCol_WindowBg] = {0.078f, 0.083f, 0.101f, 1.0f};
        style.Colors[ImGuiCol_FrameBg] = {0.14f, 0.15f, 0.18f, 1.0f};
        style.Colors[ImGuiCol_Button] = {0.18f, 0.19f, 0.23f, 1.0f};
        style.Colors[ImGuiCol_Header] = {0.44f, 0.12f, 0.16f, 1.0f};
        style.Colors[ImGuiCol_HeaderHovered] = {0.55f, 0.17f, 0.22f, 1.0f};
        style.Colors[ImGuiCol_HeaderActive] = {0.64f, 0.16f, 0.21f, 1.0f};
        style.Colors[ImGuiCol_TabSelected] = {0.46f, 0.12f, 0.16f, 1.0f};
        style.Colors[ImGuiCol_TabHovered] = {0.57f, 0.17f, 0.22f, 1.0f};
        style.Colors[ImGuiCol_CheckMark] = {1.0f, 0.53f, 0.57f, 1.0f};
        style.Colors[ImGuiCol_SliderGrabActive] = {0.98f, 0.32f, 0.38f, 1.0f};
        const float display_scale = SDL_GetWindowDisplayScale(desktop.window());
        if (display_scale > 0) {
            ImGui::GetStyle().FontScaleDpi = display_scale;
        }

        firstframe::TickClock clock;
        auto last_frame = std::chrono::steady_clock::now();
        bool running;
        do {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL3_ProcessEvent(&event);
                studio.editor.event(event);
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                    studio.close_requested = true;
                }
            }
            ImGui_ImplSDLRenderer3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            const auto now = std::chrono::steady_clock::now();
            clock.set_rate(studio.draft ? studio.draft->game.tick_rate : firstframe::simulation_hz);
            running = studio.draw(clock.advance(now - last_frame));
            last_frame = now;
            ImGui::Render();
            if (!SDL_SetRenderDrawColor(desktop.renderer(), 20, 22, 29, 255) ||
                !SDL_RenderClear(desktop.renderer())) {
                throw std::runtime_error(SDL_GetError());
            }
            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), desktop.renderer());
            if (!SDL_RenderPresent(desktop.renderer())) {
                throw std::runtime_error(SDL_GetError());
            }
            if (!smoke) {
                SDL_Delay((SDL_GetWindowFlags(desktop.window()) & SDL_WINDOW_INPUT_FOCUS) ? 8 : 32);
            }
        } while (running && !smoke);
        return 0;
    } catch (const std::exception& failure) {
        std::cerr << "FirstFrame Studio: " << failure.what() << '\n';
        if (!smoke && !create_demo && !export_game) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FirstFrame Studio", failure.what(), nullptr);
        }
        return 1;
    }
}
