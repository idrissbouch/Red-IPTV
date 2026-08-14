#pragma once

#include <SDL2/SDL.h>

#include <cstdint>

namespace ui {

struct Color {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;
};

constexpr Color rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { return Color{r, g, b, a}; }

inline Color fromArgb(uint32_t argb) {
    return Color{static_cast<uint8_t>((argb >> 16) & 0xFF), static_cast<uint8_t>((argb >> 8) & 0xFF),
                 static_cast<uint8_t>(argb & 0xFF), static_cast<uint8_t>((argb >> 24) & 0xFF)};
}

// AMOLED-first palette: pure black backgrounds so unlit pixels stay off, with a
// single accent colour used for focus and highlights.
struct Theme {
    Color background = rgba(0, 0, 0);
    Color surface = rgba(10, 10, 10);
    Color surfaceAlt = rgba(18, 18, 18);
    Color outline = rgba(38, 38, 38);
    Color text = rgba(240, 240, 240);
    Color textDim = rgba(150, 150, 150);
    Color textFaint = rgba(96, 96, 96);
    Color accent = rgba(224, 10, 30);
    Color accentDim = rgba(90, 6, 14);
    Color success = rgba(60, 200, 120);
    Color warning = rgba(240, 180, 60);
    Color danger = rgba(230, 70, 70);

    void applyAccent(uint32_t argb) {
        accent = fromArgb(argb);
        accentDim = rgba(static_cast<uint8_t>(accent.r / 3), static_cast<uint8_t>(accent.g / 3),
                         static_cast<uint8_t>(accent.b / 3));
    }

    void applyTrueBlack(bool trueBlack) {
        background = trueBlack ? rgba(0, 0, 0) : rgba(12, 12, 14);
        surface = trueBlack ? rgba(10, 10, 10) : rgba(22, 22, 26);
        surfaceAlt = trueBlack ? rgba(18, 18, 18) : rgba(32, 32, 38);
    }
};

inline SDL_Color toSdl(const Color& color) { return SDL_Color{color.r, color.g, color.b, color.a}; }

}  // namespace ui
