#pragma once

#include <SDL2/SDL.h>

#include <functional>
#include <string>
#include <vector>

#include "ui/font.h"
#include "ui/gfx.h"
#include "ui/input.h"
#include "ui/theme.h"

namespace ui {

// Everything a widget or screen needs in order to draw itself.
struct UiContext {
    SDL_Renderer* renderer = nullptr;
    FontSet* fonts = nullptr;
    Theme* theme = nullptr;
    ImageCache* images = nullptr;
    int width = 1280;
    int height = 720;
};

struct ListItem {
    std::string title;
    std::string subtitle;
    std::string badge;       // right-aligned tag, e.g. "LIVE" or a duration
    std::string imageUrl;
    Icon icon = Icon::Film;
    bool favorite = false;
    bool container = false;  // draws a chevron
    bool dimmed = false;
    std::string payload;     // opaque id for the owning screen
};

// Vertical list with logo thumbnails, keyboard-style repeat navigation and
// page jumps. Selection state survives `setItems` when the list is unchanged.
class ListView {
public:
    void setItems(std::vector<ListItem> items, bool keepSelection = false);
    const std::vector<ListItem>& items() const { return items_; }
    std::vector<ListItem>& mutableItems() { return items_; }
    bool empty() const { return items_.empty(); }
    size_t size() const { return items_.size(); }

    int selected() const { return selected_; }
    void select(int index);
    const ListItem* current() const;
    void move(int delta);
    // Returns true when the action was consumed as navigation.
    bool handleAction(Action action);

    void setRowHeight(int height) { rowHeight_ = height; }
    void setShowImages(bool show) { showImages_ = show; }
    void render(const UiContext& ctx, const SDL_Rect& area);

private:
    void clampScroll(int visibleRows);

    std::vector<ListItem> items_;
    int selected_ = 0;
    int scroll_ = 0;
    int rowHeight_ = 64;
    bool showImages_ = true;
};

// Poster grid used for VOD and series.
class PosterGrid {
public:
    void setItems(std::vector<ListItem> items, bool keepSelection = false);
    const std::vector<ListItem>& items() const { return items_; }
    bool empty() const { return items_.empty(); }
    int selected() const { return selected_; }
    const ListItem* current() const;
    void select(int index);
    bool handleAction(Action action);
    void render(const UiContext& ctx, const SDL_Rect& area);

private:
    std::vector<ListItem> items_;
    int selected_ = 0;
    int scrollRow_ = 0;
    int columns_ = 5;
    int rows_ = 2;
};

// Grid on-screen keyboard, used for portal credentials, URLs and search terms.
class Keyboard {
public:
    void open(const std::string& title, const std::string& initialText, bool password = false,
              std::function<void(const std::string&)> onAccept = nullptr);
    void close() { visible_ = false; }
    bool visible() const { return visible_; }
    const std::string& text() const { return text_; }
    bool handleAction(Action action);
    void render(const UiContext& ctx);

private:
    const std::vector<std::string>& layout() const;

    bool visible_ = false;
    bool password_ = false;
    bool shift_ = false;
    bool symbols_ = false;
    int row_ = 0;
    int column_ = 0;
    std::string title_;
    std::string text_;
    std::function<void(const std::string&)> onAccept_;
};

// Transient status message shown at the bottom of the screen.
class Toast {
public:
    void show(const std::string& message, int milliseconds = 2600);
    void render(const UiContext& ctx);
    void clear() { until_ = 0; }

private:
    std::string message_;
    uint64_t until_ = 0;
};

// Modal list of choices ("Play", "Add to favourites", ...).
class Dialog {
public:
    void open(const std::string& title, std::vector<std::string> options,
              std::function<void(int)> onChoose);
    void open(const std::string& title, const std::string& body, std::vector<std::string> options,
              std::function<void(int)> onChoose);
    void openMessage(const std::string& title, const std::string& body);
    void close() { visible_ = false; }
    bool visible() const { return visible_; }
    bool handleAction(Action action);
    void render(const UiContext& ctx);

private:
    bool visible_ = false;
    int selected_ = 0;
    std::string title_;
    std::string body_;
    std::vector<std::string> options_;
    std::function<void(int)> onChoose_;
};

// Indeterminate spinner plus label, drawn while background work is running.
void drawSpinner(const UiContext& ctx, const SDL_Rect& area, const std::string& label);
void drawEmptyState(const UiContext& ctx, const SDL_Rect& area, const std::string& title,
                    const std::string& hint);
// Draws a single DualShock badge and returns its width.
int drawPadBadge(const UiContext& ctx, PadButton button, int x, int y, int height);
// `hints` maps a comma separated list of pad tokens ("cross", "l1,r1", "dpad-lr")
// to the action label shown next to the badges.
void drawButtonHints(const UiContext& ctx, const SDL_Rect& area,
                     const std::vector<std::pair<std::string, std::string>>& hints);

}  // namespace ui
