#pragma once

#include <SDL2/SDL.h>

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "core/settings.h"
#include "media/avplayer_api.h"

namespace media {

enum class PlayerState { Idle, Opening, Buffering, Playing, Paused, Ended, Error };

// Wraps libSceAvPlayer: it demuxes and decodes HTTP(S)/HLS streams and local
// files, and hands NV12 video frames plus interleaved PCM back to the caller.
// Frames are pumped from the render loop through `update()`.
class Player {
public:
    ~Player();

    bool init(SDL_Renderer* renderer);
    void shutdown();

    bool open(const std::string& url, const std::string& title, bool loop = false);
    void close();

    // Pumps decoded frames; call once per rendered frame.
    void update();
    // Draws the current video frame into `area`, honouring the aspect mode.
    void render(const SDL_Rect& area, core::AspectMode mode);

    void pause();
    void resume();
    void togglePause();
    void seekRelative(int seconds);
    void seekTo(int64_t positionMs);

    void setVolume(int percent);
    void setMuted(bool muted);
    int volume() const { return volumePercent_; }
    bool muted() const { return muted_; }

    PlayerState state() const { return state_; }
    bool active() const;
    bool live() const { return durationMs_ <= 0; }
    int64_t positionMs() const { return positionMs_; }
    int64_t durationMs() const { return durationMs_; }
    const std::string& title() const { return title_; }
    const std::string& url() const { return url_; }
    const std::string& error() const { return error_; }
    int videoWidth() const { return frameWidth_; }
    int videoHeight() const { return frameHeight_; }
    // Most recent timed-text (subtitle) cue delivered by the decoder.
    const std::string& subtitle() const { return subtitle_; }

    // Invoked by libSceAvPlayer from its internal thread.
    void onEvent(int32_t eventId, int32_t sourceId, void* data);

private:
    bool ensureTexture(int width, int height);
    void pumpVideo();
    void pumpAudio();
    void readStreamInfo();

    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    SDL_AudioDeviceID audioDevice_ = 0;
    int audioChannels_ = 0;
    int audioSampleRate_ = 0;

    SceAvPlayerHandle handle_ = nullptr;
    PlayerState state_ = PlayerState::Idle;
    std::string url_;
    std::string title_;
    std::string error_;
    std::string subtitle_;

    int frameWidth_ = 0;
    int frameHeight_ = 0;
    float aspectRatio_ = 0.0f;
    int64_t positionMs_ = 0;
    int64_t durationMs_ = 0;
    int volumePercent_ = 100;
    bool muted_ = false;
    bool streamInfoRead_ = false;

    std::vector<uint8_t> chromaU_;
    std::vector<uint8_t> chromaV_;
    std::vector<uint8_t> audioScratch_;
    std::mutex eventMutex_;
};

}  // namespace media
