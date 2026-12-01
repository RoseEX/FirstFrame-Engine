#pragma once
#include "simulation/character.hpp"

#include <SDL3/SDL.h>
#include <map>
#include <memory>
#include <string>

namespace firstframe {
class SpriteCache {
public:
    explicit SpriteCache(SDL_Renderer* renderer) : renderer_(renderer) {}
    void begin_frame() { ++frame_; }
    SDL_Texture* load(const std::string& path);
    void clear() { textures_.clear(); }

private:
    struct Entry {
        std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture;
        std::uint64_t used;
    };
    SDL_Renderer* renderer_;
    std::map<std::string, Entry> textures_;
    std::uint64_t frame_ = 0;
};

SDL_FRect sprite_region(const AnimationFrame& frame, const SDL_Texture& texture);

struct SpritePlacement {
    float left, top, width, height;
    bool flipped;
};

// World-space placement. Y increases up and the sprite pivots at the actor origin.
SpritePlacement place_sprite(const AnimationFrame& frame, const SpriteAppearance& appearance,
    SDL_FRect source, float x, float y, bool face_right);
}
