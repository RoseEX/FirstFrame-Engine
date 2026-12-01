#include "core/version.hpp"
#include "application/edit_history.hpp"
#include "application/studio_ui.hpp"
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
#include <cctype>
#include <charconv>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
namespace fs = std::filesystem;
using firstframe::path_from_utf8;
using firstframe::path_to_utf8;
namespace ui = firstframe::studio_ui;

struct UiCapture {
    fs::path manifest, output;
    firstframe::StudioPage page;
    int width, height;
    ui::Theme theme;
    float scale;
};

UiCapture capture_options(int argc, char** argv) {
    if (argc != 9) throw std::runtime_error(
        "Usage: FirstFrameStudio --capture-ui PROJECT.ffproject OUTPUT.png PAGE WIDTH HEIGHT THEME SCALE_PERCENT");
    const auto number = [](std::string_view input, int lower, int upper) {
        int value{};
        const auto result = std::from_chars(input.data(), input.data() + input.size(), value);
        if (result.ec != std::errc{} || result.ptr != input.data() + input.size() || value < lower || value > upper)
            throw std::runtime_error("Invalid capture dimensions or scale.");
        return value;
    };
    using firstframe::StudioPage;
    constexpr std::array pages{
        std::pair{"overview", StudioPage::Overview}, std::pair{"animation", StudioPage::Animation},
        std::pair{"standards", StudioPage::Standards}, std::pair{"game", StudioPage::GameRules},
        std::pair{"commands", StudioPage::Commands}, std::pair{"playtest", StudioPage::LocalMatch}};
    const auto page = std::ranges::find(pages, std::string_view(argv[4]), [](const auto& entry) {
        return std::string_view(entry.first);
    });
    if (page == pages.end()) throw std::runtime_error("Unknown Studio page.");
    const auto output = fs::absolute(path_from_utf8(argv[3]));
    if (output.extension() != ".png" || fs::exists(output) || !fs::is_directory(output.parent_path()))
        throw std::runtime_error("Choose a new PNG filename in an existing folder.");
    return {path_from_utf8(argv[2]), output, page->second, number(argv[5], 800, 3840), number(argv[6], 600, 2160),
        static_cast<ui::Theme>(number(argv[7], 0, 2)), number(argv[8], 75, 200) / 100.f};
}

struct Studio {
    explicit Studio(SDL_Renderer* renderer) : editor(renderer), asset_previews(renderer) {
        if (const auto* base = SDL_GetBasePath()) {
            std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(
                SDL_LoadPNG(path_to_utf8(path_from_utf8(base) / "FirstFrameLogo.png").c_str()), SDL_DestroySurface);
            if (image) {
                brand.reset(SDL_CreateTextureFromSurface(renderer, image.get()));
                if (brand) SDL_SetTextureScaleMode(brand.get(), SDL_SCALEMODE_LINEAR);
            }
        }
    }
    std::string location;
    std::string new_name;
    firstframe::Project new_project;
    int project_template = 0, combat_layout = 0, resolution_preset = 2;
    bool sample_content = false;
    std::future<std::string> project_picker;
    bool picker_new_project = false;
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
    firstframe::SpriteCache asset_previews;
    bool reset_editor = false;
    bool reset_layout = false;
    int layout_preset = 0;
    bool show_preferences = false, preferences_changed = false;
    ui::Preferences preferences;
    fs::path preferences_file;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> brand{nullptr, SDL_DestroyTexture};
    ImGuiTextFilter asset_filter;
    std::vector<std::string> assets;
    std::set<std::string> favorites;
    bool favorites_only = false, rename_asset = false;
    std::string asset_to_rename, asset_name;
    std::string asset_usage;
    std::string asset_folder, folder_name, folder_parent, folder_to_rename, folder_to_delete;
    bool edit_folder = false;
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
        asset_previews.clear();
        favorites.clear();
        asset_usage.clear();
        asset_folder.clear();
        folder_to_delete.clear();
        edit_folder = false;
        show_validation = false;
        findings.clear();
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
            auto loaded = [&] {
                if (demo) return firstframe::create_demo(path);
                if (!create) return firstframe::load_project(path);
                auto result = new_project;
                result.id = firstframe::new_object_id();
                result.name = new_name;
                if (combat_layout > 0) {
                    constexpr const char* ids[]{"L", "M", "H", "S", "", ""};
                    constexpr const char* actions[]{"Light", "Medium", "Heavy", "Special", "Extra 1", "Extra 2"};
                    constexpr const char* first[]{"F", "G", "H", "J", "K", "L"};
                    constexpr const char* second[]{"Keypad 1", "Keypad 2", "Keypad 3", "Keypad 4", "Keypad 5", "Keypad 6"};
                    constexpr const char* pad[]{"west", "north", "east", "south", "leftshoulder", "rightshoulder"};
                    constexpr int counts[]{0, 3, 4, 6, 0};
                    for (int i = 0; i < counts[combat_layout]; ++i) {
                        result.actions.push_back({i < 4 ? std::string(ids[i]) : firstframe::new_object_id(),
                            actions[i], {first[i], second[i]}, pad[i]});
                    }
                    if (combat_layout == 4) result.actions.push_back({firstframe::new_object_id(), "Action"});
                }
                if (sample_content) return firstframe::create_demo(path, std::move(result));
                firstframe::create_project(path, result);
                return result;
            }();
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

