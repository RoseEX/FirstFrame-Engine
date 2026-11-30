#include "platform/desktop.hpp"
#include <stdexcept>

namespace firstframe {
Desktop::Desktop(const std::string& title, bool hidden) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        throw std::runtime_error(SDL_GetError());
    }
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (hidden) {
        flags |= SDL_WINDOW_HIDDEN;
    }
    if (!SDL_CreateWindowAndRenderer(title.c_str(), 1100, 720, flags, &window_, &renderer_)) {
        const std::string error = SDL_GetError();
        SDL_Quit();
        throw std::runtime_error(error);
    }
    SDL_SetRenderVSync(renderer_, 1);
}

Desktop::~Desktop() {
    SDL_DestroyRenderer(renderer_);
    SDL_DestroyWindow(window_);
    SDL_Quit();
}
}
