#include "platform/match_view.hpp"

#include "core/tick_clock.hpp"
#include "project/project.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace firstframe {
namespace {
constexpr SDL_Color light{236, 241, 252, 255};
constexpr std::array<SDL_Color, 2> teams{{{65, 192, 240, 255}, {255, 143, 92, 255}}};
constexpr std::array<SDL_Color, 4> indicators{{
    {255, 76, 80, 255}, {62, 186, 255, 255}, {255, 209, 94, 255}, {192, 106, 255, 255}}};

struct TargetScope {
    SDL_Renderer* renderer;
    SDL_Texture* previous;

    TargetScope(SDL_Renderer* r, SDL_Texture* target) : renderer(r), previous(SDL_GetRenderTarget(r)) {
        if (!SDL_SetRenderTarget(renderer, target)) {
            throw std::runtime_error(SDL_GetError());
        }
    }
    ~TargetScope() { SDL_SetRenderTarget(renderer, previous); }
};

float pixels(Fixed value) {
    return static_cast<float>(value.bits()) / Fixed::scale;
}

void color(SDL_Renderer* renderer, SDL_Color value) {
    SDL_SetRenderDrawColor(renderer, value.r, value.g, value.b, value.a);
}

void fill(SDL_Renderer* renderer, SDL_FRect rect, SDL_Color value) {
    color(renderer, value);
    SDL_RenderFillRect(renderer, &rect);
}

struct Camera {
    float center, scale, ground, ground_screen, width;
    float x(float value) const { return width / 2.0f + (value - center) * scale; }
    float y(float value) const { return ground_screen - (value - ground) * scale; }
    SDL_FRect rect(WorldRect box) const {
        return {x(pixels(box.left)), y(pixels(box.top)), pixels(box.right - box.left) * scale,
            pixels(box.top - box.bottom) * scale};
    }
};

Camera camera_for(const Match& match, bool stage_preview, float width) {
    const auto& stage = match.stage();
    const float span = static_cast<float>(stage.right - stage.left);
    const auto& actors = match.state().fighters;
    const float middle = (stage.left + stage.right) / 2.0f;
    const auto scene = [&](float center, float scale) {
        return Camera{center, scale, static_cast<float>(stage.ground),
            std::clamp(414.0f + stage.camera_offset - stage.ground * scale, 146.0f, 480.0f), width};
    };
    if (stage_preview) {
        return scene(middle, (width - 80.0f) / span);
    }
    const float scale = std::clamp((width - 40.0f) / span, 0.8f, 1.25f) * stage.camera_zoom / 100.0f;
    const auto target = (pixels(actors[0].x) + pixels(actors[1].x)) / 2.0f;
    const float half_view = width / (scale * 2);
    const auto center = span > half_view * 2
        ? std::clamp(target, stage.left + half_view, stage.right - half_view) : middle;
    return scene(std::clamp(center, static_cast<float>(stage.camera_left),
        static_cast<float>(stage.camera_right)), scale);
}

void text_at(SDL_Renderer* renderer, float x, float y, const std::string& text) {
    color(renderer, light);
    SDL_RenderDebugText(renderer, x, y, text.c_str());
}

const char* result_text(RoundResult result) {
    switch (result) {
    case RoundResult::Player1: return "PLAYER 1 WINS";
    case RoundResult::Player2: return "PLAYER 2 WINS";
    case RoundResult::Draw: return "DRAW";
    default: return "";
    }
}
}

MatchView::MatchView(SDL_Renderer* renderer) : renderer_(renderer), sprites_(renderer), target_(nullptr, SDL_DestroyTexture) {
    configure({});
}

void MatchView::configure(const GameSettings& settings) {
    const auto& display = settings.display;
    if (!target_ || display != settings_.display) {
        std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture(
            SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET,
                display.render_width, display.render_height), SDL_DestroyTexture);
        if (!texture) throw std::runtime_error(SDL_GetError());
        {
            TargetScope target(renderer_, texture.get());
            if (!SDL_SetRenderLogicalPresentation(renderer_, display.logical_width(), height,
                SDL_LOGICAL_PRESENTATION_STRETCH)) throw std::runtime_error(SDL_GetError());
        }
        SDL_SetTextureScaleMode(texture.get(),
            display.pixel_filter == TextureFilter::Nearest ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
        target_ = std::move(texture);
    }
    if (settings != settings_) hit_flash_ = {};
    settings_ = settings;
}

void MatchView::advance_effects(std::span<const MatchEvent> events) {
    for (auto& time : hit_flash_) time = std::max(0, time - 1);
    for (const auto& event : events) {
        if (event.kind == EventKind::Tagged && event.actor >= 1 && event.actor <= 2)
            hit_flash_[event.actor - 1] = 0;
        if (event.target >= 1 && event.target <= 2 &&
            (event.kind == EventKind::Hit || event.kind == EventKind::CounterHit || event.kind == EventKind::Blocked))
            hit_flash_[event.target - 1] = 8;
    }
}

