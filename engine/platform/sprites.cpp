#include "platform/sprites.hpp"
#include <algorithm>
#include <filesystem>
#include <stdexcept>

namespace firstframe {
SDL_Texture* SpriteCache::load(const std::string& path) {
    const auto found = textures_.find(path);
    if (found != textures_.end()) {
        found->second.used = frame_;
        return found->second.texture.get();
    }
    if (!std::filesystem::is_regular_file(std::filesystem::path(std::u8string(path.begin(), path.end())))) {
        throw std::runtime_error("The project PNG is missing or is not a regular file.");
    }
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(
        SDL_LoadPNG(path.c_str()), SDL_DestroySurface);
    if (!image) {
        throw std::runtime_error(std::string("Could not load PNG: ") + SDL_GetError());
    }
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture(
        SDL_CreateTextureFromSurface(renderer_, image.get()), SDL_DestroyTexture);
    if (!texture) {
        throw std::runtime_error(SDL_GetError());
    }
    SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST);
    if (textures_.size() >= 64) {
        const auto oldest = std::min_element(textures_.begin(), textures_.end(),
            [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
        if (oldest->second.used != frame_) {
            textures_.erase(oldest);
        }
    }
    return textures_.emplace(path, Entry{std::move(texture), frame_}).first->second.texture.get();
}

SDL_FRect sprite_region(const AnimationFrame& frame, const SDL_Texture& texture) {
    const auto& rect = frame.source;
    if (rect.width == 0 && rect.height == 0) {
        return {0, 0, static_cast<float>(texture.w), static_cast<float>(texture.h)};
    }
    if (rect.x < 0 || rect.y < 0 || rect.width <= 0 || rect.height <= 0 ||
        rect.x > texture.w - rect.width || rect.y > texture.h - rect.height) {
        throw std::runtime_error("The sprite-sheet region extends outside the image.");
    }
    return {static_cast<float>(rect.x), static_cast<float>(rect.y),
        static_cast<float>(rect.width), static_cast<float>(rect.height)};
}

SpritePlacement place_sprite(const AnimationFrame& frame, const SpriteAppearance& appearance,
    SDL_FRect source, float x, float y, bool face_right) {
    const float scale = appearance.scale_percent / 100.0f;
    const bool flipped = appearance.flip_horizontal == face_right;
    const float origin_x = flipped ? source.w - frame.origin_x : frame.origin_x;
    return {x - origin_x * scale, y + frame.origin_y * scale,
        source.w * scale, source.h * scale, flipped};
}
}
