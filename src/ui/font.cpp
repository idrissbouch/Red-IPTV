#include "ui/font.h"

#include <algorithm>

#include <orbis/Sysmodule.h>

#include "core/log.h"
#include "core/util.h"

namespace ui {
namespace {

// libSceFreeTypeOl.sprx is not linked in by default: without an explicit load
// the first FreeType call resolves to nothing and the process dies with
// CE-34878-0.
bool loadFreeTypeModule() {
    static bool loaded = false;
    if (loaded) return true;
    const int rc = sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL);
    if (rc < 0) {
        LOGE("font: sceSysmoduleLoadModule(FREETYPE_OL) failed 0x%08X", rc);
        return false;
    }
    loaded = true;
    return true;
}

}  // namespace

FT_Library Font::library_ = nullptr;
int Font::libraryRefs_ = 0;

Font::~Font() { unload(); }

bool Font::load(SDL_Renderer* renderer, const std::string& path, int pixelSize) {
    unload();
    renderer_ = renderer;
    pixelSize_ = pixelSize;

    if (!loadFreeTypeModule()) return false;
    if (library_ == nullptr && FT_Init_FreeType(&library_) != 0) {
        LOGE("font: FT_Init_FreeType failed");
        library_ = nullptr;
        return false;
    }
    if (FT_New_Face(library_, path.c_str(), 0, &face_) != 0) {
        LOGE("font: cannot open %s", path.c_str());
        face_ = nullptr;
        return false;
    }
    ++libraryRefs_;

    FT_Set_Pixel_Sizes(face_, 0, static_cast<FT_UInt>(pixelSize));
    ascender_ = static_cast<int>(face_->size->metrics.ascender >> 6);
    lineHeight_ = static_cast<int>(face_->size->metrics.height >> 6);
    if (lineHeight_ <= 0) lineHeight_ = pixelSize + 4;
    return true;
}

void Font::unload() {
    for (auto& entry : glyphs_) {
        if (entry.second.texture != nullptr) SDL_DestroyTexture(entry.second.texture);
    }
    glyphs_.clear();
    if (face_ != nullptr) {
        FT_Done_Face(face_);
        face_ = nullptr;
        if (--libraryRefs_ <= 0 && library_ != nullptr) {
            FT_Done_FreeType(library_);
            library_ = nullptr;
            libraryRefs_ = 0;
        }
    }
}

const Font::Glyph* Font::glyph(uint32_t codepoint) const {
    const auto cached = glyphs_.find(codepoint);
    if (cached != glyphs_.end()) return &cached->second;
    if (face_ == nullptr) return nullptr;

    if (FT_Load_Char(face_, codepoint, FT_LOAD_RENDER) != 0) return nullptr;

    const FT_GlyphSlot slot = face_->glyph;
    Glyph glyph;
    glyph.width = static_cast<int>(slot->bitmap.width);
    glyph.height = static_cast<int>(slot->bitmap.rows);
    glyph.bearingX = slot->bitmap_left;
    glyph.bearingY = slot->bitmap_top;
    glyph.advance = static_cast<int>(slot->advance.x >> 6);

    if (glyph.width > 0 && glyph.height > 0) {
        // Expand the 8-bit alpha coverage into an ARGB texture of white pixels.
        std::vector<uint32_t> pixels(static_cast<size_t>(glyph.width) *
                                     static_cast<size_t>(glyph.height));
        for (int y = 0; y < glyph.height; ++y) {
            for (int x = 0; x < glyph.width; ++x) {
                const uint8_t coverage = slot->bitmap.buffer[y * slot->bitmap.pitch + x];
                pixels[static_cast<size_t>(y) * glyph.width + x] =
                    (static_cast<uint32_t>(coverage) << 24) | 0x00FFFFFFu;
            }
        }
        glyph.texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888,
                                          SDL_TEXTUREACCESS_STATIC, glyph.width, glyph.height);
        if (glyph.texture != nullptr) {
            SDL_UpdateTexture(glyph.texture, nullptr, pixels.data(),
                              glyph.width * static_cast<int>(sizeof(uint32_t)));
            SDL_SetTextureBlendMode(glyph.texture, SDL_BLENDMODE_BLEND);
        }
    }

    return &glyphs_.emplace(codepoint, glyph).first->second;
}

int Font::measure(const std::string& text) const {
    int width = 0;
    for (const uint32_t codepoint : core::utf8Decode(text)) {
        const Glyph* g = glyph(codepoint);
        if (g != nullptr) width += g->advance;
    }
    return width;
}

std::vector<std::string> Font::wrap(const std::string& text, int maxWidth) const {
    std::vector<std::string> lines;
    if (maxWidth <= 0) {
        lines.push_back(text);
        return lines;
    }

    for (const std::string& paragraph : core::split(text, '\n')) {
        std::string line;
        for (const std::string& word : core::split(paragraph, ' ')) {
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (measure(candidate) <= maxWidth || line.empty()) {
                line = candidate;
            } else {
                lines.push_back(line);
                line = word;
            }
        }
        lines.push_back(line);
    }
    return lines;
}

std::string Font::clip(const std::string& text, int maxWidth) const {
    if (maxWidth <= 0 || measure(text) <= maxWidth) return text;

    const std::vector<uint32_t> codepoints = core::utf8Decode(text);
    const int ellipsisWidth = measure("...");
    std::vector<uint32_t> kept;
    int width = 0;
    for (const uint32_t codepoint : codepoints) {
        const Glyph* g = glyph(codepoint);
        const int advance = g != nullptr ? g->advance : 0;
        if (width + advance + ellipsisWidth > maxWidth) break;
        width += advance;
        kept.push_back(codepoint);
    }
    return core::utf8Encode(kept) + "...";
}

void Font::draw(const std::string& text, int x, int y, const Color& color, Align align,
                int maxWidth) {
    if (face_ == nullptr || text.empty()) return;

    const std::string shown = maxWidth > 0 ? clip(text, maxWidth) : text;
    int penX = x;
    if (align != Align::Left) {
        const int width = measure(shown);
        penX = align == Align::Center ? x - width / 2 : x - width;
    }

    for (const uint32_t codepoint : core::utf8Decode(shown)) {
        const Glyph* g = glyph(codepoint);
        if (g == nullptr) continue;
        if (g->texture != nullptr) {
            SDL_Rect dst{penX + g->bearingX, y + ascender_ - g->bearingY, g->width, g->height};
            SDL_SetTextureColorMod(g->texture, color.r, color.g, color.b);
            SDL_SetTextureAlphaMod(g->texture, color.a);
            SDL_RenderCopy(renderer_, g->texture, nullptr, &dst);
        }
        penX += g->advance;
    }
}

bool FontSet::load(SDL_Renderer* renderer, const std::string& regularPath,
                   const std::string& boldPath, int scalePercent) {
    const auto scaled = [scalePercent](int size) {
        return std::max(10, size * std::max(50, std::min(scalePercent, 200)) / 100);
    };
    const bool ok = title.load(renderer, boldPath, scaled(40)) &&
                    heading.load(renderer, boldPath, scaled(26)) &&
                    body.load(renderer, regularPath, scaled(22)) &&
                    small.load(renderer, regularPath, scaled(18));
    if (!ok) LOGE("font: failed to load UI fonts from %s", regularPath.c_str());
    return ok;
}

}  // namespace ui
