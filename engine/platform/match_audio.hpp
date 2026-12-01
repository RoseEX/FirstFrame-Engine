#pragma once
#include "project/game_settings.hpp"
#include "simulation/match.hpp"
#include <SDL3/SDL.h>
#include <filesystem>
#include <memory>

namespace firstframe {
class MatchAudio {
public:
    void configure(const std::filesystem::path& manifest, const GameSettings& game, const Stage& stage);
    void events(std::span<const MatchEvent> events);
    void pump();
    void pause(bool paused);
    void clear();
    const std::string& diagnostic() const { return diagnostic_; }

private:
    struct Track {
        std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> stream{nullptr, SDL_DestroyAudioStream};
        std::unique_ptr<std::uint8_t, decltype(&SDL_free)> bytes{nullptr, SDL_free};
        std::uint32_t length = 0;
        void load(const std::filesystem::path& manifest, const std::string& asset, int volume);
        void play(bool restart) const;
    };
    Track music_, hit_, block_;
    std::string diagnostic_;
    bool paused_ = false;
};
}
