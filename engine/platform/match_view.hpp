#pragma once
#include "platform/sprites.hpp"
#include "simulation/match.hpp"

#include <filesystem>

namespace firstframe {

class MatchView {
public:
    static constexpr int width = 960, height = 540;

    explicit MatchView(SDL_Renderer* renderer);
    SDL_Texture* draw(const Match& match, const std::filesystem::path& manifest, bool boxes,
        bool stage_preview = false);
    void clear_assets() { sprites_.clear(); }
    const std::string& diagnostic() const { return diagnostic_; }

private:
    SDL_Renderer* renderer_;
    SpriteCache sprites_;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> target_;
    std::string diagnostic_;
};
}