SDL_Texture* MatchView::draw(const Match& match, const std::filesystem::path& manifest,
    bool boxes, bool stage_preview) {
    TargetScope target(renderer_, target_.get());
    sprites_.begin_frame();
    diagnostic_.clear();
    const auto& stage = match.stage();
    const auto& state = match.state();
    const float width = static_cast<float>(logical_width());
    const auto camera = camera_for(match, stage_preview, width);
    color(renderer_, {stage.clear_color[0], stage.clear_color[1], stage.clear_color[2], 255});
    SDL_RenderClear(renderer_);
    if (!stage.background.empty()) {
        try {
            auto* background = sprites_.load(path_to_utf8(sprite_path(manifest, stage.background)));
            SDL_SetTextureScaleMode(background, settings_.display.art_filter == TextureFilter::Nearest ?
                SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
            const auto background_x = camera.x(static_cast<float>(stage.left));
            const SDL_FRect bounds{width / 2 + (background_x - width / 2) * stage.parallax / 100, 0,
                (stage.right - stage.left) * camera.scale, 414};
            SDL_RenderTexture(renderer_, background, nullptr, &bounds);
        } catch (const std::exception& failure) {
            diagnostic_ = failure.what();
        }
    }
    fill(renderer_, {0, camera.ground_screen, width, height - camera.ground_screen}, {33, 50, 61, 255});
    fill(renderer_, {0, camera.ground_screen, width, 3}, {104, 151, 158, 255});

    for (std::size_t i = 0; i < state.fighters.size(); ++i) {
        const auto& actor = state.fighters[i];
        const auto* frame = match.frame(i);
        bool drawn = false;
        if (!stage_preview && frame && !frame->sprite.empty()) {
            try {
                auto* texture = sprites_.load(path_to_utf8(sprite_path(manifest, frame->sprite)));
                SDL_SetTextureScaleMode(texture, settings_.display.pixel_filter == TextureFilter::Nearest ?
                    SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
                const auto source = sprite_region(*frame, *texture);
                const auto placement = place_sprite(*frame, match.character(i).sprite_appearance,
                    source, pixels(actor.x), pixels(actor.y), actor.face_right);
                const SDL_FRect destination{camera.x(placement.left), camera.y(placement.top),
                    placement.width * camera.scale, placement.height * camera.scale};
                drawn = SDL_RenderTextureRotated(renderer_, texture, &source, &destination, 0, nullptr,
                    placement.flipped ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
            } catch (const std::exception& failure) {
                diagnostic_ = failure.what();
            }
        }
        if (!drawn) {
            const bool low = actor.motion == Motion::Crouch || actor.motion == Motion::Knockout ||
                actor.motion == Motion::Knockdown;
            fill(renderer_, camera.rect(place_box({-12, 0, 24, low ? 38 : 76},
                actor.x, actor.y, actor.face_right)), teams[i]);
        }
        if (boxes && !stage_preview) {
            for (std::size_t kind = 0; kind < indicators.size(); ++kind) {
                color(renderer_, indicators[kind]);
                for (const auto& box : match.collision_boxes(i, static_cast<BoxKind>(kind))) {
                    const auto area = camera.rect(box);
                    SDL_RenderRect(renderer_, &area);
                }
            }
        }
        const float bar_width = std::min(370.0f, width / 2 - 68.0f);
        const float bar_x = i == 0 ? 28.0f : width - 28.0f - bar_width;
        const float fraction = static_cast<float>(actor.health) / match.character(i).max_health;
        if (!stage_preview && settings_.hit_effects && hit_flash_[i]) {
            const auto x = camera.x(pixels(actor.x)), y = camera.y(pixels(actor.y) + 52);
            const float radius = 23.0f - hit_flash_[i] * 2;
            color(renderer_, {255, 215, 106, 255});
            SDL_RenderLine(renderer_, x - radius, y - radius, x + radius, y + radius);
            SDL_RenderLine(renderer_, x - radius, y + radius, x + radius, y - radius);
        }
        if (!stage_preview && settings_.show_hud) {
            fill(renderer_, {bar_x, 26, bar_width, 18}, {14, 21, 33, 255});
            const float hp = std::clamp(fraction, 0.0f, 1.0f) * bar_width;
            fill(renderer_, {i == 0 ? bar_x : bar_x + bar_width - hp, 26, hp, 18}, teams[i]);
            text_at(renderer_, bar_x, 51, match.character(i).name.substr(0, 34) + "  " + std::to_string(actor.health));
            const auto max_meter = match.meter_max(i);
            if (max_meter > 0) {
                const float meter = 150.0f * actor.meter / max_meter;
                const float meter_x = i == 0 ? bar_x : bar_x + bar_width - 150;
                fill(renderer_, {meter_x, 66, 150, 6}, {14, 21, 33, 255});
                fill(renderer_, {i == 0 ? meter_x : meter_x + 150 - meter, 66, meter, 6},
                    {255, 215, 106, 255});
            }
            if (match.team_size() > 1) {
                const auto& team = state.teams[i];
                const auto slot_width = (bar_width - 5) / static_cast<float>(match.team_size() - 1);
                std::size_t bench = 0;
                for (std::size_t member = 0; member < match.team_size(); ++member) {
                    if (member == team.active) continue;
                    const auto x = bar_x + static_cast<float>(bench++) * (slot_width + 5);
                    const auto health = static_cast<float>(match.member_health(i, member)) /
                        match.team_character(i, member).max_health;
                    fill(renderer_, {x, 74, slot_width, 5}, {14, 21, 33, 255});
                    fill(renderer_, {x, 74, slot_width * health, 5}, {130, 173, 167, 255});
                }
                if (match.tag_rules().manual) {
                    if (team.cooldown || match.tag_ready(i)) {
                        const auto label = team.cooldown ? std::to_string(team.cooldown) : "TAG";
                        text_at(renderer_, width / 2.0f + (i == 0 ? -88 : 48), 67, label);
                    }
                }
            }
            const auto& opponent = state.fighters[1 - i];
            if (opponent.combo_hits > 1) {
                text_at(renderer_, bar_x, 82, std::to_string(opponent.combo_hits) + " hits / " +
                    std::to_string(opponent.combo_damage) + " damage");
            }
            float gauge_y = 97;
            for (std::size_t index = 0; index < actor.gameplay.resources.size(); ++index) {
                const auto& resource = match.character(i).gameplay.resources[index];
                if (!resource.gauge) continue;
                text_at(renderer_, bar_x, gauge_y, resource.name.substr(0, 18));
                const float gauge_x = bar_x + 153;
                fill(renderer_, {gauge_x, gauge_y + 2, 100, 6}, {14, 21, 33, 255});
                fill(renderer_, {gauge_x, gauge_y + 2, 100.0f * actor.gameplay.resources[index] / resource.maximum, 6},
                    teams[i]);
                gauge_y += 12;
            }
        }
    }
    if (!stage.foreground.empty()) {
        try {
            auto* foreground = sprites_.load(path_to_utf8(sprite_path(manifest, stage.foreground)));
            SDL_SetTextureScaleMode(foreground, settings_.display.art_filter == TextureFilter::Nearest ?
                SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
            const SDL_FRect area{0, camera.ground_screen, width, height - camera.ground_screen};
            SDL_RenderTexture(renderer_, foreground, nullptr, &area);
        } catch (const std::exception& failure) {
            diagnostic_ = failure.what();
        }
    }

    if (stage_preview) {
        for (auto bound : {stage.left, stage.right}) {
            fill(renderer_, {camera.x(static_cast<float>(bound)), 0, 2, camera.ground_screen}, {223, 185, 110, 255});
        }
        for (auto limit : {stage.camera_left, stage.camera_right}) {
            fill(renderer_, {camera.x(static_cast<float>(limit)), 24, 2, camera.ground_screen - 48},
                {123, 194, 240, 255});
        }
    } else {
        for (const auto& shot : state.projectiles) {
            if (shot.id != 0) {
                const auto area = camera.rect(match.projectile_box(shot));
                fill(renderer_, area, teams[shot.owner]);
                if (boxes) {
                    color(renderer_, indicators[0]);
                    SDL_RenderRect(renderer_, &area);
                }
            }
        }
        if (state.super_freeze > 0) {
            text_at(renderer_, width / 2.0f - 44, 104, "SUPER FREEZE");
        }
        if (stage.round_seconds != 0 && settings_.show_hud) {
            const auto used_seconds = state.round_ticks / match.tick_rate();
            const auto timer = std::max(0, stage.round_seconds - static_cast<int>(used_seconds));
            text_at(renderer_, width / 2.0f - 10, 28, std::to_string(timer));
        }
        if (state.result != RoundResult::Fighting) {
            fill(renderer_, {width / 2.0f - 116, 219, 232, 60}, {13, 19, 30, 255});
            text_at(renderer_, width / 2.0f - 48, 246, result_text(state.result));
        }
        if (boxes) {
            for (std::size_t i = 0; i < state.fighters.size(); ++i) {
                const auto& actor = state.fighters[i];
                auto line = std::string(motion_names[static_cast<std::size_t>(actor.motion)]) +
                    "  frame " + std::to_string(actor.motion_tick + 1);
                if (actor.attack_slot != no_attack) {
                    const auto& attack = match.character(i).attacks[actor.attack_slot];
                    const char* phase = actor.motion_tick < static_cast<unsigned>(attack.startup) ? "startup"
                        : (match.active_attack(i) ? "active" : "recovery");
                    line = attack.name + "  " + phase + "  " + std::to_string(actor.motion_tick + 1) +
                        "/" + std::to_string(attack.length());
                }
                text_at(renderer_, i == 0 ? 28.0f : width - 398.0f, 477, line.substr(0, 45));
            }
            text_at(renderer_, 28, 499, "Tick " + std::to_string(state.tick) + "  freeze " + std::to_string(state.hitstop));
        }
    }
    if (settings_.show_stage || stage_preview) text_at(renderer_, 28, 518, stage.name.substr(0, 70));
    return target_.get();
}
}
