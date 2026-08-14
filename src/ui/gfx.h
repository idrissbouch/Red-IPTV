#pragma once

#include <SDL2/SDL.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>

#include "ui/theme.h"

namespace ui {

void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect, const Color& color);
void strokeRect(SDL_Renderer* renderer, const SDL_Rect& rect, const Color& color);
void fillRoundedRect(SDL_Renderer* renderer, const SDL_Rect& rect, int radius, const Color& color);
void fillVerticalGradient(SDL_Renderer* renderer, const SDL_Rect& rect, const Color& top,
                          const Color& bottom);
void drawProgressBar(SDL_Renderer* renderer, const SDL_Rect& rect, float progress,
                     const Color& track, const Color& fill);
// Simple pictogram set drawn with primitives so the app ships without icon art.
enum class Icon { Play, Pause, Live, Folder, Film, Cast, Usb, Settings, Info, Star, Search, Back };
void drawIcon(SDL_Renderer* renderer, Icon icon, const SDL_Rect& rect, const Color& color);

// Downloads and decodes channel logos / posters on a worker thread. Textures are
// created lazily on the render thread inside `pump()`.
class ImageCache {
public:
    ~ImageCache();

    void start(SDL_Renderer* renderer);
    void stop();
    // Returns the texture for `url`, queueing a fetch on first request.
    SDL_Texture* get(const std::string& url);
    // Uploads freshly decoded images; call once per frame.
    void pump();
    void clear();

private:
    void worker();

    struct Pending {
        std::string url;
        SDL_Surface* surface = nullptr;
    };

    SDL_Renderer* renderer_ = nullptr;
    std::thread thread_;
    std::atomic<bool> running_{false};

    std::mutex mutex_;
    std::condition_variable condition_;
    std::deque<std::string> queue_;
    std::deque<Pending> decoded_;
    std::map<std::string, SDL_Texture*> textures_;  // nullptr marks a failed fetch
    std::map<std::string, bool> inFlight_;
};

}  // namespace ui