    enum class Severity { Error, Warning, Suggestion };
    struct Finding {
        Severity severity;
        firstframe::StudioPage page;
        std::string message;
        std::optional<std::size_t> object;
    };
    std::vector<Finding> findings;
    bool show_validation = false;

    void validate_draft() {
        using firstframe::StudioPage;
        findings.clear();
        try {
            firstframe::validate_project_draft(active_path, *draft);
        } catch (const std::exception& failure) {
            findings.push_back({Severity::Error, StudioPage::ProjectSettings, failure.what(), {}});
        }
        const auto asset = [&](auto resolve, const std::string& path, StudioPage page, std::optional<std::size_t> object) {
            if (path.empty()) return;
            try {
                if (!fs::is_regular_file(resolve(active_path, path)))
                    findings.push_back({Severity::Error, page, "Missing asset: " + path, object});
            } catch (const std::exception& failure) {
                findings.push_back({Severity::Error, page, failure.what(), object});
            }
        };
        for (std::size_t i = 0; i < draft->characters.size(); ++i) {
            const auto& character = draft->characters[i];
            asset(firstframe::sprite_path, character.portrait, StudioPage::Characters, i);
            const auto clip_assets = [&](const firstframe::Animation& clip) {
                for (const auto& frame : clip.frames) asset(firstframe::sprite_path, frame.sprite, StudioPage::Animation, i);
            };
            for (const auto& clip : character.animations) clip_assets(clip);
            for (const auto& clip : character.custom_animations) clip_assets(clip.clip);
            if (character.script.enabled && firstframe::scripting_available()) {
                const auto message = firstframe::validate_script(character.script.source);
                if (!message.empty()) findings.push_back({Severity::Error, StudioPage::Scripts, character.name + ": " + message, i});
            }
            for (const auto& attack : character.attacks) {
                if (!attack.enabled || !attack.frame_hitboxes) continue;
                const auto id = firstframe::gameplay_index(character.custom_animations, attack.animation);
                const auto& clip = id == firstframe::no_attack ? character.animations[static_cast<std::size_t>(attack.clip)] :
                    character.custom_animations[id].clip;
                const auto category = attack.advanced.kind == firstframe::AttackKind::Throw ? firstframe::BoxKind::Throw :
                    firstframe::BoxKind::Hit;
                if (attack.advanced.kind != firstframe::AttackKind::Projectile && std::ranges::none_of(clip.frames, [&](const auto& frame) {
                    return std::ranges::any_of(frame.boxes, [category](const auto& box) { return box.kind == category; });
                })) findings.push_back({Severity::Warning, StudioPage::Attacks,
                    character.name + " / " + attack.name + ": animation has no matching collision boxes.", i});
            }
            for (const auto& command : character.commands) {
                if (command.target == firstframe::no_command_target && command.destination.empty() && command.ability.empty())
                    findings.push_back({Severity::Suggestion, StudioPage::Commands,
                        character.name + " / " + command.name + ": choose a destination when ready.", i});
            }
        }
        for (std::size_t i = 0; i < draft->stages.size(); ++i) {
            const auto& stage = draft->stages[i];
            asset(firstframe::sprite_path, stage.background, StudioPage::Stages, i);
            asset(firstframe::sprite_path, stage.foreground, StudioPage::Stages, i);
            asset(firstframe::sound_path, stage.music, StudioPage::Stages, i);
        }
        asset(firstframe::sound_path, draft->game.hit_sound, StudioPage::GameRules, {});
        asset(firstframe::sound_path, draft->game.block_sound, StudioPage::GameRules, {});
        if (draft->characters.empty())
            findings.push_back({Severity::Suggestion, StudioPage::Characters, "Add a character to make the game playable.", {}});
        if (draft->stages.empty())
            findings.push_back({Severity::Suggestion, StudioPage::Stages, "Add a stage to make the game playable.", {}});
        const auto errors = std::ranges::count(findings, Severity::Error, &Finding::severity);
        set_status(findings.empty() ? "No project validation issues." :
            std::to_string(findings.size()) + " validation findings, including " + std::to_string(errors) + " errors.", errors != 0);
        show_validation = true;
    }

    void draw_validation() {
        if (!show_validation || !draft) return;
        ImGui::SetNextWindowSize({540, 300}, ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Project Validation", &show_validation)) {
            if (ImGui::Button("Run validation again")) validate_draft();
            if (findings.empty()) ImGui::TextUnformatted("No issues found.");
            for (std::size_t i = 0; i < findings.size(); ++i) {
                const auto& finding = findings[i];
                const char* labels[]{"Error", "Warning", "Suggestion"};
                ImGui::PushID(static_cast<int>(i));
                ImGui::SeparatorText(labels[static_cast<unsigned>(finding.severity)]);
                ImGui::TextWrapped("%s", finding.message.c_str());
                if (ImGui::SmallButton("Open editor")) {
                    if (finding.object) {
                        if (finding.page == firstframe::StudioPage::Stages) {
                            if (*finding.object < draft->stages.size()) editor.select_stage(*finding.object);
                        } else if (*finding.object < draft->characters.size()) editor.select(*finding.object);
                    }
                    editor.navigate(finding.page);
                    ImGui::SetWindowFocus("Workspace");
                }
                ImGui::PopID();
            }
        }
        ImGui::End();
    }

