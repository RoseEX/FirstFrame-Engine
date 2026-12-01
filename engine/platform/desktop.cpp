#include "platform/desktop.hpp"
#include "project/project.hpp"
#include <stdexcept>

namespace firstframe {
std::filesystem::path bundled_runtime() {
    const auto* base = SDL_GetBasePath();
    if (!base) throw std::runtime_error(SDL_GetError());
#ifdef _WIN32
    return path_from_utf8(base) / "FirstFrameRuntime.exe";
#else
    return path_from_utf8(base) / "FirstFrameRuntime";
#endif
}

Desktop::Desktop(const std::string& title, bool hidden, int width, int height) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        throw std::runtime_error(SDL_GetError());
    }
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (hidden) {
        flags |= SDL_WINDOW_HIDDEN;
    }
    if (!SDL_CreateWindowAndRenderer(title.c_str(), width, height, flags, &window_, &renderer_)) {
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
