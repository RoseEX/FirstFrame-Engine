#include "core/version.hpp"
#include "platform/desktop.hpp"
#include <SDL3/SDL_main.h>

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string_view>

int main(int argc, char** argv) {
    const bool smoke = argc == 2 && std::string_view(argv[1]) == "--smoke-test";
    try {
        const std::string title = "FirstFrame Runtime " + std::string(firstframe::version());
        const firstframe::Desktop desktop(title, smoke);
        bool running = true;
        do {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                    running = false;
                }
            }
            if (!SDL_SetRenderDrawColor(desktop.renderer(), 20, 22, 29, 255) ||
                !SDL_RenderClear(desktop.renderer()) ||
                !SDL_SetRenderDrawColor(desktop.renderer(), 235, 239, 248, 255) ||
                !SDL_RenderDebugText(desktop.renderer(), 24, 24, title.c_str()) ||
                !SDL_RenderPresent(desktop.renderer())) {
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
