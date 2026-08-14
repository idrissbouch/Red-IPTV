#include "ui/widgets.h"

#include <algorithm>
#include <cmath>

#include "core/util.h"
#include "ui/syskeyboard.h"

namespace ui {
namespace {

const std::vector<std::string> kLower = {"abcdefghij", "klmnopqrst", "uvwxyz0123", "456789.-_/",
                                         "@:?&=+%#~ "};
const std::vector<std::string> kUpper = {"ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ0123", "456789.-_/",
                                         "@:?&=+%#~ "};
const std::vector<std::string> kSymbols = {"!\"$^*()[]", "{}<>|\\;',", "`\?/+-=_~:", ".@#%&0123",
                                           "456789 ()"};

}  // namespace

void ListView::setItems(std::vector<ListItem> items, bool keepSelection) {
    const int previous = selected_;
    items_ = std::move(items);
    if (keepSelection) {
        selected_ = std::max(0, std::min(previous, static_cast<int>(items_.size()) - 1));
    } else {
        selected_ = 0;
        scroll_ = 0;
    }
}

void ListView::select(int index) {
    if (items_.empty()) {
        selected_ = 0;
        return;
    }
    selected_ = std::max(0, std::min(index, static_cast<int>(items_.size()) - 1));
}

const ListItem* ListView::current() const {
    if (items_.empty() || selected_ < 0 || selected_ >= static_cast<int>(items_.size())) {
        return nullptr;
    }
    return &items_[static_cast<size_t>(selected_)];
}

void ListView::move(int delta) {
    if (items_.empty()) return;
    const int count = static_cast<int>(items_.size());
    selected_ = (selected_ + delta) % count;
    if (selected_ < 0) selected_ += count;
}

bool ListView::handleAction(Action action) {
    switch (action) {
        case Action::Up: move(-1); return true;
        case Action::Down: move(1); return true;
        case Action::PageUp: move(-8); return true;
        case Action::PageDown: move(8); return true;
        default: return false;
    }
}

void ListView::clampScroll(int visibleRows) {
    if (visibleRows <= 0) return;
    if (selected_ < scroll_) scroll_ = selected_;
    if (selected_ >= scroll_ + visibleRows) scroll_ = selected_ - visibleRows + 1;
    const int maxScroll = std::max(0, static_cast<int>(items_.size()) - visibleRows);
    scroll_ = std::max(0, std::min(scroll_, maxScroll));
}

void ListView::render(const UiContext& ctx, const SDL_Rect& area) {
    const Theme& theme = *ctx.theme;
    const int visibleRows = area.h / rowHeight_;
    clampScroll(visibleRows);

    for (int row = 0; row < visibleRows; ++row) {
        const int index = scroll_ + row;
        if (index >= static_cast<int>(items_.size())) break;
        const ListItem& item = items_[static_cast<size_t>(index)];
        const bool focused = index == selected_;

        SDL_Rect rowRect{area.x, area.y + row * rowHeight_, area.w, rowHeight_ - 6};
        if (focused) {
            fillRoundedRect(ctx.renderer, rowRect, 10, theme.surfaceAlt);
            const SDL_Rect marker{rowRect.x, rowRect.y + 8, 4, rowRect.h - 16};
            fillRoundedRect(ctx.renderer, marker, 2, theme.accent);
        } else if (index % 2 == 1) {
            fillRoundedRect(ctx.renderer, rowRect, 10, theme.surface);
        }

        int textX = rowRect.x + 18;
        if (showImages_) {
            const SDL_Rect thumb{rowRect.x + 14, rowRect.y + 8, rowRect.h - 16, rowRect.h - 16};
            SDL_Texture* texture =
                ctx.images != nullptr ? ctx.images->get(item.imageUrl) : nullptr;
            if (texture != nullptr) {
                fillRoundedRect(ctx.renderer, thumb, 6, theme.surface);
                SDL_RenderCopy(ctx.renderer, texture, nullptr, &thumb);
            } else {
                fillRoundedRect(ctx.renderer, thumb, 6, theme.surface);
                const SDL_Rect glyph{thumb.x + thumb.w / 4, thumb.y + thumb.h / 4, thumb.w / 2,
                                     thumb.h / 2};
                drawIcon(ctx.renderer, item.icon, glyph,
                         focused ? theme.accent : theme.textFaint);
            }
            textX = thumb.x + thumb.w + 16;
        }

        const Color titleColor = item.dimmed ? theme.textDim : theme.text;
        int badgeWidth = 0;
        if (!item.badge.empty()) {
            badgeWidth = ctx.fonts->small.measure(item.badge) + 24;
            const SDL_Rect badge{rowRect.x + rowRect.w - badgeWidth - 16, rowRect.y + rowRect.h / 2 - 14,
                                 badgeWidth, 28};
            fillRoundedRect(ctx.renderer, badge, 14, focused ? theme.accentDim : theme.surfaceAlt);
            ctx.fonts->small.draw(item.badge, badge.x + badge.w / 2, badge.y + 4,
                                  focused ? theme.text : theme.textDim, Align::Center);
            badgeWidth += 24;
        }
        if (item.favorite) {
            const SDL_Rect star{rowRect.x + rowRect.w - badgeWidth - 34, rowRect.y + rowRect.h / 2 - 10,
                                20, 20};
            drawIcon(ctx.renderer, Icon::Star, star, theme.accent);
            badgeWidth += 40;
        }

        const int textWidth = rowRect.w - (textX - rowRect.x) - badgeWidth - 24;
        if (item.subtitle.empty()) {
            ctx.fonts->body.draw(item.title, textX, rowRect.y + (rowRect.h - ctx.fonts->body.lineHeight()) / 2,
                                 titleColor, Align::Left, textWidth);
        } else {
            ctx.fonts->body.draw(item.title, textX, rowRect.y + 8, titleColor, Align::Left, textWidth);
            ctx.fonts->small.draw(item.subtitle, textX, rowRect.y + 8 + ctx.fonts->body.lineHeight(),
                                  theme.textDim, Align::Left, textWidth);
        }
    }

    if (static_cast<int>(items_.size()) > visibleRows && visibleRows > 0) {
        const SDL_Rect track{area.x + area.w - 6, area.y, 4, area.h};
        fillRoundedRect(ctx.renderer, track, 2, theme.surfaceAlt);
        const float ratio = static_cast<float>(visibleRows) / static_cast<float>(items_.size());
        const int thumbHeight = std::max(24, static_cast<int>(area.h * ratio));
        const float position = static_cast<float>(scroll_) /
                               static_cast<float>(std::max<size_t>(1, items_.size() - visibleRows));
        const SDL_Rect thumb{track.x, area.y + static_cast<int>((area.h - thumbHeight) * position), 4,
                             thumbHeight};
        fillRoundedRect(ctx.renderer, thumb, 2, theme.accent);
    }
}

void PosterGrid::setItems(std::vector<ListItem> items, bool keepSelection) {
    const int previous = selected_;
    items_ = std::move(items);
    if (keepSelection) {
        selected_ = std::max(0, std::min(previous, static_cast<int>(items_.size()) - 1));
    } else {
        selected_ = 0;
        scrollRow_ = 0;
    }
}

const ListItem* PosterGrid::current() const {
    if (items_.empty() || selected_ < 0 || selected_ >= static_cast<int>(items_.size())) {
        return nullptr;
    }
    return &items_[static_cast<size_t>(selected_)];
}

void PosterGrid::select(int index) {
    if (items_.empty()) return;
    selected_ = std::max(0, std::min(index, static_cast<int>(items_.size()) - 1));
}

bool PosterGrid::handleAction(Action action) {
    if (items_.empty()) return false;
    const int count = static_cast<int>(items_.size());
    switch (action) {
        case Action::Left: selected_ = std::max(0, selected_ - 1); return true;
        case Action::Right: selected_ = std::min(count - 1, selected_ + 1); return true;
        case Action::Up: selected_ = std::max(0, selected_ - columns_); return true;
        case Action::Down: selected_ = std::min(count - 1, selected_ + columns_); return true;
        case Action::PageUp: selected_ = std::max(0, selected_ - columns_ * rows_); return true;
        case Action::PageDown:
            selected_ = std::min(count - 1, selected_ + columns_ * rows_);
            return true;
        default: return false;
    }
}

void PosterGrid::render(const UiContext& ctx, const SDL_Rect& area) {
    const Theme& theme = *ctx.theme;
    const int gap = 16;
    const int cellWidth = (area.w - gap * (columns_ - 1)) / columns_;
    const int cellHeight = static_cast<int>(cellWidth * 1.5f) + ctx.fonts->small.lineHeight() + 8;
    rows_ = std::max(1, area.h / (cellHeight + gap));

    const int selectedRow = selected_ / columns_;
    if (selectedRow < scrollRow_) scrollRow_ = selectedRow;
    if (selectedRow >= scrollRow_ + rows_) scrollRow_ = selectedRow - rows_ + 1;

    for (int row = 0; row < rows_; ++row) {
        for (int column = 0; column < columns_; ++column) {
            const int index = (scrollRow_ + row) * columns_ + column;
            if (index >= static_cast<int>(items_.size())) return;
            const ListItem& item = items_[static_cast<size_t>(index)];
            const bool focused = index == selected_;

            const int x = area.x + column * (cellWidth + gap);
            const int y = area.y + row * (cellHeight + gap);
            const SDL_Rect poster{x, y, cellWidth, static_cast<int>(cellWidth * 1.5f)};

            fillRoundedRect(ctx.renderer, poster, 10, theme.surface);
            SDL_Texture* texture = ctx.images != nullptr ? ctx.images->get(item.imageUrl) : nullptr;
            if (texture != nullptr) {
                SDL_RenderCopy(ctx.renderer, texture, nullptr, &poster);
            } else {
                const SDL_Rect glyph{poster.x + poster.w / 3, poster.y + poster.h / 2 - poster.w / 6,
                                     poster.w / 3, poster.w / 3};
                drawIcon(ctx.renderer, item.icon, glyph, theme.textFaint);
            }
            if (focused) {
                const SDL_Rect focus{poster.x - 3, poster.y - 3, poster.w + 6, poster.h + 6};
                strokeRect(ctx.renderer, focus, theme.accent);
                strokeRect(ctx.renderer, poster, theme.accent);
            }
            if (item.favorite) {
                const SDL_Rect star{poster.x + poster.w - 26, poster.y + 8, 18, 18};
                drawIcon(ctx.renderer, Icon::Star, star, theme.accent);
            }
            ctx.fonts->small.draw(item.title, poster.x, poster.y + poster.h + 4,
                                  focused ? theme.text : theme.textDim, Align::Left, cellWidth);
        }
    }
}

void Keyboard::open(const std::string& title, const std::string& initialText, bool password,
                    std::function<void(const std::string&)> onAccept) {
    // Prefer the console's own IME; the drawn grid below is the fallback for
    // when the dialog is unavailable.
    std::string typed;
    switch (syskeyboard::prompt(title, initialText, password, &typed)) {
        case syskeyboard::Result::Accepted:
            visible_ = false;
            if (onAccept) onAccept(typed);
            return;
        case syskeyboard::Result::Cancelled:
            visible_ = false;
            return;
        case syskeyboard::Result::Unavailable:
            break;
    }

    visible_ = true;
    title_ = title;
    text_ = initialText;
    password_ = password;
    onAccept_ = std::move(onAccept);
    row_ = 0;
    column_ = 0;
    shift_ = false;
    symbols_ = false;
}

const std::vector<std::string>& Keyboard::layout() const {
    if (symbols_) return kSymbols;
    return shift_ ? kUpper : kLower;
}

bool Keyboard::handleAction(Action action) {
    if (!visible_) return false;
    const std::vector<std::string>& rows = layout();

    switch (action) {
        case Action::Up: row_ = (row_ + static_cast<int>(rows.size()) - 1) % static_cast<int>(rows.size()); break;
        case Action::Down: row_ = (row_ + 1) % static_cast<int>(rows.size()); break;
        case Action::Left: column_ = (column_ + 9) % 10; break;
        case Action::Right: column_ = (column_ + 1) % 10; break;
        case Action::Confirm: {
            const std::string& line = rows[static_cast<size_t>(row_)];
            if (column_ < static_cast<int>(line.size())) text_.push_back(line[static_cast<size_t>(column_)]);
            break;
        }
        case Action::Favorite:  // square: backspace
            if (!text_.empty()) text_.pop_back();
            break;
        case Action::Context:  // triangle: shift / symbols
            if (shift_ && !symbols_) {
                symbols_ = true;
                shift_ = false;
            } else if (symbols_) {
                symbols_ = false;
            } else {
                shift_ = true;
            }
            break;
        case Action::PageUp: text_.push_back(' '); break;
        case Action::Menu:  // options: accept
            visible_ = false;
            if (onAccept_) onAccept_(text_);
            return true;
        case Action::Back:
            visible_ = false;
            return true;
        default:
            return false;
    }
    return true;
}

void Keyboard::render(const UiContext& ctx) {
    if (!visible_) return;
    const Theme& theme = *ctx.theme;

    const SDL_Rect shade{0, 0, ctx.width, ctx.height};
    fillRect(ctx.renderer, shade, rgba(0, 0, 0, 220));

    const int panelWidth = std::min(760, ctx.width - 80);
    const int panelHeight = 420;
    const SDL_Rect panel{(ctx.width - panelWidth) / 2, (ctx.height - panelHeight) / 2, panelWidth,
                         panelHeight};
    fillRoundedRect(ctx.renderer, panel, 16, theme.surface);
    strokeRect(ctx.renderer, panel, theme.outline);

    ctx.fonts->heading.draw(title_, panel.x + 24, panel.y + 18, theme.text);

    const SDL_Rect field{panel.x + 24, panel.y + 68, panel.w - 48, 44};
    fillRoundedRect(ctx.renderer, field, 8, theme.background);
    strokeRect(ctx.renderer, field, theme.accent);
    const std::string shown = password_ ? std::string(text_.size(), '*') : text_;
    ctx.fonts->body.draw(shown + "|", field.x + 12, field.y + 8, theme.text, Align::Left,
                         field.w - 24);

    const std::vector<std::string>& rows = layout();
    const int keyWidth = (panel.w - 48) / 10;
    const int keyHeight = 46;
    const int gridTop = field.y + field.h + 18;

    for (size_t row = 0; row < rows.size(); ++row) {
        for (size_t column = 0; column < 10; ++column) {
            if (column >= rows[row].size()) continue;
            const bool focused = static_cast<int>(row) == row_ && static_cast<int>(column) == column_;
            const SDL_Rect key{panel.x + 24 + static_cast<int>(column) * keyWidth,
                               gridTop + static_cast<int>(row) * (keyHeight + 6), keyWidth - 6,
                               keyHeight};
            fillRoundedRect(ctx.renderer, key, 8, focused ? theme.accent : theme.surfaceAlt);
            const std::string label(1, rows[row][column]);
            ctx.fonts->body.draw(label == " " ? "space" : label, key.x + key.w / 2, key.y + 10,
                                 focused ? theme.text : theme.textDim, Align::Center);
        }
    }

    drawButtonHints(ctx,
                    SDL_Rect{panel.x + 24, panel.y + panel.h - 40, panel.w - 48, 30},
                    {{"cross", "Type"}, {"square", "Delete"}, {"triangle", "Shift"}, {"l1", "Space"},
                     {"options", "Done"}, {"circle", "Cancel"}});
}

void Toast::show(const std::string& message, int milliseconds) {
    message_ = message;
    until_ = core::monotonicMs() + static_cast<uint64_t>(milliseconds);
}

void Toast::render(const UiContext& ctx) {
    if (core::monotonicMs() > until_ || message_.empty()) return;
    const Theme& theme = *ctx.theme;
    const int width = std::min(ctx.width - 120, ctx.fonts->body.measure(message_) + 56);
    const SDL_Rect box{(ctx.width - width) / 2, ctx.height - 120, width, 52};
    fillRoundedRect(ctx.renderer, box, 12, theme.surfaceAlt);
    strokeRect(ctx.renderer, box, theme.outline);
    ctx.fonts->body.draw(message_, box.x + box.w / 2, box.y + 12, theme.text, Align::Center,
                         box.w - 24);
}

void Dialog::open(const std::string& title, std::vector<std::string> options,
                  std::function<void(int)> onChoose) {
    visible_ = true;
    title_ = title;
    body_.clear();
    options_ = std::move(options);
    onChoose_ = std::move(onChoose);
    selected_ = 0;
}

void Dialog::open(const std::string& title, const std::string& body,
                  std::vector<std::string> options, std::function<void(int)> onChoose) {
    visible_ = true;
    title_ = title;
    body_ = body;
    options_ = std::move(options);
    onChoose_ = std::move(onChoose);
    selected_ = 0;
}

void Dialog::openMessage(const std::string& title, const std::string& body) {
    visible_ = true;
    title_ = title;
    body_ = body;
    options_ = {"Close"};
    onChoose_ = nullptr;
    selected_ = 0;
}

bool Dialog::handleAction(Action action) {
    if (!visible_) return false;
    switch (action) {
        case Action::Up:
            selected_ = (selected_ + static_cast<int>(options_.size()) - 1) %
                        static_cast<int>(options_.size());
            return true;
        case Action::Down:
            selected_ = (selected_ + 1) % static_cast<int>(options_.size());
            return true;
        case Action::Confirm: {
            visible_ = false;
            if (onChoose_) onChoose_(selected_);
            return true;
        }
        case Action::Back:
            visible_ = false;
            return true;
        default:
            return true;  // swallow input while modal
    }
}

void Dialog::render(const UiContext& ctx) {
    if (!visible_) return;
    const Theme& theme = *ctx.theme;

    fillRect(ctx.renderer, SDL_Rect{0, 0, ctx.width, ctx.height}, rgba(0, 0, 0, 200));

    const std::vector<std::string> bodyLines =
        body_.empty() ? std::vector<std::string>() : ctx.fonts->body.wrap(body_, 560);
    const int panelWidth = 640;
    const int panelHeight = 120 + static_cast<int>(bodyLines.size()) * ctx.fonts->body.lineHeight() +
                            static_cast<int>(options_.size()) * 52;
    const SDL_Rect panel{(ctx.width - panelWidth) / 2, (ctx.height - panelHeight) / 2, panelWidth,
                         panelHeight};
    fillRoundedRect(ctx.renderer, panel, 16, theme.surface);
    strokeRect(ctx.renderer, panel, theme.outline);

    ctx.fonts->heading.draw(title_, panel.x + 28, panel.y + 22, theme.text, Align::Left,
                            panel.w - 56);
    int y = panel.y + 26 + ctx.fonts->heading.lineHeight();
    for (const std::string& line : bodyLines) {
        ctx.fonts->body.draw(line, panel.x + 28, y, theme.textDim);
        y += ctx.fonts->body.lineHeight();
    }

    y += 8;
    for (size_t i = 0; i < options_.size(); ++i) {
        const bool focused = static_cast<int>(i) == selected_;
        const SDL_Rect option{panel.x + 24, y, panel.w - 48, 46};
        fillRoundedRect(ctx.renderer, option, 10, focused ? theme.accent : theme.surfaceAlt);
        ctx.fonts->body.draw(options_[i], option.x + 18, option.y + 10,
                             focused ? theme.text : theme.textDim, Align::Left, option.w - 36);
        y += 52;
    }
}

void drawSpinner(const UiContext& ctx, const SDL_Rect& area, const std::string& label) {
    const Theme& theme = *ctx.theme;
    const int centerX = area.x + area.w / 2;
    const int centerY = area.y + area.h / 2;
    const float phase = static_cast<float>(core::monotonicMs() % 1200) / 1200.0f;

    for (int i = 0; i < 8; ++i) {
        const float angle = static_cast<float>(i) / 8.0f * 6.2831853f + phase * 6.2831853f;
        const int x = centerX + static_cast<int>(std::cos(angle) * 26.0f);
        const int y = centerY + static_cast<int>(std::sin(angle) * 26.0f);
        const uint8_t alpha = static_cast<uint8_t>(40 + i * 26);
        const SDL_Rect dot{x - 4, y - 4, 8, 8};
        fillRoundedRect(ctx.renderer, dot, 4,
                        rgba(theme.accent.r, theme.accent.g, theme.accent.b, alpha));
    }
    if (!label.empty()) {
        ctx.fonts->body.draw(label, centerX, centerY + 44, theme.textDim, Align::Center);
    }
}

void drawEmptyState(const UiContext& ctx, const SDL_Rect& area, const std::string& title,
                    const std::string& hint) {
    const Theme& theme = *ctx.theme;
    const int centerX = area.x + area.w / 2;
    const int centerY = area.y + area.h / 2;
    ctx.fonts->heading.draw(title, centerX, centerY - 20, theme.textDim, Align::Center);
    if (!hint.empty()) {
        for (const std::string& line : ctx.fonts->small.wrap(hint, area.w - 120)) {
            ctx.fonts->small.draw(line, centerX, centerY + 20, theme.textFaint, Align::Center);
        }
    }
}

int drawPadBadge(const UiContext& ctx, PadButton button, int x, int y, int height) {
    const Theme& theme = *ctx.theme;
    if (padButtonIsShape(button)) {
        const SDL_Rect badge{x, y, height, height};
        fillRoundedRect(ctx.renderer, badge, height / 2, theme.surfaceAlt);
        strokeRect(ctx.renderer, badge, theme.outline);
        const int inset = std::max(3, height / 5);
        drawPadIcon(ctx.renderer, button,
                    SDL_Rect{badge.x + inset, badge.y + inset, badge.w - inset * 2,
                             badge.h - inset * 2},
                    padButtonColor(button, theme.text));
        return badge.w;
    }

    const std::string label = padButtonLabel(button);
    const int width = std::max(height, ctx.fonts->small.measure(label) + 18);
    const SDL_Rect badge{x, y, width, height};
    fillRoundedRect(ctx.renderer, badge, height / 2, theme.surfaceAlt);
    strokeRect(ctx.renderer, badge, theme.outline);
    ctx.fonts->small.draw(label, badge.x + badge.w / 2, badge.y + (height - 20) / 2, theme.text,
                          Align::Center);
    return badge.w;
}

void drawButtonHints(const UiContext& ctx, const SDL_Rect& area,
                     const std::vector<std::pair<std::string, std::string>>& hints) {
    const Theme& theme = *ctx.theme;
    constexpr int kBadgeHeight = 26;
    int x = area.x;
    for (const auto& hint : hints) {
        // The first field is a comma separated list of pad tokens, e.g. "l1,r1".
        for (const std::string& token : core::split(hint.first, ',')) {
            const PadButton button = padButtonFromToken(token);
            if (button == PadButton::Unknown) {
                const int width = ctx.fonts->small.measure(token) + 18;
                const SDL_Rect badge{x, area.y + 2, width, kBadgeHeight};
                fillRoundedRect(ctx.renderer, badge, kBadgeHeight / 2, theme.surfaceAlt);
                ctx.fonts->small.draw(token, badge.x + badge.w / 2, badge.y + 3, theme.text,
                                      Align::Center);
                x += width + 4;
                continue;
            }
            x += drawPadBadge(ctx, button, x, area.y + 2, kBadgeHeight) + 4;
        }
        x += 4;
        ctx.fonts->small.draw(hint.second, x, area.y + 5, theme.textDim);
        x += ctx.fonts->small.measure(hint.second) + 22;
        if (x > area.x + area.w) break;
    }
}

}  // namespace ui
