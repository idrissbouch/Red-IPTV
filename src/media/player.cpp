#include "media/player.h"

#include <orbis/Sysmodule.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "core/log.h"
#include "core/util.h"

namespace media {
namespace {

constexpr uint32_t kMaxQueuedAudioBytes = 192 * 1024;

void* avAllocate(void*, uint32_t alignment, uint32_t size) {
    void* memory = nullptr;
    if (alignment < sizeof(void*)) alignment = sizeof(void*);
    // Alignment must be a power of two multiple of sizeof(void*).
    uint32_t aligned = sizeof(void*);
    while (aligned < alignment) aligned <<= 1;
    if (posix_memalign(&memory, aligned, size) != 0) return nullptr;
    return memory;
}

void avDeallocate(void*, void* memory) { free(memory); }

void avEventCallback(void* opaque, int32_t eventId, int32_t sourceId, void* data) {
    auto* player = static_cast<Player*>(opaque);
    if (player != nullptr) player->onEvent(eventId, sourceId, data);
}

// libSceAvPlayer expects a plain path for local files and a full URL for
// network sources.
std::string normalizeSource(const std::string& url) {
    if (core::startsWith(core::toLower(url), "file://")) return url.substr(7);
    return url;
}

}  // namespace

Player::~Player() { shutdown(); }

bool Player::init(SDL_Renderer* renderer) {
    renderer_ = renderer;
    if (sceSysmoduleLoadModule(ORBIS_SYSMODULE_AV_PLAYER) < 0) {
        LOGW("player: sceSysmoduleLoadModule(AvPlayer) failed; playback may be unavailable");
    }
    return true;
}

void Player::shutdown() {
    close();
    if (texture_ != nullptr) {
        SDL_DestroyTexture(texture_);
        texture_ = nullptr;
    }
    if (audioDevice_ != 0) {
        SDL_CloseAudioDevice(audioDevice_);
        audioDevice_ = 0;
    }
}

bool Player::open(const std::string& url, const std::string& title, bool loop) {
    close();

    url_ = url;
    title_ = title.empty() ? core::fileName(url) : title;
    error_.clear();
    subtitle_.clear();
    positionMs_ = 0;
    durationMs_ = 0;
    streamInfoRead_ = false;
    state_ = PlayerState::Opening;

    SceAvPlayerInitData init{};
    init.memoryReplacement.objectPointer = this;
    init.memoryReplacement.allocate = avAllocate;
    init.memoryReplacement.deallocate = avDeallocate;
    init.memoryReplacement.allocateTexture = avAllocate;
    init.memoryReplacement.deallocateTexture = avDeallocate;
    init.eventReplacement.objectPointer = this;
    init.eventReplacement.eventCallback = avEventCallback;
    init.basePriority = 700;
    init.numOutputVideoFrameBuffers = 4;
    init.autoStart = true;
    init.debugLevel = SCE_AVPLAYER_DBG_NONE;
    init.defaultLanguage = "eng";

    handle_ = sceAvPlayerInit(&init);
    if (handle_ == nullptr) {
        state_ = PlayerState::Error;
        error_ = "Could not initialise the video decoder";
        LOGE("player: sceAvPlayerInit failed");
        return false;
    }

    if (loop) sceAvPlayerSetLooping(handle_, true);

    const std::string source = normalizeSource(url);
    const int32_t rc = sceAvPlayerAddSource(handle_, source.c_str());
    if (rc < 0) {
        state_ = PlayerState::Error;
        error_ = "Stream could not be opened (0x" + std::to_string(rc) + ")";
        LOGE("player: sceAvPlayerAddSource(%s) failed 0x%08X", source.c_str(), rc);
        sceAvPlayerClose(handle_);
        handle_ = nullptr;
        return false;
    }

    LOGI("player: opened '%s'", title_.c_str());
    state_ = PlayerState::Buffering;
    return true;
}

void Player::close() {
    if (handle_ != nullptr) {
        sceAvPlayerStop(handle_);
        sceAvPlayerClose(handle_);
        handle_ = nullptr;
    }
    if (audioDevice_ != 0) {
        SDL_ClearQueuedAudio(audioDevice_);
        SDL_PauseAudioDevice(audioDevice_, 1);
    }
    state_ = PlayerState::Idle;
    frameWidth_ = frameHeight_ = 0;
    subtitle_.clear();
}

bool Player::active() const {
    return handle_ != nullptr && (state_ == PlayerState::Playing || state_ == PlayerState::Paused ||
                                  state_ == PlayerState::Buffering);
}

void Player::onEvent(int32_t eventId, int32_t, void* data) {
    std::lock_guard<std::mutex> lock(eventMutex_);
    switch (eventId) {
        case SCE_AVPLAYER_STATE_READY:
            state_ = PlayerState::Playing;
            break;
        case SCE_AVPLAYER_STATE_PLAY:
            state_ = PlayerState::Playing;
            break;
        case SCE_AVPLAYER_STATE_PAUSE:
            state_ = PlayerState::Paused;
            break;
        case SCE_AVPLAYER_STATE_BUFFERING:
            state_ = PlayerState::Buffering;
            break;
        case SCE_AVPLAYER_STATE_STOP:
            state_ = PlayerState::Ended;
            break;
        case SCE_AVPLAYER_TIMED_TEXT_DELIVERY:
            if (data != nullptr) {
                const auto* frame = static_cast<const SceAvPlayerFrameInfo*>(data);
                if (frame->pData != nullptr) {
                    subtitle_.assign(reinterpret_cast<const char*>(frame->pData),
                                     frame->details.subs.textSize);
                }
            }
            break;
        case SCE_AVPLAYER_WARNING_ID:
            LOGW("player: decoder warning");
            break;
        case SCE_AVPLAYER_DRM_ERROR:
            state_ = PlayerState::Error;
            error_ = "Stream is DRM protected";
            break;
        default:
            break;
    }
}

void Player::readStreamInfo() {
    if (handle_ == nullptr || streamInfoRead_) return;
    const int32_t count = sceAvPlayerStreamCount(handle_);
    if (count <= 0) return;

    for (int32_t i = 0; i < count; ++i) {
        SceAvPlayerStreamInfo info{};
        if (sceAvPlayerGetStreamInfo(handle_, static_cast<uint32_t>(i), &info) < 0) continue;
        if (info.duration > 0) {
            durationMs_ = std::max<int64_t>(durationMs_, static_cast<int64_t>(info.duration));
        }
    }
    streamInfoRead_ = true;
}

bool Player::ensureTexture(int width, int height) {
    if (texture_ != nullptr && width == frameWidth_ && height == frameHeight_) return true;
    if (texture_ != nullptr) {
        SDL_DestroyTexture(texture_);
        texture_ = nullptr;
    }
    // IYUV (planar YUV 4:2:0) is converted with SDL's SSE paths on the console.
    texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING,
                                 width, height);
    if (texture_ == nullptr) {
        LOGE("player: SDL_CreateTexture(%dx%d) failed: %s", width, height, SDL_GetError());
        return false;
    }
    frameWidth_ = width;
    frameHeight_ = height;
    chromaU_.resize(static_cast<size_t>(width / 2) * static_cast<size_t>(height / 2));
    chromaV_.resize(chromaU_.size());
    return true;
}

