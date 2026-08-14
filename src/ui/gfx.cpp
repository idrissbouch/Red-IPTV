#include "ui/gfx.h"

#include <SDL2/SDL_image.h>

#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "core/util.h"
#include "net/http.h"

namespace ui {
namespace {

constexpr size_t kMaxCachedImages = 220;

void setColor(SDL_Renderer* renderer, const Color& color) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
}

}  // namespace

void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect, const Color& color) {
    setColor(renderer, color);
    SDL_RenderFillRect(renderer, &rect);
}

void strokeRect(SDL_Renderer* renderer, const SDL_Rect& rect, const Color& color) {
    setColor(renderer, color);
    SDL_RenderDrawRect(renderer, &rect);
}

void fillRoundedRect(SDL_Renderer* renderer, const SDL_Rect& rect, int radius,
                     const Color& color) {
    radius = std::max(0, std::min(radius, std::min(rect.w, rect.h) / 2));
    if (radius == 0) {
        fillRect(renderer, rect, color);
        return;
    }

    setColor(renderer, color);
    const SDL_Rect middle{rect.x, rect.y + radius, rect.w, rect.h - radius * 2};
    const SDL_Rect top{rect.x + radius, rect.y, rect.w - radius * 2, radius};
    const SDL_Rect bottom{rect.x + radius, rect.y + rect.h - radius, rect.w - radius * 2, radius};
    SDL_RenderFillRect(renderer, &middle);
    SDL_RenderFillRect(renderer, &top);
    SDL_RenderFillRect(renderer, &bottom);

    for (int dy = 0; dy < radius; ++dy) {
        const int dx = static_cast<int>(std::sqrt(static_cast<double>(radius * radius - dy * dy)));
        const int left = rect.x + radius - dx;
        const int width = dx * 2 + rect.w - radius * 2;
        SDL_RenderDrawLine(renderer, left, rect.y + radius - dy - 1, left + width,
                           rect.y + radius - dy - 1);
        SDL_RenderDrawLine(renderer, left, rect.y + rect.h - radius + dy, left + width,
                           rect.y + rect.h - radius + dy);
    }
}

void fillVerticalGradient(SDL_Renderer* renderer, const SDL_Rect& rect, const Color& top,
                          const Color& bottom) {
    if (rect.h <= 0) return;
    for (int y = 0; y < rect.h; ++y) {
        const float t = static_cast<float>(y) / static_cast<float>(rect.h);
        const Color line{static_cast<uint8_t>(top.r + (bottom.r - top.r) * t),
                         static_cast<uint8_t>(top.g + (bottom.g - top.g) * t),
                         static_cast<uint8_t>(top.b + (bottom.b - top.b) * t),
                         static_cast<uint8_t>(top.a + (bottom.a - top.a) * t)};
        setColor(renderer, line);
        SDL_RenderDrawLine(renderer, rect.x, rect.y + y, rect.x + rect.w, rect.y + y);
    }
}

void drawProgressBar(SDL_Renderer* renderer, const SDL_Rect& rect, float progress,
                     const Color& track, const Color& fill) {
    fillRoundedRect(renderer, rect, rect.h / 2, track);
    const int width = static_cast<int>(static_cast<float>(rect.w) *
                                       std::max(0.0f, std::min(progress, 1.0f)));
    if (width <= 0) return;
    const SDL_Rect filled{rect.x, rect.y, std::max(width, rect.h), rect.h};
    fillRoundedRect(renderer, filled, rect.h / 2, fill);
}

