#pragma once
#include <SDL3/SDL.h>
#include <filesystem>
#include <string>

namespace firstframe {
std::filesystem::path bundled_runtime();

class Desktop {
public:
    Desktop(const std::string& title, bool hidden, int width = 1100, int height = 720);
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
