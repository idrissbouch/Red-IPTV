#pragma once

#include <SDL2/SDL.h>
#include "ui/freetype_api.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "ui/theme.h"

namespace ui {

enum class Align { Left, Center, Right };

// FreeType-backed text renderer with a per-glyph texture cache. Glyphs are
// rendered white and tinted at draw time so a single cache serves every colour.
class Font {
public:
    ~Font();

    bool load(SDL_Renderer* renderer, const std::string& path, int pixelSize);
    void unload();
    bool valid() const { return face_ != nullptr; }

    int lineHeight() const { return lineHeight_; }
    int ascender() const { return ascender_; }
    int measure(const std::string& text) const;
    // Splits `text` into lines that each fit within `maxWidth` pixels.
    std::vector<std::string> wrap(const std::string& text, int maxWidth) const;
    // Truncates with a trailing ellipsis so the result fits `maxWidth`.
    std::string clip(const std::string& text, int maxWidth) const;

    void draw(const std::string& text, int x, int y, const Color& color, Align align = Align::Left,
              int maxWidth = 0);

private:
    struct Glyph {
        SDL_Texture* texture = nullptr;
        int width = 0;
        int height = 0;
        int bearingX = 0;
        int bearingY = 0;
        int advance = 0;
    };

    const Glyph* glyph(uint32_t codepoint) const;

    static FT_Library library_;
    static int libraryRefs_;

    SDL_Renderer* renderer_ = nullptr;
    FT_Face face_ = nullptr;
    int pixelSize_ = 24;
    int lineHeight_ = 28;
    int ascender_ = 22;
    mutable std::map<uint32_t, Glyph> glyphs_;
};

// The four sizes used across the UI, loaded once at start-up.
struct FontSet {
    Font title;
    Font heading;
    Font body;
    Font small;

    bool load(SDL_Renderer* renderer, const std::string& regularPath, const std::string& boldPath,
              int scalePercent);
};

}  // namespace ui
