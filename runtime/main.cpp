#include "core/tick_clock.hpp"
#include "core/version.hpp"
#include "platform/desktop.hpp"
#include "platform/local_input.hpp"
#include "platform/match_view.hpp"
#include "platform/match_audio.hpp"
#include "project/project.hpp"
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace {
using namespace firstframe;
namespace fs = std::filesystem;

struct Options {
    fs::path file;
    std::size_t first = 0, stage = 0;
    std::optional<std::size_t> second;
    bool selected = false;
};

std::size_t index(std::string_view value) {
    std::size_t number = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || number == 0) {
        throw std::runtime_error("Selections use 1-based numeric indices.");
    }
    return number - 1;
}

Options options(int argc, char** argv) {
    Options out;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--smoke-test") {
            continue;
        } else if (argument == "--p1" || argument == "--p2" || argument == "--stage") {
            out.selected = true;
            if (++i == argc) {
                throw std::runtime_error("A selection option needs a number.");
            }
            const auto selection = index(argv[i]);
            if (argument == "--p2") {
                out.second = selection;
            } else {
                (argument == "--p1" ? out.first : out.stage) = selection;
            }
        } else if (argument.starts_with("--") || !out.file.empty()) {
            throw std::runtime_error("Usage: FirstFrameRuntime [project.ffproject] [--p1 1] [--p2 2] [--stage 1]");
        } else {
            out.file = path_from_utf8(std::string(argument));
        }
    }
    return out;
}

struct Session {
    fs::path manifest;
    Project project;
    Match match;
    TeamSelection selection;
    std::size_t stage = 0;
    std::array<int, 2> wins{};
    unsigned round = 0;
    bool menu = false;

    void restart() {
        match = project_match(project, selection, stage, {}, ++round);
    }
};

struct Presentation {
    float x = 1, y = 1;
    void layout(SDL_Renderer* renderer, const DisplaySettings& d) {
        static constexpr std::array modes{SDL_LOGICAL_PRESENTATION_LETTERBOX, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE,
            SDL_LOGICAL_PRESENTATION_STRETCH, SDL_LOGICAL_PRESENTATION_OVERSCAN};
        const auto height = d.scaling == DisplayScaling::Integer ? d.render_height : MatchView::height;
        const auto width = (height * d.aspect_width + d.aspect_height / 2) / d.aspect_height;
        auto mode = modes[static_cast<std::size_t>(d.scaling)];
        if (d.scaling == DisplayScaling::Integer) {
            int output_width = 0, output_height = 0;
            if (SDL_GetRenderOutputSize(renderer, &output_width, &output_height) &&
                (output_width < width || output_height < height)) mode = SDL_LOGICAL_PRESENTATION_LETTERBOX;
        }
        if (!SDL_SetRenderLogicalPresentation(renderer, width, height, mode))
            throw std::runtime_error(SDL_GetError());
        x = width / static_cast<float>(MatchView::width);
        y = height / static_cast<float>(MatchView::height);
    }

    void configure(const Desktop& desktop, MatchView& view, const GameSettings& game, bool smoke) {
        view.configure(game);
        const auto& display = game.display;
        if (!SDL_SetWindowFullscreen(desktop.window(), false) ||
            !SDL_SetWindowSize(desktop.window(), display.window_width, display.window_height) ||
            (!smoke && display.fullscreen && !SDL_SetWindowFullscreen(desktop.window(), true)))
            throw std::runtime_error(SDL_GetError());
        layout(desktop.renderer(), display);
    }
};

struct GameMenu {
    std::size_t row = 0;

