#include "core/tick_clock.hpp"
#include "core/version.hpp"
#include "platform/desktop.hpp"
#include "platform/local_input.hpp"
#include "platform/match_view.hpp"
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
    Match match;

    Session(const fs::path& file, Match ready) : manifest(file), match(std::move(ready)) {}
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
    const auto project = load_project(path);
    if (project.characters.empty() || project.stages.empty()) {
        throw std::runtime_error("A playable project needs a character and a stage.");
    }
    const auto second = selection.second.value_or(project.characters.size() == 1 ? 0 : 1);
    if (selection.first >= project.characters.size() || second >= project.characters.size() ||
        selection.stage >= project.stages.size()) {
        throw std::runtime_error("Character or stage selection does not exist in this project.");
    }
    return {path, Match({project.characters[selection.first], project.characters[second]},
        {}, 1, project.stages[selection.stage], project.actions)};
}
}

int main(int argc, char** argv) {
    const bool smoke = std::any_of(argv + 1, argv + argc,
        [](const char* argument) { return std::string_view(argument) == "--smoke-test"; });
    try {
        const auto choice = options(argc, argv);
        const std::string title = "FirstFrame Runtime " + std::string(firstframe::version());
        const firstframe::Desktop desktop(title, smoke);
        SDL_SetWindowTitle(desktop.window(), title.c_str());
        SDL_SetRenderLogicalPresentation(desktop.renderer(), MatchView::width, MatchView::height,
            SDL_LOGICAL_PRESENTATION_LETTERBOX);
        SDL_SetEventEnabled(SDL_EVENT_DROP_FILE, true);
        MatchView view(desktop.renderer());
        LocalInput input;
        TickClock clock;
        auto previous = std::chrono::steady_clock::now();
        std::optional<Session> session;
        if (!choice.file.empty()) {
            session = open(choice.file, choice);
            input.configure(session->match.layout());
        }
        bool running = true, focused = true, boxes = false;
        BindingMenu bindings;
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
                } else if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) {
                    try {
                        const auto file = path_from_utf8(event.drop.data);
                        session = open(file, Options{});
                        input.configure(session->match.layout());
                        bindings = {};
                        view.clear_assets();
                        input.clear();
                    } catch (const std::exception& failure) {
                        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), failure.what(), desktop.window());
                    }
                } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                    if (bindings.open && capture) {
                        continue;
                    } else if (event.key.scancode == SDL_SCANCODE_F2 && session) {
                        bindings.open = !bindings.open;
                        input.clear();
                        clock.reset();
                    } else if (bindings.open && session) {
                        if (event.key.scancode == SDL_SCANCODE_ESCAPE) {
                            bindings.open = false;
                            input.clear();
                            clock.reset();
                        } else {
                            bindings.key(event.key.scancode, session->match.layout(), input);
                        }
                    } else if (event.key.scancode == SDL_SCANCODE_ESCAPE) {
                        running = false;
                    } else if (event.key.scancode == SDL_SCANCODE_F1) {
                        boxes = !boxes;
                    } else if (event.key.scancode == SDL_SCANCODE_R && session) {
                        const auto& current = session->match;
                        session->match = Match({current.character(0), current.character(1)}, {}, 1, current.stage(),
                            current.layout());
                        input.clear();
                    }
                }
            }
            const auto now = std::chrono::steady_clock::now();
            const auto ticks = smoke ? 1u : (focused && !bindings.open ? clock.advance(now - previous) : 0u);
            previous = now;
            if (session) {
                for (unsigned i = 0; i < ticks; ++i) {
                    const auto events = session->match.step(input.take());
                    for (const auto& event : events.entries()) {
                        if (event.kind == EventKind::ScriptFault) {
                            std::cerr << "P" << event.actor << " script disabled. " << event.marker << '\n';
                        }
                    }
                }
            }

            SDL_SetRenderDrawColor(desktop.renderer(), 20, 22, 29, 255);
            SDL_RenderClear(desktop.renderer());
            if (session) {
                auto* frame = view.draw(session->match, session->manifest, boxes);
                if (smoke && !view.diagnostic().empty()) {
                    throw std::runtime_error(view.diagnostic());
                }
                SDL_RenderTexture(desktop.renderer(), frame, nullptr, nullptr);
                SDL_SetRenderDrawColor(desktop.renderer(), 235, 239, 248, 255);
                SDL_RenderDebugText(desktop.renderer(), 20, 8, "R  Restart   F1  Boxes   F2  Controls   Esc  Exit");
                if (bindings.open) bindings.draw(desktop.renderer(), session->match.layout(), input);
                if (!view.diagnostic().empty()) {
                    SDL_RenderDebugText(desktop.renderer(), 20, 509, view.diagnostic().c_str());
                }
            } else {
                SDL_SetRenderDrawColor(desktop.renderer(), 235, 239, 248, 255);
                SDL_RenderDebugText(desktop.renderer(), 24, 24, title.c_str());
                SDL_RenderDebugText(desktop.renderer(), 24, 45, "Drop a playable .ffproject file here to start.");
            }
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
