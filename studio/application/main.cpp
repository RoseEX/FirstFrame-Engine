#include "core/version.hpp"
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
    std::vector<std::string> recent;
    firstframe::CharacterEditor editor;
    bool reset_editor = false;

    bool dirty() const { return project && *draft != *project; }

    void revert() {
        draft = project;
        reset_editor = true;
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
        revert();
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
            firstframe::save_project(active_path, *draft);
            project = draft;
            set_status("Project saved.");
        } catch (const std::exception& failure) {
            set_status(failure.what(), true);
        }
    }

    bool draw(unsigned ticks) {
        const auto* viewport = ImGui::GetMainViewport();
        const auto dock = ImGui::GetID("StudioWorkspace");
        if (!ImGui::DockBuilderGetNode(dock)) {
            ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dock, viewport->WorkSize);
            ImGuiID center = dock;
            const auto left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.25f, nullptr, &center);
            const auto right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.32f, nullptr, &center);
            const auto bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.25f, nullptr, &center);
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
                    reset_editor = true;
                    set_status("Project closed.");
                }
                if (ImGui::MenuItem("Exit")) {
                    close_requested = true;
                }
                ImGui::EndMenu();
            }
            ImGui::EndMainMenuBar();
        }
        if (dirty() && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal)) {
            save();
        }

        if (ImGui::Begin("Project Explorer")) {
            if (project) {
                ImGui::TextWrapped("%s", project->name.c_str());
                ImGui::TextWrapped("%s", path_to_utf8(active_path).c_str());
            } else {
                ImGui::TextUnformatted("No project open.");
            }
            if (!recent.empty()) {
                ImGui::SeparatorText("Recent projects");
                const auto entries = recent;
                ImGui::BeginDisabled(dirty());
                for (const auto& entry : entries) {
                    if (ImGui::Selectable(entry.c_str())) {
                        location = entry;
                        open(false);
                    }
                }
                ImGui::EndDisabled();
            }
        }
        ImGui::End();

        if (ImGui::Begin("Workspace")) {
            if (ImGui::CollapsingHeader("Project file", project ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) {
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
            ImGui::InputText("Name", &draft->name);
            ImGui::TextWrapped("ID %s", project->id.c_str());
            ImGui::Text("Schema %d", firstframe::project_schema_version);
            if (dirty()) {
                ImGui::TextUnformatted("Unsaved changes");
                if (ImGui::Button("Save")) {
                    save();
                }
                ImGui::SameLine();
                if (ImGui::Button("Revert")) {
                    revert();
                }
            }
        }
        ImGui::End();

        if (ImGui::Begin("Output") && !status.empty()) {
            if (error) {
                ImGui::TextUnformatted("Error");
            }
            ImGui::TextWrapped("%s", status.c_str());
        }
        ImGui::End();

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
                ImGui::CloseCurrentPopup();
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
        return !(close_requested && !dirty());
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
    const bool smoke = argc == 2 && std::string_view(argv[1]) == "--smoke-test";
    try {
        if (create_demo) {
            firstframe::create_demo(path_from_utf8(argv[2]));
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
                ini_path = path_to_utf8(folder / "layout.ini");
                studio.recent_file = folder / "recent-projects.txt";
                studio.read_recent();
            }
        }
        const ImGuiSession session(desktop);
        auto& io = ImGui::GetIO();
        io.IniFilename = ini_path.empty() ? nullptr : ini_path.c_str();
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::StyleColorsDark();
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
                SDL_Delay(8);
            }
        } while (running && !smoke);
        return 0;
    } catch (const std::exception& failure) {
        std::cerr << "FirstFrame Studio: " << failure.what() << '\n';
        if (!smoke && !create_demo) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FirstFrame Studio", failure.what(), nullptr);
        }
        return 1;
    }
}