    bool choose(SDL_Scancode key, Session& session) {
        const auto members = session.match.team_size();
        const auto stage_row = members * 2;
        const auto rows = stage_row + 3;
        if (key == SDL_SCANCODE_UP) row = (row + rows - 1) % rows;
        if (key == SDL_SCANCODE_DOWN) row = (row + 1) % rows;
        if ((key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT) && row <= stage_row) {
            const auto update = [&](const auto& definitions, const auto& ids, std::size_t& selected) {
                std::vector<std::size_t> selections;
                for (std::size_t i = 0; i < definitions.size(); ++i)
                    if (ids.empty() || std::ranges::find(ids, definitions[i].id) != ids.end()) selections.push_back(i);
                const auto found = std::ranges::find(selections, selected);
                const auto index = found == selections.end() ? 0 : static_cast<std::size_t>(found - selections.begin());
                const auto direction = key == SDL_SCANCODE_LEFT ? selections.size() - 1 : 1;
                selected = selections[(index + direction) % selections.size()];
            };
            if (row == stage_row) update(session.project.stages, session.project.game.stages, session.stage);
            else update(session.project.characters, session.project.game.roster,
                session.selection[row / members][row % members]);
        }
        if (key == SDL_SCANCODE_RETURN && row == stage_row + 2) return false;
        if (key == SDL_SCANCODE_RETURN && row == stage_row + 1) {
            session.wins = {};
            session.round = 0;
            session.restart();
            session.menu = false;
        }
        return true;
    }

    void draw(SDL_Renderer* renderer, const Session& session, SpriteCache& art) const {
        const auto& project = session.project;
        const auto title = project.game.title.empty() ? project.name : project.game.title;
        SDL_SetRenderDrawColor(renderer, 235, 239, 248, 255);
        SDL_RenderDebugText(renderer, 128, 98, title.c_str());
        std::vector<std::string> rows;
        for (std::size_t side = 0; side < session.selection.size(); ++side) {
            for (std::size_t member = 0; member < session.match.team_size(); ++member) {
                auto label = "Player " + std::to_string(side + 1);
                if (session.match.team_size() > 1)
                    label += member == 0 ? " lead" : " reserve " + std::to_string(member);
                rows.push_back(label + "   " + project.characters[session.selection[side][member]].name);
            }
        }
        rows.push_back("Stage   " + project.stages[session.stage].name);
        rows.push_back(project.game.start_label);
        rows.push_back(project.game.quit_label);
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const auto line = std::string(i == row ? ">  " : "   ") + rows[i];
            const auto& accent = project.game.menu_accent;
            if (i == row) SDL_SetRenderDrawColor(renderer, accent[0], accent[1], accent[2], 255);
            SDL_RenderDebugText(renderer, 128, 144 + static_cast<float>(i) * 30, line.c_str());
            if (i == row) SDL_SetRenderDrawColor(renderer, 235, 239, 248, 255);
        }
        const auto members = session.match.team_size();
        if (row < members * 2) {
            const auto& fighter = project.characters[session.selection[row / members][row % members]];
            if (!fighter.portrait.empty()) {
                try {
                    art.begin_frame();
                    auto* portrait = art.load(path_to_utf8(sprite_path(session.manifest, fighter.portrait)));
                    const auto scale = 168.f / std::max(portrait->w, portrait->h);
                    SDL_SetTextureScaleMode(portrait, SDL_SCALEMODE_LINEAR);
                    const SDL_FRect bounds{746.f - portrait->w * scale / 2, 200.f - portrait->h * scale / 2,
                        portrait->w * scale, portrait->h * scale};
                    SDL_RenderTexture(renderer, portrait, nullptr, &bounds);
                } catch (const std::exception&) {
                    SDL_RenderDebugText(renderer, 686, 200, "Portrait unavailable");
                }
            }
        }
        if (project.game.show_hints)
            SDL_RenderDebugText(renderer, 128, 164 + static_cast<float>(rows.size()) * 30,
                "Up/Down  Row    Left/Right  Choose    Enter  Select");
    }
};

struct BindingMenu {
    bool open = false;
    std::size_t player = 0, selection = 0;

    void key(SDL_Scancode key, const InputLayout& layout, LocalInput& input) {
        const auto count = layout.empty() ? control_names.size() : direction_count + layout.size();
        if (key == SDL_SCANCODE_UP) selection = (selection + count - 1) % count;
        if (key == SDL_SCANCODE_DOWN) selection = (selection + 1) % count;
        if (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT) player = 1 - player;
        if (key == SDL_SCANCODE_RETURN) {
            const auto control = layout.empty() || selection < direction_count ? selection :
                static_cast<std::size_t>(*find_action(layout, layout[selection - direction_count].id));
            input.capture(player, control);
        }
    }