    std::string folder_path(std::string id) const {
        std::string result;
        const auto& folders = draft->asset_folders;
        while (!id.empty()) {
            const auto found = folders.find(id);
            if (found == folders.end()) break;
            result = " / " + found->second.name + result;
            id = found->second.parent;
        }
        return "Assets" + result;
    }

    void move_asset(const std::string& path, const std::string& folder) {
        if (folder.empty()) draft->asset_locations.erase(path);
        else draft->asset_locations[path] = folder;
    }

    void draw_asset_folders() {
        auto& folders = draft->asset_folders;
        bool delete_folder = false;
        if (!asset_folder.empty() && !folders.contains(asset_folder)) asset_folder.clear();
        auto current = folders.find(asset_folder);
        ImGui::TextWrapped("%s", folder_path(asset_folder).c_str());
        if (current != folders.end()) {
            if (ImGui::Button("Up")) asset_folder = current->second.parent;
            if (ImGui::BeginDragDropTarget()) {
                if (const auto* payload = ImGui::AcceptDragDropPayload("FF_SPRITE_PATH");
                    payload && payload->DataSize > 1)
                    move_asset(std::string(static_cast<const char*>(payload->Data), payload->DataSize - 1), current->second.parent);
                ImGui::EndDragDropTarget();
            }
            ImGui::SameLine();
        }
        ImGui::BeginDisabled(folders.size() >= firstframe::max_asset_folders);
        if (ImGui::Button("New folder")) {
            folder_to_rename.clear();
            folder_parent = asset_folder;
            folder_name.clear();
            edit_folder = true;
        }
        ImGui::EndDisabled();
        current = folders.find(asset_folder);
        if (current != folders.end()) {
            if (ImGui::SmallButton("Rename this folder")) {
                folder_to_rename = current->first;
                folder_parent = current->second.parent;
                folder_name = current->second.name;
                edit_folder = true;
            }
            if (ImGui::SmallButton("Delete this folder")) {
                folder_to_delete = current->first;
                delete_folder = true;
            }
        }
        std::vector<std::pair<std::string_view, std::string_view>> entries;
        for (const auto& [id, folder] : folders)
            if (folder.parent == asset_folder) entries.emplace_back(folder.name, id);
        std::ranges::sort(entries);
        for (const auto& [name, id] : entries) {
            ImGui::PushID(id.data(), id.data() + id.size());
            const auto label = "     " + std::string(name) + "###folder";
            if (ImGui::Selectable(label.c_str())) asset_folder = id;
            const auto origin = ImGui::GetItemRectMin();
            const auto size = ImGui::GetTextLineHeight() * .78f;
            auto* draw = ImGui::GetWindowDrawList();
            const auto color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
            draw->AddRectFilled({origin.x + 2, origin.y + size * .15f},
                {origin.x + size * .5f, origin.y + size * .50f}, color, 1);
            draw->AddRect({origin.x + 2, origin.y + size * .35f},
                {origin.x + size + 2, origin.y + size * 1.14f}, color, 2);
            ui::tooltip("Open folder. Drop a PNG here to move it.");
            if (ImGui::BeginDragDropTarget()) {
                if (const auto* payload = ImGui::AcceptDragDropPayload("FF_SPRITE_PATH");
                    payload && payload->DataSize > 1)
                    move_asset(std::string(static_cast<const char*>(payload->Data), payload->DataSize - 1), std::string(id));
                ImGui::EndDragDropTarget();
            }
            if (ImGui::BeginPopupContextItem("Folder actions")) {
                if (ImGui::MenuItem("Rename folder")) {
                    folder_to_rename = id;
                    folder_parent = folders.find(id)->second.parent;
                    folder_name = name;
                    edit_folder = true;
                }
                if (ImGui::MenuItem("Delete folder")) {
                    folder_to_delete = id;
                    delete_folder = true;
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if (edit_folder) {
            edit_folder = false;
            ImGui::OpenPopup("Asset folder");
        }
        if (ImGui::BeginPopupModal("Asset folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            const bool creating = folder_to_rename.empty();
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            const bool accept = ImGui::InputText("Folder name", &folder_name, ImGuiInputTextFlags_EnterReturnsTrue);
            const bool duplicate = std::ranges::any_of(folders, [&](const auto& entry) {
                return entry.first != folder_to_rename && entry.second.parent == folder_parent && entry.second.name == folder_name;
            });
            const bool can_save = firstframe::valid_asset_folder_name(folder_name) && !duplicate &&
                (creating ? folders.size() < firstframe::max_asset_folders &&
                    (folder_parent.empty() || folders.contains(folder_parent)) : folders.contains(folder_to_rename));
            if (duplicate) ImGui::TextWrapped("A folder in this location already uses that name.");
            ImGui::BeginDisabled(!can_save);
            const bool clicked = ui::action(creating ? "Create folder" : "Rename folder");
            if (can_save && (clicked || accept)) {
                if (creating) {
                    auto id = firstframe::new_object_id();
                    folders.emplace(id, firstframe::AssetFolder{folder_name, folder_parent});
                    asset_folder = std::move(id);
                } else folders.at(folder_to_rename).name = folder_name;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (delete_folder) ImGui::OpenPopup("Delete Asset Folder");
        if (ImGui::BeginPopupModal("Delete Asset Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            const auto folder = folders.find(folder_to_delete);
            if (folder == folders.end()) {
                ImGui::CloseCurrentPopup();
            } else {
                const auto parent = folder->second.parent;
                ImGui::Text("Delete %s?", folder->second.name.c_str());
                ImGui::TextUnformatted("Assets and subfolders will move up one level.");
                const bool conflict = std::ranges::any_of(folders, [&](const auto& child) {
                    return child.second.parent == folder_to_delete && std::ranges::any_of(folders, [&](const auto& sibling) {
                        return sibling.first != folder_to_delete && sibling.second.parent == parent &&
                            sibling.second.name == child.second.name;
                    });
                });
                if (conflict) ImGui::TextUnformatted("Rename the subfolders that share names with folders one level up.");
                ImGui::BeginDisabled(conflict);
                if (ImGui::Button("Delete folder")) {
                    for (auto& [id, child] : folders)
                        if (child.parent == folder_to_delete) child.parent = parent;
                    auto& locations = draft->asset_locations;
                    if (parent.empty()) {
                        std::erase_if(locations, [&](const auto& location) { return location.second == folder_to_delete; });
                    } else {
                        for (auto& [path, destination] : locations)
                            if (destination == folder_to_delete) destination = parent;
                    }
                    if (asset_folder == folder_to_delete) asset_folder = parent;
                    folders.erase(folder);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    void draw_assets() {
        draw_asset_folders();
        const auto now = std::chrono::steady_clock::now();
        if (now >= refresh_assets) {
            refresh_assets = now + std::chrono::seconds(2);
            assets.clear();
            std::error_code error_code;
            const auto directory = active_path.parent_path() / "assets";
            for (fs::recursive_directory_iterator item(directory, fs::directory_options::skip_permission_denied, error_code), end;
                !error_code && item != end;
                item.increment(error_code)) {
                if (item->path().extension() == ".png" && !item->is_symlink(error_code) && item->is_regular_file(error_code)) {
                    const auto relative = item->path().lexically_relative(directory).generic_u8string();
                    assets.push_back("assets/" + std::string(relative.begin(), relative.end()));
                }
            }
            std::ranges::sort(assets);
        }
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputTextWithHint("##Filter assets", "Filter PNGs in folder", asset_filter.InputBuf,
                sizeof(asset_filter.InputBuf))) asset_filter.Build();
        ImGui::Checkbox("Favorites only", &favorites_only);
        asset_previews.begin_frame();
        bool shown = false;
        for (std::size_t index = 0; index < assets.size(); ++index) {
            const auto& asset = assets[index];
            const auto location = draft->asset_locations.find(asset);
            const auto folder = location == draft->asset_locations.end() ? std::string{} : location->second;
            if (folder != asset_folder) continue;
            const auto custom = draft->asset_labels.find(asset);
            const auto stem = path_to_utf8(path_from_utf8(asset).stem());
            const bool hashed = stem.size() == 32 && stem.find_first_not_of("0123456789abcdef") == stem.npos;
            const auto label = custom != draft->asset_labels.end() ? custom->second :
                hashed ? "Sprite " + std::to_string(index + 1) : stem;
            if ((favorites_only && !favorites.contains(asset)) ||
                (!asset_filter.PassFilter(label.c_str()) && !asset_filter.PassFilter(asset.c_str()))) continue;
            shown = true;
            ImGui::PushID(asset.c_str());
            try {
                auto* texture = asset_previews.load(path_to_utf8(firstframe::sprite_path(active_path, asset)));
                const auto scale = 26.0f / std::max(texture->w, texture->h);
                ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture)),
                    {texture->w * scale, texture->h * scale});
            } catch (const std::exception&) {
                ImGui::TextDisabled("PNG");
            }
            ImGui::SameLine();
            if (ImGui::Selectable(label.c_str(), false, 0, {0, 27}) && editor.editing_frame())
                editor.use_sprite(*draft, active_path, asset);
            ui::tooltip("Apply to the selected frame. Right-click for sheet import.\n%s", asset.c_str());
            if (ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("FF_SPRITE_PATH", asset.c_str(), asset.size() + 1);
                ImGui::TextUnformatted(label.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginPopupContextItem("Asset actions")) {
                if (ImGui::MenuItem("Use as sprite sheet", nullptr, false, !draft->characters.empty()))
                    editor.open_sprite_sheet(asset);
                if (ImGui::MenuItem("Rename display label")) {
                    asset_to_rename = asset;
                    asset_name = label;
                    rename_asset = true;
                }
                if (ImGui::MenuItem(favorites.contains(asset) ? "Remove from favorites" : "Add to favorites")) {
                    if (!favorites.erase(asset)) favorites.insert(asset);
                }
                if (ImGui::MenuItem("Copy asset path")) ImGui::SetClipboardText(asset.c_str());
                if (ImGui::MenuItem("Show usages")) asset_usage = asset;
                if (!draft->asset_folders.empty() && ImGui::BeginMenu("Move to folder")) {
                    if (ImGui::MenuItem("Assets root", nullptr, folder.empty())) move_asset(asset, {});
                    for (const auto& [id, entry] : draft->asset_folders) {
                        ImGui::PushID(id.c_str());
                        if (ImGui::MenuItem(folder_path(id).c_str(), nullptr, folder == id)) move_asset(asset, id);
                        ImGui::PopID();
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::MenuItem("Duplicate PNG")) {
                    try {
                        const auto copy = firstframe::import_sprite(active_path, firstframe::sprite_path(active_path, asset));
                        draft->asset_labels[copy] = label.size() <= 135 ? label + " copy" : label;
                        if (!asset_folder.empty()) move_asset(copy, asset_folder);
                        refresh_assets = {};
                        set_status("PNG duplicated.");
                    } catch (const std::exception& failure) {
                        set_status(failure.what(), true);
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if (!shown) ImGui::TextDisabled("No matching PNGs.");
        if (rename_asset) {
            ImGui::OpenPopup("Asset label");
            rename_asset = false;
        }
        if (ImGui::BeginPopupModal("Asset label", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::InputText("Display name", &asset_name);
            ImGui::BeginDisabled(asset_name.empty() || asset_name.size() > 140);
            if (ui::action("Save label")) {
                draft->asset_labels[asset_to_rename] = asset_name;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (!asset_usage.empty()) {
            bool open = true;
            ImGui::SetNextWindowSize({410, 260}, ImGuiCond_FirstUseEver);
            if (ImGui::Begin("Asset usages", &open)) {
                bool used = false;
                for (std::size_t i = 0; i < draft->characters.size(); ++i) {
                    const auto& character = draft->characters[i];
                    const auto uses = [&](const auto& clip) {
                        return std::ranges::any_of(clip.frames, [&](const auto& frame) { return frame.sprite == asset_usage; });
                    };
                    if (character.portrait != asset_usage && !std::ranges::any_of(character.animations, uses) &&
                        !std::ranges::any_of(character.custom_animations, [&](const auto& clip) { return uses(clip.clip); }))
                        continue;
                    used = true;
                    ImGui::PushID(character.id.c_str());
                    if (ImGui::Selectable(character.name.c_str())) editor.select(i);
                    ImGui::PopID();
                }
                for (std::size_t i = 0; i < draft->stages.size(); ++i) {
                    const auto& stage = draft->stages[i];
                    if (stage.background != asset_usage && stage.foreground != asset_usage) continue;
                    used = true;
                    ImGui::PushID(stage.id.c_str());
                    if (ImGui::Selectable(stage.name.c_str())) editor.select_stage(i);
                    ImGui::PopID();
                }
                if (!used) ImGui::TextDisabled("This PNG has no character or stage references.");
            }
            ImGui::End();
            if (!open) asset_usage.clear();
        }
    }

    void import_dropped_sprite(const char* dropped) {
        if (!draft || !dropped) return;
        const auto source = path_from_utf8(dropped);
        auto extension = path_to_utf8(source.extension());
        std::ranges::transform(extension, extension.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (extension != ".png") return;
        try {
            std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(SDL_LoadPNG(dropped), SDL_DestroySurface);
            if (!image) throw std::runtime_error(SDL_GetError());
            const auto asset = firstframe::import_sprite(active_path, source);
            if (draft->asset_folders.contains(asset_folder)) move_asset(asset, asset_folder);
            auto title = path_to_utf8(source.stem());
            if (!title.empty() && title.size() <= 140 && title.find_first_of("\r\n\t") == title.npos)
                draft->asset_labels[asset] = std::move(title);
            refresh_assets = {};
            set_status("PNG imported.");
        } catch (const std::exception& failure) {
            set_status(failure.what(), true);
        }
    }

    void draw_toolbar(ImGuiViewport* viewport) {
        const auto inset = 7 * ImGui::GetStyle().FontScaleMain;
        const bool inline_navigation = viewport->Size.x > 68 * ImGui::GetFontSize();
        const auto height = ImGui::GetFrameHeight() + 2 * inset +
            (draft && !inline_navigation ? ImGui::GetFrameHeightWithSpacing() : 0);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14, inset});
        if (ImGui::BeginViewportSideBar("##Studio toolbar", viewport, ImGuiDir_Up, height,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            const auto brand_size = ImGui::GetFrameHeight();
            if (brand) {
                ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(brand.get())),
                    {brand_size, brand_size}, {.303f, .236f}, {.714f, .646f});
                ImGui::SameLine();
            }
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("FirstFrame Studio");
            ImGui::SameLine(0, 20);
            ImGui::BeginDisabled(dirty());
            if (ImGui::Button("New / Open")) show_project_file = !show_project_file;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(!dirty());
            if (ImGui::Button("Save")) save();
            ui::tooltip("Save project (Ctrl+S)");
            ImGui::EndDisabled();
            ImGui::SameLine();
            const bool playable = draft && !draft->characters.empty() && !draft->stages.empty();
            ImGui::BeginDisabled(!playable);
            const auto play_label = std::string("Play (") + ui::play_key_names[preferences.play_key] + ")###StudioPlay";
            if (ui::action(play_label.c_str())) editor.play();
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(!draft);
            if (ImGui::Button("Validate")) validate_draft();
            ImGui::EndDisabled();
            if (draft) {
                if (inline_navigation) ImGui::SameLine(0, 25);
                editor.workspace_navigation();
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }

    void draw_status(ImGuiViewport* viewport) {
        const auto inset = 5 * ImGui::GetStyle().FontScaleMain;
        const auto height = ImGui::GetTextLineHeight() + 2 * inset;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14, inset});
        if (ImGui::BeginViewportSideBar("##Studio status", viewport, ImGuiDir_Down, height,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            if (draft) {
                ImGui::TextUnformatted(dirty() ? "Unsaved" : "Saved");
                ImGui::SameLine(0, 16);
                ImGui::TextUnformatted(draft->characters.empty() || draft->stages.empty() ? "Setup needed" : "Playable");
                ImGui::SameLine(0, 16);
                ImGui::TextUnformatted(draft->name.c_str());
            } else ImGui::TextDisabled("No project open");
            const auto version = "Studio " + std::string(firstframe::version());
            const auto right = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - ImGui::CalcTextSize(version.c_str()).x;
            if (right > ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 16) {
                ImGui::SameLine(right);
                ImGui::TextDisabled("%s", version.c_str());
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }

    void draw_project_wizard() {
        ImGui::SeparatorText("New or open a project");
        ImGui::TextWrapped("Choose an existing folder and a .ffproject filename.");
        ImGui::BeginDisabled(dirty());
        if (project_picker.valid() && project_picker.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try {
                auto path = project_picker.get();
                if (!path.empty()) {
                    if (picker_new_project && path_from_utf8(path).extension().empty()) path += ".ffproject";
                    location = std::move(path);
                }
            } catch (const std::exception& failure) {
                set_status(failure.what(), true);
            }
        }
        ImGui::InputText("Project file", &location);
        ImGui::BeginDisabled(project_picker.valid());
        if (ImGui::Button("Browse for a project")) {
            picker_new_project = false;
            project_picker = ui::choose_file(ui::FileDialog::OpenProject);
        }
        ImGui::SameLine();
        if (ImGui::Button("Choose a new project file")) {
            picker_new_project = true;
            project_picker = ui::choose_file(ui::FileDialog::SaveProject);
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(location.empty());
        if (ImGui::Button("Open project")) open(false);
        ImGui::SameLine();
        if (ImGui::Button("Create demonstration")) open(false, true);
        ImGui::EndDisabled();
        ImGui::SeparatorText("Create a game");
        ImGui::InputText("Game name", &new_name);
        const char* templates[]{"Blank fighter", "Four-button fighter", "Six-button fighter", "Anime fighter", "Tag-team fighter",
            "Custom fighter"};
        if (ImGui::Combo("Template", &project_template, templates, 6)) {
            new_project = {};
            sample_content = project_template != 0 && project_template != 5;
            constexpr int layouts[]{0, 2, 3, 2, 2, 4};
            combat_layout = layouts[project_template];
            resolution_preset = 2;
            if (project_template == 4) {
                new_project.game.tag.enabled = true;
                new_project.game.tag.size = 3;
                new_project.game.show_menu = true;
            }
            if (project_template == 3) {
                new_project.standards.character.movement.forward = firstframe::Fixed::pixels(6);
                new_project.standards.character.movement.jump = firstframe::Fixed::pixels(14);
            }
        }
        const char* layouts[]{"Built-in LMHS", "Three buttons", "Four buttons", "Six buttons", "Custom"};
        ImGui::Combo("Combat layout", &combat_layout, layouts, 5);
        const char* resolutions[]{"320 x 180", "640 x 360", "1920 x 1080", "Custom"};
        const std::array sizes{std::array{320, 180}, std::array{640, 360}, std::array{1920, 1080}};
        auto& game = new_project.game;
        if (ImGui::Combo("Internal resolution", &resolution_preset, resolutions, 4) && resolution_preset < 3) {
            game.display.render_width = sizes[resolution_preset][0];
            game.display.render_height = sizes[resolution_preset][1];
        }
        const auto numeric = [](const char* label, int& number, int min, int max) {
            ImGui::SetNextItemWidth(125);
            if (ImGui::InputInt(label, &number)) number = std::clamp(number, min, max);
        };
        if (resolution_preset == 3) {
            numeric("Render width", game.display.render_width, 160, 4096);
            numeric("Render height", game.display.render_height, 90, 4096);
        }
        int aspect[]{game.display.aspect_width, game.display.aspect_height};
        if (ImGui::InputInt2("Aspect width / height", aspect)) {
            game.display.aspect_width = std::clamp(aspect[0], 1, 64);
            game.display.aspect_height = std::clamp(aspect[1], 1, 64);
        }
        int rate = static_cast<int>(game.tick_rate);
        numeric("Simulation ticks per second", rate, firstframe::min_tick_rate, firstframe::max_tick_rate);
        game.tick_rate = static_cast<unsigned>(rate);
        numeric("Round duration (-1 = stage, 0 = untimed)", game.round_seconds, -1, 999);
        numeric("Rounds to win", game.rounds_to_win, 1, 9);
        ImGui::Checkbox("Tag Team", &game.tag.enabled);
        ImGui::Checkbox("Launch into selection menu", &game.show_menu);
        ImGui::Checkbox("Include sample fighters and a stage", &sample_content);
        ImGui::BeginDisabled(location.empty() || new_name.empty());
        if (ui::action("Create game")) open(true);
        ImGui::EndDisabled();
        ImGui::EndDisabled();
    }

    bool draw(unsigned ticks) {
        bool leave_draft = false;
        auto* viewport = ImGui::GetMainViewport();
        const auto dock = ImGui::GetID("FirstFrameStudioWorkspace");
        if (reset_layout) {
            ImGui::DockBuilderRemoveNode(dock);
            reset_layout = false;
        }
        if (!ImGui::DockBuilderGetNode(dock)) {
            ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dock, viewport->WorkSize);
            ImGuiID center = dock;
            constexpr std::array bottom_sizes{.10f, .075f, .075f, .22f};
            constexpr std::array left_sizes{.19f, .16f, .16f, .18f};
            constexpr std::array right_sizes{.29f, .24f, .31f, .25f};
            const auto bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, bottom_sizes[layout_preset], nullptr, &center);
            auto left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, left_sizes[layout_preset], nullptr, &center);
            const auto right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, right_sizes[layout_preset], nullptr, &center);
            const auto assets = layout_preset == 1 ? left :
                ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, .45f, nullptr, &left);
            ImGui::DockBuilderDockWindow("Project Explorer", left);
            ImGui::DockBuilderDockWindow("Assets", assets);
            ImGui::DockBuilderDockWindow("Workspace", center);
            ImGui::DockBuilderDockWindow("Inspector", right);
            ImGui::DockBuilderDockWindow("Output", bottom);
            ImGui::DockBuilderFinish(dock);
        }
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
                if (ImGui::MenuItem("Go to editor", "Ctrl+P", false, draft.has_value())) editor.search_editors();
                if (ImGui::MenuItem("Editor Preferences")) show_preferences = true;
                if (ImGui::BeginMenu("Workspace layout")) {
                    constexpr const char* presets[]{"Default", "Compact", "Animation", "Playtesting"};
                    for (int i = 0; i < 4; ++i) {
                        if (ImGui::MenuItem(presets[i])) {
                            layout_preset = i;
                            reset_layout = true;
                        }
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::MenuItem("Reset workspace layout")) {
                    layout_preset = 0;
                    reset_layout = true;
                }
                ImGui::EndMenu();
            }
            ImGui::EndMainMenuBar();
        }
        draw_toolbar(viewport);
        draw_status(viewport);
        ImGui::DockSpaceOverViewport(dock, viewport);
        draw_validation();
        if (show_preferences) {
            if (ImGui::Begin("Editor Preferences", &show_preferences)) {
                ImGui::SeparatorText("Appearance");
                const char* themes[]{"Dark", "Light", "High contrast"};
                auto theme = static_cast<int>(preferences.theme);
                if (ImGui::Combo("Theme", &theme, themes, 3)) {
                    preferences.theme = static_cast<ui::Theme>(theme);
                    preferences_changed = true;
                }
                int scale = static_cast<int>(preferences.scale * 100 + .5f);
                if (ImGui::SliderInt("Interface scale", &scale, 75, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
                    preferences.scale = scale / 100.f;
                    preferences_changed = true;
                }
                if (ImGui::SliderFloat("Font size", &preferences.font_size, 12, 26, "%.0f px",
                        ImGuiSliderFlags_AlwaysClamp)) preferences_changed = true;
                if (ImGui::Combo("Playtest shortcut", &preferences.play_key, ui::play_key_names, std::size(ui::play_keys)))
                    preferences_changed = true;
                if (ImGui::Checkbox("Show tooltips", &preferences.tooltips)) preferences_changed = true;
                if (ImGui::Checkbox("Reduce editor scrolling motion", &preferences.reduced_motion)) preferences_changed = true;
                if (ImGui::Checkbox("Color-vision-friendly collision colors", &preferences.distinct_boxes)) preferences_changed = true;
                float accent[]{preferences.accent.x, preferences.accent.y, preferences.accent.z};
                if (ImGui::ColorEdit3("Accent color", accent)) {
                    preferences.accent = {accent[0], accent[1], accent[2], 1};
                    preferences_changed = true;
                }
                if (ImGui::Button("Reset appearance")) {
                    preferences = {};
                    preferences_changed = true;
                }
            }
            ImGui::End();
        }
        if (dirty() && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal)) {
            save();
        }
        if (!ImGui::GetIO().WantTextInput) {
            if (draft && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_P, ImGuiInputFlags_RouteGlobal))
                editor.search_editors();
            if (draft && !draft->characters.empty() && !draft->stages.empty() &&
                ImGui::Shortcut(ui::play_keys[preferences.play_key], ImGuiInputFlags_RouteGlobal)) editor.play();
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
                    ui::tooltip("%s", entry.c_str());
                    ImGui::PopID();
                }
                ImGui::EndDisabled();
            }
        }
        ImGui::End();

        if (ImGui::Begin("Assets")) {
            if (draft) draw_assets();
            else ImGui::TextDisabled("Open a project to see its assets.");
        }
        ImGui::End();

        if (ImGui::Begin("Workspace")) {
            if (!project || show_project_file) {
                draw_project_wizard();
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
            ui::push_code_font();
            if (error) {
                ImGui::TextUnformatted("Error");
            }
            if (!status.empty()) ImGui::TextWrapped("%s", status.c_str());
            ImGui::PopFont();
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
    const bool capture_ui = argc > 1 && std::string_view(argv[1]) == "--capture-ui";
    const bool hidden = smoke || capture_ui;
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
        const auto capture = capture_ui ? std::optional{capture_options(argc, argv)} : std::nullopt;
        if (capture) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
            SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
        }
        const auto title = "FirstFrame Studio " + std::string(firstframe::version());
        const firstframe::Desktop desktop(title, hidden, capture ? capture->width : 1280, capture ? capture->height : 800);
        SDL_SetEventEnabled(SDL_EVENT_DROP_FILE, true);
        Studio studio(desktop.renderer());
        std::string ini_path;
        if (!hidden) {
            if (char* preferences = SDL_GetPrefPath("FirstFrame", "Studio")) {
                const auto folder = path_from_utf8(preferences);
                SDL_free(preferences);
                ini_path = path_to_utf8(folder / "layout-015.ini");
                studio.recent_file = folder / "recent-projects.txt";
                studio.preferences_file = folder / "editor-appearance.txt";
                ui::load_preferences(studio.preferences_file, studio.preferences);
                studio.read_recent();
            }
        }
        const ImGuiSession session(desktop);
        auto& io = ImGui::GetIO();
        io.IniFilename = ini_path.empty() ? nullptr : ini_path.c_str();
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
        if (capture) {
            studio.preferences.theme = capture->theme;
            studio.preferences.scale = capture->scale;
            studio.activate(capture->manifest, firstframe::load_project(capture->manifest));
            studio.reset_editor = false;
            studio.editor.navigate(capture->page);
        }
        ui::configure_fonts();
        auto display_scale = SDL_GetWindowDisplayScale(desktop.window());
        ui::apply_theme(studio.preferences, display_scale);

        firstframe::TickClock clock;
        auto last_frame = std::chrono::steady_clock::now();
        bool running;
        unsigned frames = 0;
        do {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL3_ProcessEvent(&event);
                studio.editor.event(event);
                if (event.type == SDL_EVENT_DROP_FILE) studio.import_dropped_sprite(event.drop.data);
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                    studio.close_requested = true;
                }
            }
            const auto next_display_scale = SDL_GetWindowDisplayScale(desktop.window());
            if (studio.preferences_changed || display_scale != next_display_scale) {
                if (studio.preferences_changed) ui::save_preferences(studio.preferences_file, studio.preferences);
                studio.preferences_changed = false;
                display_scale = next_display_scale;
                ui::apply_theme(studio.preferences, display_scale);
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
            if (capture && ++frames == 5) {
                std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(
                    SDL_RenderReadPixels(desktop.renderer(), nullptr), SDL_DestroySurface);
                if (!image || !SDL_SavePNG(image.get(), path_to_utf8(capture->output).c_str()))
                    throw std::runtime_error(SDL_GetError());
                return 0;
            }
            if (!SDL_RenderPresent(desktop.renderer())) {
                throw std::runtime_error(SDL_GetError());
            }
            if (!hidden) {
                SDL_Delay((SDL_GetWindowFlags(desktop.window()) & SDL_WINDOW_INPUT_FOCUS) ? 8 : 32);
            }
        } while (running && !smoke);
        return 0;
    } catch (const std::exception& failure) {
        std::cerr << "FirstFrame Studio: " << failure.what() << '\n';
        if (!hidden && !create_demo && !export_game) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FirstFrame Studio", failure.what(), nullptr);
        }
        return 1;
    }
}