void Player::pumpVideo() {
    SceAvPlayerFrameInfoEx frame{};
    if (!sceAvPlayerGetVideoDataEx(handle_, &frame) || frame.pData == nullptr) return;

    const SceAvPlayerVideoEx& video = frame.details.video;
    const int width = static_cast<int>(video.width);
    const int height = static_cast<int>(video.height);
    if (width <= 0 || height <= 0) return;

    const int pitch = video.pitch > 0 ? static_cast<int>(video.pitch) : width;
    if (!ensureTexture(width, height)) return;
    aspectRatio_ = video.aspectRatio > 0.0f ? video.aspectRatio
                                            : static_cast<float>(width) / static_cast<float>(height);

    // Decoded frames are NV12: a luma plane followed by an interleaved chroma
    // plane. Split the chroma plane so SDL can use its planar YUV converter.
    const auto* base = static_cast<const uint8_t*>(frame.pData);
    const uint8_t* luma = base;
    const uint8_t* chroma = base + static_cast<size_t>(pitch) * static_cast<size_t>(height);
    const int chromaWidth = width / 2;
    const int chromaHeight = height / 2;

    for (int row = 0; row < chromaHeight; ++row) {
        const uint8_t* src = chroma + static_cast<size_t>(row) * static_cast<size_t>(pitch);
        uint8_t* dstU = chromaU_.data() + static_cast<size_t>(row) * chromaWidth;
        uint8_t* dstV = chromaV_.data() + static_cast<size_t>(row) * chromaWidth;
        for (int col = 0; col < chromaWidth; ++col) {
            dstU[col] = src[col * 2];
            dstV[col] = src[col * 2 + 1];
        }
    }

    SDL_UpdateYUVTexture(texture_, nullptr, luma, pitch, chromaU_.data(), chromaWidth,
                         chromaV_.data(), chromaWidth);
    positionMs_ = static_cast<int64_t>(frame.timeStamp);
}

