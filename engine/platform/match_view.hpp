#pragma once
#include "platform/sprites.hpp"
#include "simulation/match.hpp"
#include "project/game_settings.hpp"

#include <filesystem>

namespace firstframe {

class MatchView {
public:
    static constexpr int width = 960, height = 540;

    explicit MatchView(SDL_Renderer* renderer);
    void configure(const GameSettings& settings);
    int logical_width() const { return settings_.display.logical_width(); }
    void advance_effects(std::span<const MatchEvent> events);
    void reset_effects() { hit_flash_ = {}; }
    SDL_Texture* draw(const Match& match, const std::filesystem::path& manifest, bool boxes,
        bool stage_preview = false);
    void clear_assets() { sprites_.clear(); }
    const std::string& diagnostic() const { return diagnostic_; }

private:
    SDL_Renderer* renderer_;
    SpriteCache sprites_;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> target_;
    std::string diagnostic_;
    GameSettings settings_;
    std::array<int, 2> hit_flash_{};
};
}
