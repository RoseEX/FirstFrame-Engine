#include "platform/match_audio.hpp"
#include "project/project.hpp"
#include <limits>
#include <stdexcept>

namespace firstframe {
void MatchAudio::Track::load(const std::filesystem::path& manifest, const std::string& asset, int volume) {
    if (asset.empty() || volume == 0) return;
    const auto source = sound_path(manifest, asset);
    if (std::filesystem::file_size(source) > 64 * 1024 * 1024)
        throw std::runtime_error("WAV clips may use at most 64 MiB.");
    const auto path = path_to_utf8(source);
    SDL_AudioSpec format{};
    std::uint8_t* data = nullptr;
    if (!SDL_LoadWAV(path.c_str(), &format, &data, &length)) throw std::runtime_error(SDL_GetError());
    bytes.reset(data);
    if (length == 0 || length > std::numeric_limits<int>::max()) throw std::runtime_error("Invalid audio clip length.");
    stream.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, nullptr, nullptr));
    if (!stream || !SDL_SetAudioStreamGain(stream.get(), volume / 100.0f) ||
        !SDL_ResumeAudioStreamDevice(stream.get())) throw std::runtime_error(SDL_GetError());
}

void MatchAudio::Track::play(bool restart) const {
    if (!stream) return;
    if (restart) SDL_ClearAudioStream(stream.get());
    SDL_PutAudioStreamData(stream.get(), bytes.get(), static_cast<int>(length));
}

void MatchAudio::clear() {
    music_ = {};
    hit_ = {};
    block_ = {};
    diagnostic_.clear();
    paused_ = false;
}

void MatchAudio::configure(const std::filesystem::path& manifest, const GameSettings& game, const Stage& stage) {
    clear();
    if (stage.music.empty() && game.hit_sound.empty() && game.block_sound.empty()) return;
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        diagnostic_ = SDL_GetError();
        return;
    }
    const auto load = [&](Track& track, const std::string& asset, int volume) {
        try {
            track.load(manifest, asset, volume);
        } catch (const std::exception& failure) {
            track = {};
            if (diagnostic_.empty()) diagnostic_ = "Audio: " + std::string(failure.what());
        }
    };
    load(music_, stage.music, game.music_volume);
    load(hit_, game.hit_sound, game.effects_volume);
    load(block_, game.block_sound, game.effects_volume);
    pump();
}

void MatchAudio::events(std::span<const MatchEvent> events) {
    for (const auto& event : events) {
        if (event.kind == EventKind::Blocked) block_.play(true);
        if (event.kind == EventKind::Hit || event.kind == EventKind::CounterHit || event.kind == EventKind::Throw)
            hit_.play(true);
    }
}

void MatchAudio::pump() {
    if (!paused_ && music_.stream && SDL_GetAudioStreamQueued(music_.stream.get()) == 0) music_.play(false);
}

void MatchAudio::pause(bool paused) {
    if (paused_ == paused) return;
    paused_ = paused;
    for (const auto* track : {&music_, &hit_, &block_}) {
        if (!track->stream) continue;
        if (paused) SDL_PauseAudioStreamDevice(track->stream.get());
        else SDL_ResumeAudioStreamDevice(track->stream.get());
    }
}
}