void Player::pumpAudio() {
    SceAvPlayerFrameInfo frame{};
    while (sceAvPlayerGetAudioData(handle_, &frame)) {
        if (frame.pData == nullptr || frame.details.audio.size == 0) break;

        const int channels = frame.details.audio.channelCount > 0 ? frame.details.audio.channelCount : 2;
        const int sampleRate =
            frame.details.audio.sampleRate > 0 ? static_cast<int>(frame.details.audio.sampleRate) : 48000;

        if (audioDevice_ == 0 || channels != audioChannels_ || sampleRate != audioSampleRate_) {
            if (audioDevice_ != 0) SDL_CloseAudioDevice(audioDevice_);
            SDL_AudioSpec want{};
            want.freq = sampleRate;
            want.format = AUDIO_S16SYS;
            want.channels = static_cast<Uint8>(std::min(channels, 2));
            want.samples = 1024;
            SDL_AudioSpec have{};
            audioDevice_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
            if (audioDevice_ == 0) {
                LOGW("player: SDL_OpenAudioDevice failed: %s", SDL_GetError());
                return;
            }
            audioChannels_ = want.channels;
            audioSampleRate_ = sampleRate;
            SDL_PauseAudioDevice(audioDevice_, 0);
        }

        // Drop audio when the queue grows: the console is behind and catching up
        // matters more than a few milliseconds of sound.
        if (SDL_GetQueuedAudioSize(audioDevice_) > kMaxQueuedAudioBytes) continue;

        const uint32_t size = frame.details.audio.size;
        const int gain = muted_ ? 0 : std::min(volumePercent_, 100) * SDL_MIX_MAXVOLUME / 100;
        if (gain >= SDL_MIX_MAXVOLUME) {
            SDL_QueueAudio(audioDevice_, frame.pData, size);
        } else {
            audioScratch_.assign(size, 0);
            if (gain > 0) {
                SDL_MixAudioFormat(audioScratch_.data(), frame.pData, AUDIO_S16SYS, size, gain);
            }
            SDL_QueueAudio(audioDevice_, audioScratch_.data(), size);
        }
    }
}

void Player::update() {
    if (handle_ == nullptr) return;

    if (!sceAvPlayerIsActive(handle_)) {
        if (state_ == PlayerState::Playing || state_ == PlayerState::Buffering) {
            state_ = PlayerState::Ended;
        }
        return;
    }

    readStreamInfo();
    pumpVideo();
    pumpAudio();

    const uint64_t current = sceAvPlayerCurrentTime(handle_);
    if (current > 0) positionMs_ = static_cast<int64_t>(current);
    if (state_ == PlayerState::Buffering && frameWidth_ > 0) state_ = PlayerState::Playing;
}

void Player::render(const SDL_Rect& area, core::AspectMode mode) {
    if (texture_ == nullptr || frameWidth_ == 0 || frameHeight_ == 0) return;

    SDL_Rect target = area;
    if (mode != core::AspectMode::Stretch) {
        const float videoAspect = aspectRatio_ > 0.0f
                                      ? aspectRatio_
                                      : static_cast<float>(frameWidth_) / static_cast<float>(frameHeight_);
        const float areaAspect = static_cast<float>(area.w) / static_cast<float>(area.h);
        const bool wider = videoAspect > areaAspect;
        const bool fillArea = mode == core::AspectMode::Fill || mode == core::AspectMode::Zoom;

        if (wider != fillArea) {
            target.h = static_cast<int>(static_cast<float>(area.w) / videoAspect);
            target.w = area.w;
        } else {
            target.w = static_cast<int>(static_cast<float>(area.h) * videoAspect);
            target.h = area.h;
        }
        if (mode == core::AspectMode::Zoom) {
            target.w = static_cast<int>(target.w * 1.08f);
            target.h = static_cast<int>(target.h * 1.08f);
        }
        target.x = area.x + (area.w - target.w) / 2;
        target.y = area.y + (area.h - target.h) / 2;
    }

    SDL_RenderCopy(renderer_, texture_, nullptr, &target);
}

void Player::pause() {
    if (handle_ == nullptr || state_ != PlayerState::Playing) return;
    sceAvPlayerPause(handle_);
    state_ = PlayerState::Paused;
    if (audioDevice_ != 0) SDL_PauseAudioDevice(audioDevice_, 1);
}

void Player::resume() {
    if (handle_ == nullptr || state_ != PlayerState::Paused) return;
    sceAvPlayerResume(handle_);
    state_ = PlayerState::Playing;
    if (audioDevice_ != 0) SDL_PauseAudioDevice(audioDevice_, 0);
}

void Player::togglePause() {
    if (state_ == PlayerState::Paused) {
        resume();
    } else {
        pause();
    }
}

void Player::seekTo(int64_t positionMs) {
    if (handle_ == nullptr || live()) return;
    const int64_t clamped = std::max<int64_t>(0, std::min(positionMs, durationMs_ - 1000));
    if (audioDevice_ != 0) SDL_ClearQueuedAudio(audioDevice_);
    sceAvPlayerJumpToTime(handle_, static_cast<uint64_t>(clamped));
    positionMs_ = clamped;
}

void Player::seekRelative(int seconds) {
    seekTo(positionMs_ + static_cast<int64_t>(seconds) * 1000);
}

void Player::setVolume(int percent) { volumePercent_ = std::max(0, std::min(percent, 100)); }

void Player::setMuted(bool muted) { muted_ = muted; }

}  // namespace media