void drawIcon(SDL_Renderer* renderer, Icon icon, const SDL_Rect& rect, const Color& color) {
    setColor(renderer, color);
    const int x = rect.x;
    const int y = rect.y;
    const int w = rect.w;
    const int h = rect.h;

    switch (icon) {
        case Icon::Play:
            for (int i = 0; i < h / 2; ++i) {
                const int len = w - (i * w) / (h / 2 + 1);
                SDL_RenderDrawLine(renderer, x, y + i, x + len, y + i);
                SDL_RenderDrawLine(renderer, x, y + h - i - 1, x + len, y + h - i - 1);
            }
            break;
        case Icon::Pause: {
            const SDL_Rect left{x, y, w / 3, h};
            const SDL_Rect right{x + w - w / 3, y, w / 3, h};
            SDL_RenderFillRect(renderer, &left);
            SDL_RenderFillRect(renderer, &right);
            break;
        }
        case Icon::Live: {
            const SDL_Rect dot{x + w / 4, y + h / 4, w / 2, h / 2};
            fillRoundedRect(renderer, dot, dot.w / 2, color);
            break;
        }
        case Icon::Folder: {
            const SDL_Rect tab{x, y + h / 6, w / 2, h / 6};
            const SDL_Rect body{x, y + h / 3, w, h - h / 3};
            SDL_RenderFillRect(renderer, &tab);
            SDL_RenderFillRect(renderer, &body);
            break;
        }
        case Icon::Film: {
            const SDL_Rect body{x, y + h / 6, w, h - h / 3};
            SDL_RenderDrawRect(renderer, &body);
            for (int i = 1; i < 4; ++i) {
                SDL_RenderDrawLine(renderer, x + (w * i) / 4, body.y, x + (w * i) / 4,
                                   body.y + body.h);
            }
            break;
        }
        case Icon::Cast: {
            const SDL_Rect screen{x, y, w, h - h / 4};
            SDL_RenderDrawRect(renderer, &screen);
            SDL_RenderDrawLine(renderer, x, y + h, x + w / 3, y + h);
            SDL_RenderDrawLine(renderer, x, y + h - h / 6, x + w / 6, y + h - h / 6);
            break;
        }
        case Icon::Usb: {
            const SDL_Rect body{x + w / 3, y, w / 3, h};
            SDL_RenderFillRect(renderer, &body);
            SDL_RenderDrawLine(renderer, x, y + h / 3, x + w, y + h / 3);
            break;
        }
        case Icon::Settings: {
            const SDL_Rect body{x + w / 4, y + h / 4, w / 2, h / 2};
            SDL_RenderDrawRect(renderer, &body);
            SDL_RenderDrawLine(renderer, x, y + h / 2, x + w, y + h / 2);
            SDL_RenderDrawLine(renderer, x + w / 2, y, x + w / 2, y + h);
            break;
        }
        case Icon::Info: {
            const SDL_Rect dot{x + w / 2 - 1, y, 3, 3};
            const SDL_Rect stem{x + w / 2 - 1, y + h / 3, 3, h - h / 3};
            SDL_RenderFillRect(renderer, &dot);
            SDL_RenderFillRect(renderer, &stem);
            break;
        }
        case Icon::Star: {
            for (int i = 0; i < h / 2; ++i) {
                SDL_RenderDrawLine(renderer, x + w / 2 - i, y + i, x + w / 2 + i, y + i);
            }
            for (int i = 0; i < h / 2; ++i) {
                SDL_RenderDrawLine(renderer, x + i, y + h / 2 + i, x + w - i, y + h / 2 + i);
            }
            break;
        }
        case Icon::Search: {
            const SDL_Rect lens{x, y, w - w / 4, h - h / 4};
            SDL_RenderDrawRect(renderer, &lens);
            SDL_RenderDrawLine(renderer, lens.x + lens.w, lens.y + lens.h, x + w, y + h);
            break;
        }
        case Icon::Back: {
            for (int i = 0; i < w / 2; ++i) {
                SDL_RenderDrawLine(renderer, x + i, y + h / 2 - i, x + i, y + h / 2 + i);
            }
            SDL_RenderDrawLine(renderer, x, y + h / 2, x + w, y + h / 2);
            break;
        }
    }
}

namespace {

void drawThickLine(SDL_Renderer* renderer, int x1, int y1, int x2, int y2, int thickness) {
    for (int i = 0; i < std::max(1, thickness); ++i) {
        const int offset = i - thickness / 2;
        if (std::abs(x2 - x1) >= std::abs(y2 - y1)) {
            SDL_RenderDrawLine(renderer, x1, y1 + offset, x2, y2 + offset);
        } else {
            SDL_RenderDrawLine(renderer, x1 + offset, y1, x2 + offset, y2);
        }
    }
}

void drawCircleOutline(SDL_Renderer* renderer, int cx, int cy, int radius, int thickness) {
    for (int t = 0; t < std::max(1, thickness); ++t) {
        const int r = radius - t;
        if (r <= 0) break;
        int x = r;
        int y = 0;
        int err = 1 - r;
        while (x >= y) {
            const int points[8][2] = {{cx + x, cy + y}, {cx + y, cy + x}, {cx - y, cy + x},
                                      {cx - x, cy + y}, {cx - x, cy - y}, {cx - y, cy - x},
                                      {cx + y, cy - x}, {cx + x, cy - y}};
            for (const auto& point : points) SDL_RenderDrawPoint(renderer, point[0], point[1]);
            ++y;
            if (err < 0) {
                err += 2 * y + 1;
            } else {
                --x;
                err += 2 * (y - x) + 1;
            }
        }
    }
}

// Solid arrows of `size` pixels across, centred on (cx, cy).
void fillTriangleUp(SDL_Renderer* renderer, int cx, int cy, int size) {
    for (int i = 0; i < size; ++i) {
        const int half = i / 2;
        SDL_RenderDrawLine(renderer, cx - half, cy - size / 2 + i, cx + half, cy - size / 2 + i);
    }
}

void fillTriangleDown(SDL_Renderer* renderer, int cx, int cy, int size) {
    for (int i = 0; i < size; ++i) {
        const int half = (size - i) / 2;
        SDL_RenderDrawLine(renderer, cx - half, cy - size / 2 + i, cx + half, cy - size / 2 + i);
    }
}

void fillTriangleLeft(SDL_Renderer* renderer, int cx, int cy, int size) {
    for (int i = 0; i < size; ++i) {
        const int half = i / 2;
        SDL_RenderDrawLine(renderer, cx - size / 2 + i, cy - half, cx - size / 2 + i, cy + half);
    }
}

void fillTriangleRight(SDL_Renderer* renderer, int cx, int cy, int size) {
    for (int i = 0; i < size; ++i) {
        const int half = i / 2;
        SDL_RenderDrawLine(renderer, cx + size / 2 - i, cy - half, cx + size / 2 - i, cy + half);
    }
}

}  // namespace

