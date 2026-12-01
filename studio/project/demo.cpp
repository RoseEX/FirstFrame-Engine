#include "project/demo.hpp"

#include <SDL3/SDL.h>
#include <array>
#include <memory>
#include <stdexcept>
#include <utility>

namespace firstframe {
namespace {
namespace fs = std::filesystem;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
constexpr int cell_width = 144, cell_height = 110, cells = 12;
constexpr int anchor_x = 40, anchor_y = 103;
using Color = std::array<Uint8, 3>;

Surface canvas(int width, int height) {
    Surface surface(SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    if (!surface || !SDL_FillSurfaceRect(surface.get(), nullptr,
        SDL_MapSurfaceRGBA(surface.get(), 0, 0, 0, 0))) {
        throw std::runtime_error(SDL_GetError());
    }
    return surface;
}

void paint(SDL_Surface* surface, int x, int y, int w, int h, Color color) {
    const SDL_Rect region{x, y, w, h};
    SDL_FillSurfaceRect(surface, &region, SDL_MapSurfaceRGBA(surface, color[0], color[1], color[2], 255));
}

Surface fighters(bool warm) {
    auto sheet = canvas(cell_width * cells, cell_height);
    const Color outline{23, 24, 40};
    const Color steel = warm ? Color{150, 72, 81} : Color{27, 91, 123};
    const Color plate = warm ? Color{221, 110, 75} : Color{63, 165, 190};
    const Color glow = warm ? Color{255, 215, 106} : Color{174, 245, 239};
    const Color trim = warm ? Color{96, 42, 63} : Color{48, 62, 92};
    for (int pose = 0; pose < cells; ++pose) {
        const int offset = pose * cell_width + anchor_x;
        const int bob = pose == 1 ? 2 : 0;
        const int crouch = pose == 4 ? 25 : 0;
        const int walk = pose == 2 ? 10 : (pose == 3 ? -10 : 0);
        const int chest = 46 + bob + crouch;
        if (pose == 11) {
            paint(sheet.get(), offset - 30, 84, 72, 19, outline);
            paint(sheet.get(), offset - 26, 85, 40, 14, plate);
            paint(sheet.get(), offset + 26, 88, 14, 11, steel);
            paint(sheet.get(), offset + 30, 92, 8, 3, glow);
            continue;
        }
        auto part = [&](int x, int y, int w, int h, Color c) {
            paint(sheet.get(), offset + x - 2, y - 2, w + 4, h + 4, outline);
            paint(sheet.get(), offset + x, y, w, h, c);
        };
        const int hips = 72 + crouch / 2;
        const bool kick = pose == 7;
        part(-16 + walk, hips, 10, pose == 5 ? 13 : 23 - crouch / 3, trim);
        part(-20 + walk, pose == 5 ? 89 : 96, 18, 5, steel);
        if (kick) {
            part(5, 65, 53, 12, plate);
            part(52, 63, 12, 16, steel);
        } else {
            part(4 - walk, hips, 12, pose == 5 ? 12 : 23 - crouch / 3, steel);
            part(5 - walk, pose == 5 ? 86 : 96, 18, 5, plate);
        }
        part(-22, chest + 4, 10, 23, steel);
        part(-15, chest, 32, 30 - crouch / 3, plate);
        part(-11, chest + 6, 12, 9, steel);
        paint(sheet.get(), offset - 9, chest + 8, 8, 3, glow);
        part(-13, chest - 24, 28, 19, steel);
        paint(sheet.get(), offset - 10, chest - 21, 21, 5, plate);
        paint(sheet.get(), offset + 1, chest - 15, 13, 5, glow);
        paint(sheet.get(), offset + (warm ? 8 : -8), chest - 32, 3, 8, plate);
        if (pose == 6) {
            part(16, 46, 34, 9, plate);
            part(49, 45, 12, 11, glow);
        } else if (pose == 8) {
            part(11, 34, 54, 11, steel);
            part(59, 33, 17, 16, plate);
        } else if (pose == 9) {
            part(16, 48, 32, 11, plate);
            part(53, 45, 47, 15, steel);
            paint(sheet.get(), offset + 59, 49, 42, 6, glow);
        } else if (pose == 10) {
            part(13, chest - 5, 13, 34, steel);
            paint(sheet.get(), offset + 17, chest, 5, 20, glow);
        } else {
            part(14, chest + 8, 12, 18, steel);
            part(20, chest + 19, 11, 8, plate);
        }
    }
    return sheet;
}

Surface skyline() {
    auto bg = canvas(640, 280);
    for (int y = 0; y < 280; ++y) {
        const int step = y / 16;
        paint(bg.get(), 0, y, 640, 1, {static_cast<Uint8>(21 + step * 4),
            static_cast<Uint8>(28 + step * 2), static_cast<Uint8>(57 + step * 3)});
    }
    for (int dy = -38; dy <= 38; ++dy) {
        for (int dx = -38; dx <= 38; ++dx) {
            if (dx * dx + dy * dy < 38 * 38 && (dy < 6 || (dy + 6) % 8 < 5)) {
                paint(bg.get(), 484 + dx, 70 + dy, 1, 1, {246, 145, 123});
            }
        }
    }
    for (int i = 0; i < 15; ++i) {
        const int x = i * 44;
        const int top = 105 + (i * 43) % 92;
        paint(bg.get(), x, top, 40, 280 - top, {36, 44, 71});
        paint(bg.get(), x + 7, top - 4, 20, 4, {50, 64, 87});
        for (int y = top + 8; y < 254; y += 14) {
            for (int column = 0; column < 3; ++column) {
                if ((i + column + y) % 4 != 0) {
                    paint(bg.get(), x + 5 + column * 11, y, 4, 3, {91, 131, 146});
                }
            }
        }
    }
    for (int x = 0; x < 640; x += 53) {
        paint(bg.get(), x, 248, 4, 32, {54, 88, 100});
    }
    paint(bg.get(), 0, 251, 640, 3, {54, 88, 100});
    paint(bg.get(), 0, 275, 640, 5, {19, 27, 42});
    return bg;
}

struct CreatedAssets {
    std::vector<fs::path> paths;
    bool keep = false;

    ~CreatedAssets() {
        if (!keep) {
            for (const auto& path : paths) {
                std::error_code ignored;
                fs::remove(path, ignored);
            }
        }
    }

    std::string save(const fs::path& manifest, SDL_Surface* surface) {
        const auto relative = "assets/" + new_object_id() + ".png";
        const auto destination = sprite_path(manifest, relative);
        if (fs::exists(destination)) {
            throw std::runtime_error("The demonstration asset destination already exists.");
        }
        fs::create_directories(destination.parent_path());
        paths.push_back(destination);
        if (!SDL_SavePNG(surface, path_to_utf8(destination).c_str())) {
            throw std::runtime_error(SDL_GetError());
        }
        return relative;
    }
};

AnimationFrame frame(const std::string& sprite, int pose, int duration) {
    AnimationFrame value;
    value.id = new_object_id();
    value.sprite = sprite;
    value.source = {pose * cell_width, 0, cell_width, cell_height};
    value.origin_x = anchor_x;
    value.origin_y = anchor_y;
    value.ticks = duration;
    value.boxes = {{new_object_id(), BoxKind::Hurt, {-17, 4, 33, pose == 4 ? 58 : 78}},
        {new_object_id(), BoxKind::Push, {-14, 0, 28, pose == 4 ? 48 : 64}}};
    return value;
}

Character character(const std::string& sheet, bool warm) {
    Character result;
    result.id = new_object_id();
    result.name = warm ? "Kiln" : "Relay";
    result.max_health = warm ? 780 : 700;
    result.movement.forward = Fixed::pixels(warm ? 4 : 5);
    result.movement.jump = Fixed::pixels(warm ? 10 : 12);
    auto clip = [&](Motion motion, std::initializer_list<AnimationFrame> frames, bool loop = true) {
        result.animations[static_cast<std::size_t>(motion)] = {loop, frames};
    };
    clip(Motion::Idle, {frame(sheet, 0, 24), frame(sheet, 1, 20)});
    clip(Motion::Forward, {frame(sheet, 2, 6), frame(sheet, 3, 6)});
    clip(Motion::Backward, {frame(sheet, 3, 7), frame(sheet, 2, 7)});
    clip(Motion::Crouch, {frame(sheet, 4, 12)}, false);
    clip(Motion::Jump, {frame(sheet, 5, 12)}, false);
    clip(Motion::Fall, {frame(sheet, 5, 12)}, false);
    clip(Motion::Blocking, {frame(sheet, 10, 10)}, false);
    clip(Motion::Hitstun, {frame(sheet, 4, 12)}, false);
    clip(Motion::Knockout, {frame(sheet, 11, 18)}, false);
    for (std::size_t i = 0; i < result.attacks.size(); ++i) {
        auto attack = starter_attack(i);
        if (warm) {
            attack.damage += 12;
            ++attack.startup;
        }
        attack.frame_hitboxes = true;
        auto active = frame(sheet, 6 + static_cast<int>(i), attack.active);
        active.boxes.push_back({new_object_id(), BoxKind::Hit, attack.hitbox});
        clip(attack.clip, {frame(sheet, i == 2 ? 10 : 1, attack.startup),
            std::move(active), frame(sheet, 0, attack.recovery)}, false);
        result.attacks[i] = std::move(attack);
    }
    return result;
}
}

Project create_demo(const fs::path& manifest, Project project) {
    if (manifest.extension() != ".ffproject" || fs::exists(manifest)) {
        throw std::runtime_error("Choose a new .ffproject filename for the demonstration.");
    }
    if (!fs::is_directory(fs::absolute(manifest).parent_path())) {
        throw std::runtime_error("Choose an existing folder for the demonstration.");
    }
    CreatedAssets assets;
    if (project.id.empty()) project.id = new_object_id();
    if (project.name.empty()) project.name = "Rooftop Relay";
    project.characters.push_back(character(assets.save(manifest, fighters(false).get()), false));
    project.characters.push_back(character(assets.save(manifest, fighters(true).get()), true));
    Stage stage;
    stage.id = new_object_id();
    stage.name = "Signal Rooftop";
    stage.background = assets.save(manifest, skyline().get());
    stage.spawn = {-58, 58};
    stage.round_seconds = 60;
    project.stages.push_back(std::move(stage));
    create_project(manifest, project);
    assets.keep = true;
    return project;
}
}