    void draw(SDL_Renderer* renderer, const InputLayout& layout, const LocalInput& input) const {
        const auto count = layout.empty() ? control_names.size() : direction_count + layout.size();
        SDL_SetRenderDrawColor(renderer, 17, 21, 28, 255);
        const SDL_FRect panel{96, 65, 768, 410};
        SDL_RenderFillRect(renderer, &panel);
        SDL_SetRenderDrawColor(renderer, 235, 239, 248, 255);
        const auto title = "Controls  |  Player " + std::to_string(player + 1);
        SDL_RenderDebugText(renderer, 130, 91, title.c_str());
        SDL_RenderDebugText(renderer, 130, 117, input.capturing() ?
            "Press a key or gamepad button. Esc cancels." :
            "Up/Down  Action    Left/Right  Player    Enter  Bind    F2  Close");
        const auto first_row = selection > 10 ? selection - 10 : 0;
        const auto last_row = std::min(count, first_row + 12);
        for (auto row = first_row; row < last_row; ++row) {
            const bool fixed = layout.empty() || row < direction_count;
            const auto selected = fixed ? row : static_cast<std::size_t>(*find_action(layout, layout[row - direction_count].id));
            const std::string name = fixed ? control_names[row] : layout[row - direction_count].name;
            const auto* key = SDL_GetScancodeName(input.keys[player][selected]);
            const auto* button = SDL_GetGamepadStringForButton(input.buttons[player][selected]);
            const auto line = std::string(row == selection ? "> " : "  ") + name.substr(0, 30) + "     " +
                (key && *key ? key : "Unbound") + " / " + (button ? button : "Unbound");
            SDL_RenderDebugText(renderer, 130, 148 + static_cast<float>(row - first_row) * 24, line.c_str());
        }
    }
};

Session open(const fs::path& path, const Options& selection) {
    auto project = load_project(path);
    if (project.characters.empty() || project.stages.empty()) {
        throw std::runtime_error("A playable project needs a character and a stage.");
    }
    const auto second = selection.second.value_or(project.characters.size() == 1 ? 0 : 1);
    if (selection.first >= project.characters.size() || second >= project.characters.size() ||
        selection.stage >= project.stages.size()) {
        throw std::runtime_error("Character or stage selection does not exist in this project.");
    }
    TeamSelection teams{};
    teams[0][0] = selection.first;
    teams[1][0] = second;
    auto stage = selection.stage;
    std::vector<std::size_t> roster;
    if (project.game.roster.empty()) {
        for (std::size_t i = 0; i < project.characters.size(); ++i) roster.push_back(i);
    } else {
        for (const auto& id : project.game.roster)
            roster.push_back(std::ranges::find(project.characters, id, &Character::id) - project.characters.begin());
    }
    if (!selection.selected) {
        teams[0][0] = roster[0];
        teams[1][0] = roster[roster.size() > 1 ? 1 : 0];
        if (!project.game.stages.empty()) stage =
            std::ranges::find(project.stages, project.game.stages[0], &Stage::id) - project.stages.begin();
    }
    for (auto& side : teams) {
        const auto lead = std::ranges::find(roster, side[0]);
        const auto offset = static_cast<std::size_t>(lead - roster.begin());
        for (std::size_t member = 1; member < side.size(); ++member)
            side[member] = roster[(offset + member) % roster.size()];
    }
    auto match = project_match(project, teams, stage);
    const bool menu = project.game.show_menu && !selection.selected;
    return {path, std::move(project), std::move(match), teams, stage, {}, 1, menu};
}
}