PadButton padButtonFromToken(const std::string& token) {
    const std::string key = core::toLower(core::trim(token));
    if (key == "cross" || key == "x") return PadButton::Cross;
    if (key == "circle" || key == "o") return PadButton::Circle;
    if (key == "square") return PadButton::Square;
    if (key == "triangle") return PadButton::Triangle;
    if (key == "l1") return PadButton::L1;
    if (key == "r1") return PadButton::R1;
    if (key == "l2") return PadButton::L2;
    if (key == "r2") return PadButton::R2;
    if (key == "options") return PadButton::Options;
    if (key == "share") return PadButton::Share;
    if (key == "touchpad") return PadButton::Touchpad;
    if (key == "dpad") return PadButton::Dpad;
    if (key == "dpad-lr") return PadButton::DpadLeftRight;
    if (key == "dpad-ud") return PadButton::DpadUpDown;
    if (key == "lstick") return PadButton::LeftStick;
    if (key == "rstick") return PadButton::RightStick;
    return PadButton::Unknown;
}

bool padButtonIsShape(PadButton button) {
    switch (button) {
        case PadButton::L1:
        case PadButton::R1:
        case PadButton::L2:
        case PadButton::R2:
        case PadButton::Options:
        case PadButton::Share:
        case PadButton::Unknown:
            return false;
        default:
            return true;
    }
}

const char* padButtonLabel(PadButton button) {
    switch (button) {
        case PadButton::L1: return "L1";
        case PadButton::R1: return "R1";
        case PadButton::L2: return "L2";
        case PadButton::R2: return "R2";
        case PadButton::Options: return "OPTIONS";
        case PadButton::Share: return "SHARE";
        default: return "";
    }
}

Color padButtonColor(PadButton button, const Color& fallback) {
    switch (button) {
        case PadButton::Cross: return Color{0x7C, 0x9C, 0xE8, 0xFF};
        case PadButton::Circle: return Color{0xE8, 0x6A, 0x6A, 0xFF};
        case PadButton::Square: return Color{0xE0, 0x6A, 0xC8, 0xFF};
        case PadButton::Triangle: return Color{0x57, 0xC9, 0x9A, 0xFF};
        default: return fallback;
    }
}

