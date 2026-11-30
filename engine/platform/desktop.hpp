#pragma once
#include <SDL3/SDL.h>
#include <string>

namespace firstframe {
class Desktop {
public:
    Desktop(const std::string& title, bool hidden);
    ~Desktop();
    Desktop(const Desktop&) = delete;
    Desktop& operator=(const Desktop&) = delete;

    SDL_Window* window() const noexcept { return window_; }
    SDL_Renderer* renderer() const noexcept { return renderer_; }

private:
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
};
}