int main(int argc, char** argv) {
    const bool smoke = std::any_of(argv + 1, argv + argc,
        [](const char* argument) { return std::string_view(argument) == "--smoke-test"; });
    try {
        auto choice = options(argc, argv);
        const std::string title = "FirstFrame Runtime " + std::string(firstframe::version());
        const firstframe::Desktop desktop(title, true, 1280, 720);
        if (choice.file.empty()) {
            if (const char* base = SDL_GetBasePath()) {
                const auto bundled = path_from_utf8(base) / "game.ffproject";
                if (fs::is_regular_file(bundled)) choice.file = bundled;
            }
        }
        SDL_SetEventEnabled(SDL_EVENT_DROP_FILE, true);
        MatchView view(desktop.renderer());
        LocalInput input;
        TickClock clock;
        Presentation presentation;
        GameMenu menu;
        SpriteCache menu_art(desktop.renderer());
        MatchAudio audio;
        auto previous = std::chrono::steady_clock::now();
        std::optional<Session> session;
        const auto configure = [&] {
            presentation.configure(desktop, view, session ? session->project.game : GameSettings{}, smoke);
            if (!session) return;
            if (smoke) session->menu = false;
            const auto& game = session->project.game;
            SDL_SetWindowTitle(desktop.window(), game.title.empty() ? session->project.name.c_str() : game.title.c_str());
            input.configure(session->match.layout());
            input.clear();
            clock.set_rate(game.tick_rate);
            clock.reset();
            view.clear_assets();
            menu_art.clear();
            audio.clear();
            if (!session->menu) audio.configure(session->manifest, game, session->match.stage());
            menu = {};
        };
        if (!choice.file.empty()) session = open(choice.file, choice);
        configure();
        if (!smoke && !SDL_ShowWindow(desktop.window())) throw std::runtime_error(SDL_GetError());
        bool running = true, focused = true, boxes = false;
        BindingMenu bindings;
        const auto reset_match = [&](bool reset_set) {
            if (reset_set) {
                session->wins = {};
                session->round = 0;
            }
            session->restart();
            input.clear();
            clock.reset();
            view.reset_effects();
        };
        const auto return_to_menu = [&] {
            session->menu = true;
            clock.reset();
            input.clear();
            audio.clear();
            menu = {};
        };
        do {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                const bool capture = input.capturing();
                input.event(event);
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                    running = false;
                } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                    focused = false;
                    clock.reset();
                } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
                    focused = true;
                } else if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                    presentation.layout(desktop.renderer(), session ? session->project.game.display : DisplaySettings{});
                } else if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) {
                    try {
                        const auto file = path_from_utf8(event.drop.data);
                        session = open(file, Options{});
                        configure();
                        bindings = {};
                    } catch (const std::exception& failure) {
                        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), failure.what(), desktop.window());
                    }
                } else if ((event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) ||
                    (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && session && !bindings.open &&
                        (session->menu || session->match.state().result != RoundResult::Fighting))) {
                    auto key = SDL_SCANCODE_UNKNOWN;
                    if (event.type == SDL_EVENT_KEY_DOWN) key = event.key.scancode;
                    else {
                        switch (event.gbutton.button) {
                        case SDL_GAMEPAD_BUTTON_DPAD_UP: key = SDL_SCANCODE_UP; break;
                        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: key = SDL_SCANCODE_DOWN; break;
                        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: key = SDL_SCANCODE_LEFT; break;
                        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: key = SDL_SCANCODE_RIGHT; break;
                        case SDL_GAMEPAD_BUTTON_SOUTH: key = SDL_SCANCODE_RETURN; break;
                        default: break;
                        }
                    }
                    if (bindings.open && capture) {
                        continue;
                    } else if (key == SDL_SCANCODE_F2 && session) {
                        bindings.open = !bindings.open;
                        input.clear();
                        clock.reset();
                    } else if (bindings.open && session) {
                        if (key == SDL_SCANCODE_ESCAPE) {
                            bindings.open = false;
                            input.clear();
                            clock.reset();
                        } else {
                            bindings.key(key, session->match.layout(), input);
                        }
                    } else if (key == SDL_SCANCODE_ESCAPE) {
                        running = false;
                    } else if (key == SDL_SCANCODE_F11) {
                        SDL_SetWindowFullscreen(desktop.window(),
                            (SDL_GetWindowFlags(desktop.window()) & SDL_WINDOW_FULLSCREEN) == 0);
                    } else if (session && session->menu) {
                        running = menu.choose(key, *session) && running;
                        if (!session->menu) {
                            input.clear();
                            clock.reset();
                            view.reset_effects();
                            audio.configure(session->manifest, session->project.game, session->match.stage());
                        }
                    } else if (key == SDL_SCANCODE_F1) {
                        boxes = !boxes;
                    } else if (session && key == SDL_SCANCODE_F3 &&
                        (session->project.game.show_menu || session->match.team_size() > 1)) {
                        return_to_menu();
                    } else if (session && key == SDL_SCANCODE_R) {
                        reset_match(true);
                    } else if (session && key == SDL_SCANCODE_RETURN && session->match.state().result != RoundResult::Fighting) {
                        const bool complete = std::ranges::max(session->wins) >= session->project.game.rounds_to_win;
                        if (complete && session->project.game.show_menu) return_to_menu();
                        else reset_match(complete);
                    }
                }
            }
            const auto now = std::chrono::steady_clock::now();
            const bool playing = session && !session->menu && session->match.state().result == RoundResult::Fighting;
            const auto ticks = smoke ? 1u : (focused && playing && !bindings.open ? clock.advance(now - previous) : 0u);
            previous = now;
            if (session && playing) {
                for (unsigned i = 0; i < ticks && session->match.state().result == RoundResult::Fighting; ++i) {
                    const auto events = session->match.step(input.take());
                    view.advance_effects(events.entries());
                    audio.events(events.entries());
                    for (const auto& event : events.entries()) {
                        if (event.kind == EventKind::ScriptFault) {
                            std::cerr << "P" << event.actor << " script disabled. " << event.marker << '\n';
                        }
                    }
                    if (session->match.state().result == RoundResult::Player1) ++session->wins[0];
                    if (session->match.state().result == RoundResult::Player2) ++session->wins[1];
                }
            }
            audio.pump();

            const auto color = session && session->menu ? session->project.game.menu_background : GameSettings{}.menu_background;
            SDL_SetRenderDrawColor(desktop.renderer(), color[0], color[1], color[2], 255);
            SDL_RenderClear(desktop.renderer());
            if (session && !session->menu) {
                auto* frame = view.draw(session->match, session->manifest, boxes);
                if (smoke && !view.diagnostic().empty()) {
                    throw std::runtime_error(view.diagnostic());
                }
                SDL_RenderTexture(desktop.renderer(), frame, nullptr, nullptr);
            }
            SDL_SetRenderScale(desktop.renderer(), presentation.x, presentation.y);
            if (session) {
                SDL_SetRenderDrawColor(desktop.renderer(), 235, 239, 248, 255);
                if (session->menu) menu.draw(desktop.renderer(), *session, menu_art);
                else {
                    if (session->project.game.show_hints)
                        SDL_RenderDebugText(desktop.renderer(), 20, 8, "R  Restart   F1  Boxes   F2  Controls   F11  Fullscreen");
                    if (session->project.game.show_hud && session->project.game.rounds_to_win > 1) {
                        const auto score = std::to_string(session->wins[0]) + " : " + std::to_string(session->wins[1]);
                        SDL_RenderDebugText(desktop.renderer(), 460, 71, score.c_str());
                    }
                    if (session->match.state().result != RoundResult::Fighting) {
                        const bool complete = std::ranges::max(session->wins) >= session->project.game.rounds_to_win;
                        const auto* label = complete ? (session->project.game.show_menu ?
                            "Return to menu" : "Restart") : "Next round";
                        SDL_RenderDebugText(desktop.renderer(), 402, 255, label);
                    }
                }
                if (bindings.open) bindings.draw(desktop.renderer(), session->match.layout(), input);
                if (!view.diagnostic().empty()) {
                    SDL_RenderDebugText(desktop.renderer(), 20, 509, view.diagnostic().c_str());
                }
                if (!audio.diagnostic().empty())
                    SDL_RenderDebugText(desktop.renderer(), 20, 523, audio.diagnostic().c_str());
            } else {
                SDL_SetRenderDrawColor(desktop.renderer(), 235, 239, 248, 255);
                SDL_RenderDebugText(desktop.renderer(), 24, 24, title.c_str());
                SDL_RenderDebugText(desktop.renderer(), 24, 45, "Drop a playable .ffproject file here to start.");
            }
            SDL_SetRenderScale(desktop.renderer(), 1, 1);
            if (!SDL_RenderPresent(desktop.renderer())) {
                throw std::runtime_error(SDL_GetError());
            }
            if (!smoke) {
                SDL_Delay(8);
            }
        } while (running && !smoke);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FirstFrame Runtime: " << error.what() << '\n';
        if (!smoke) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FirstFrame Runtime", error.what(), nullptr);
        }
        return 1;
    }
}