void drawPadIcon(SDL_Renderer* renderer, PadButton button, const SDL_Rect& rect,
                 const Color& color) {
    setColor(renderer, color);
    const int cx = rect.x + rect.w / 2;
    const int cy = rect.y + rect.h / 2;
    const int size = std::min(rect.w, rect.h);
    const int radius = std::max(3, size / 2);
    const int thickness = std::max(2, size / 8);

    switch (button) {
        case PadButton::Cross: {
            const int arm = radius - thickness;
            drawThickLine(renderer, cx - arm, cy - arm, cx + arm, cy + arm, thickness);
            drawThickLine(renderer, cx - arm, cy + arm, cx + arm, cy - arm, thickness);
            break;
        }
        case PadButton::Circle:
            drawCircleOutline(renderer, cx, cy, radius - thickness / 2, thickness);
            break;
        case PadButton::Square: {
            const int side = (radius - thickness) * 2;
            for (int t = 0; t < thickness; ++t) {
                const SDL_Rect box{cx - side / 2 + t, cy - side / 2 + t, side - t * 2,
                                   side - t * 2};
                SDL_RenderDrawRect(renderer, &box);
            }
            break;
        }
        case PadButton::Triangle: {
            const int half = radius - thickness / 2;
            for (int t = 0; t < thickness; ++t) {
                SDL_RenderDrawLine(renderer, cx, cy - half + t, cx - half, cy + half - t);
                SDL_RenderDrawLine(renderer, cx, cy - half + t, cx + half, cy + half - t);
                SDL_RenderDrawLine(renderer, cx - half + t, cy + half - t, cx + half - t,
                                   cy + half - t);
            }
            break;
        }
        case PadButton::Dpad: {
            const int arm = radius - thickness / 2;
            const int bar = std::max(3, size / 3);
            const SDL_Rect horizontal{cx - arm, cy - bar / 2, arm * 2, bar};
            const SDL_Rect vertical{cx - bar / 2, cy - arm, bar, arm * 2};
            SDL_RenderFillRect(renderer, &horizontal);
            SDL_RenderFillRect(renderer, &vertical);
            break;
        }
        case PadButton::DpadLeftRight: {
            const int arrow = std::max(4, size / 3);
            fillTriangleLeft(renderer, cx - arrow, cy, arrow);
            fillTriangleRight(renderer, cx + arrow, cy, arrow);
            break;
        }
        case PadButton::DpadUpDown: {
            const int arrow = std::max(4, size / 3);
            fillTriangleUp(renderer, cx, cy - arrow, arrow);
            fillTriangleDown(renderer, cx, cy + arrow, arrow);
            break;
        }
        case PadButton::LeftStick:
        case PadButton::RightStick: {
            drawCircleOutline(renderer, cx, cy, radius - thickness / 2, thickness / 2 + 1);
            const SDL_Rect cap{cx - size / 8, cy - size / 8, size / 4, size / 4};
            fillRoundedRect(renderer, cap, cap.w / 2, color);
            break;
        }
        case PadButton::Touchpad: {
            const int height = (size * 2) / 3;
            const SDL_Rect pad{cx - size / 2, cy - height / 2, size, height};
            SDL_RenderDrawRect(renderer, &pad);
            const SDL_Rect dot{cx - 2, cy - 2, 4, 4};
            SDL_RenderFillRect(renderer, &dot);
            break;
        }
        default:
            break;
    }
}

ImageCache::~ImageCache() { stop(); }

void ImageCache::start(SDL_Renderer* renderer) {
    renderer_ = renderer;
    if (running_.exchange(true)) return;
    thread_ = std::thread([this] { worker(); });
}

void ImageCache::stop() {
    if (!running_.exchange(false)) return;
    condition_.notify_all();
    if (thread_.joinable()) thread_.join();
    clear();
}

void ImageCache::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& entry : textures_) {
        if (entry.second != nullptr) SDL_DestroyTexture(entry.second);
    }
    textures_.clear();
    inFlight_.clear();
    queue_.clear();
    for (Pending& pending : decoded_) {
        if (pending.surface != nullptr) SDL_FreeSurface(pending.surface);
    }
    decoded_.clear();
}

SDL_Texture* ImageCache::get(const std::string& url) {
    if (url.empty()) return nullptr;

    std::lock_guard<std::mutex> lock(mutex_);
    const auto cached = textures_.find(url);
    if (cached != textures_.end()) return cached->second;
    if (inFlight_.count(url) != 0) return nullptr;
    if (textures_.size() >= kMaxCachedImages) return nullptr;

    inFlight_[url] = true;
    queue_.push_back(url);
    condition_.notify_one();
    return nullptr;
}

void ImageCache::worker() {
    while (running_.load()) {
        std::string url;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            condition_.wait_for(lock, std::chrono::milliseconds(200),
                                [this] { return !queue_.empty() || !running_.load(); });
            if (!running_.load()) return;
            if (queue_.empty()) continue;
            url = queue_.front();
            queue_.pop_front();
        }

        std::string bytes;
        if (core::startsWith(core::toLower(url), "http")) {
            const net::HttpResponse response = net::HttpClient::instance().get(url, {}, 8000);
            if (response.ok()) bytes = response.body;
        } else {
            core::readFile(url, &bytes);
        }

        SDL_Surface* surface = nullptr;
        if (!bytes.empty()) {
            SDL_RWops* rw = SDL_RWFromConstMem(bytes.data(), static_cast<int>(bytes.size()));
            if (rw != nullptr) {
                surface = IMG_Load_RW(rw, 1);
            }
        }

        std::lock_guard<std::mutex> lock(mutex_);
        decoded_.push_back({url, surface});
    }
}

void ImageCache::pump() {
    std::deque<Pending> ready;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ready.swap(decoded_);
    }

    for (Pending& pending : ready) {
        SDL_Texture* texture = nullptr;
        if (pending.surface != nullptr) {
            texture = SDL_CreateTextureFromSurface(renderer_, pending.surface);
            if (texture != nullptr) SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
            SDL_FreeSurface(pending.surface);
        }
        std::lock_guard<std::mutex> lock(mutex_);
        textures_[pending.url] = texture;
        inFlight_.erase(pending.url);
    }
}

}  // namespace ui
