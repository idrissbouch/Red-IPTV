#include <algorithm>

#include "app/app.h"
#include "app/screens.h"
#include "core/util.h"

namespace app {
namespace {

enum TileId {
    kTileLive = 0,
    kTileMovies,
    kTileSeries,
    kTilePlaylists,
    kTileFavorites,
    kTileDlna,
    kTileCast,
    kTileUsb,
    kTileSettings,
    kTileAbout,
};

}  // namespace

HomeScreen::HomeScreen(App& app) : Screen(app) {
    tiles_ = {
        {"Live TV", "Xtream channels & EPG", ui::Icon::Live, kTileLive},
        {"Movies", "Video on demand", ui::Icon::Film, kTileMovies},
        {"Series", "Shows & episodes", ui::Icon::Film, kTileSeries},
        {"Playlists", "M3U from URL or USB", ui::Icon::Folder, kTilePlaylists},
        {"Favorites", "Your pinned items", ui::Icon::Star, kTileFavorites},
        {"Network", "DLNA / UPnP servers", ui::Icon::Folder, kTileDlna},
        {"Cast", "Receive from phone/PC", ui::Icon::Cast, kTileCast},
        {"USB", "Local media", ui::Icon::Usb, kTileUsb},
        {"Settings", "Portals & playback", ui::Icon::Settings, kTileSettings},
        {"About", "Red-IPTV by IDrissx", ui::Icon::Info, kTileAbout},
    };
    recent_.setRowHeight(58);
}

std::string HomeScreen::subtitle() const {
    const core::XtreamProfile* profile = app_.settings().activeXtream();
    std::string line = profile != nullptr ? profile->name + " · " + profile->server
                                         : "No portal configured — open Settings";
    if (!app_.localAddress().empty()) line += "   |   PS4 " + app_.localAddress();
    return line;
}

void HomeScreen::onEnter() {
    std::vector<ui::ListItem> items;
    const std::vector<core::HistoryEntry>& history = app_.settings().history;
    for (const core::HistoryEntry& entry : history) {
        ui::ListItem item;
        item.title = entry.title;
        item.imageUrl.clear();
        item.icon = entry.source == "usb" ? ui::Icon::Usb : ui::Icon::Film;
        item.payload = entry.id;
        if (entry.durationMs > 0) {
            const int percent =
                static_cast<int>(entry.positionMs * 100 / std::max<int64_t>(1, entry.durationMs));
            item.subtitle = core::formatDuration(entry.positionMs / 1000) + " of " +
                            core::formatDuration(entry.durationMs / 1000);
            item.badge = std::to_string(percent) + "%";
        } else {
            item.subtitle = entry.source;
        }
        items.push_back(item);
        if (items.size() >= 12) break;
    }
    recent_.setItems(std::move(items), true);
    if (recent_.empty()) focusRow_ = 0;
}

void HomeScreen::openTile(int id) {
    switch (id) {
        case kTileLive:
            if (!app_.xtreamConfigured()) {
                app_.dialog().openMessage("No portal yet",
                                          "Add your Xtream Codes portal in Settings > Portals, then "
                                          "Live TV, Movies and Series will appear here.");
                return;
            }
            app_.push(ScreenPtr(new CategoryScreen(app_, CatalogKind::Live)));
            break;
        case kTileMovies:
            if (!app_.xtreamConfigured()) {
                app_.toast("Add an Xtream portal in Settings first");
                return;
            }
            app_.push(ScreenPtr(new CategoryScreen(app_, CatalogKind::Vod)));
            break;
        case kTileSeries:
            if (!app_.xtreamConfigured()) {
                app_.toast("Add an Xtream portal in Settings first");
                return;
            }
            app_.push(ScreenPtr(new CategoryScreen(app_, CatalogKind::Series)));
            break;
        case kTilePlaylists:
            app_.push(ScreenPtr(new PlaylistsScreen(app_)));
            break;
        case kTileFavorites:
            app_.push(ScreenPtr(new LibraryScreen(app_, LibraryScreen::Mode::Favorites)));
            break;
        case kTileDlna:
            app_.push(ScreenPtr(new DlnaServersScreen(app_)));
            break;
        case kTileCast:
            app_.push(ScreenPtr(new CastScreen(app_)));
            break;
        case kTileUsb:
            app_.push(ScreenPtr(new UsbScreen(app_, std::string())));
            break;
        case kTileSettings:
            app_.push(ScreenPtr(new SettingsScreen(app_)));
            break;
        case kTileAbout:
            app_.push(ScreenPtr(new AboutScreen(app_)));
            break;
        default:
            break;
    }
}

bool HomeScreen::handleAction(ui::Action action) {
    const int columns = 5;
    const int count = static_cast<int>(tiles_.size());

    if (focusRow_ == 1) {
        switch (action) {
            case ui::Action::Up:
                if (recent_.selected() == 0) {
                    focusRow_ = 0;
                    return true;
                }
                return recent_.handleAction(action);
            case ui::Action::Down:
            case ui::Action::PageUp:
            case ui::Action::PageDown:
                return recent_.handleAction(action);
            case ui::Action::Confirm: {
                const ui::ListItem* item = recent_.current();
                if (item == nullptr) return true;
                for (const core::HistoryEntry& entry : app_.settings().history) {
                    if (entry.id != item->payload) continue;
                    PlayRequest request;
                    request.url = entry.url;
                    request.title = entry.title;
                    request.source = entry.source;
                    request.id = entry.id;
                    request.live = entry.durationMs <= 0;
                    app_.play(std::move(request));
                    break;
                }
                return true;
            }
            default:
                break;
        }
    }

    switch (action) {
        case ui::Action::Left:
            selected_ = (selected_ + count - 1) % count;
            return true;
        case ui::Action::Right:
            selected_ = (selected_ + 1) % count;
            return true;
        case ui::Action::Up:
            if (selected_ >= columns) selected_ -= columns;
            return true;
        case ui::Action::Down:
            if (selected_ + columns < count) {
                selected_ += columns;
            } else if (!recent_.empty()) {
                focusRow_ = 1;
            }
            return true;
        case ui::Action::Confirm:
            openTile(tiles_[static_cast<size_t>(selected_)].id);
            return true;
        case ui::Action::Menu:
            app_.push(ScreenPtr(new SettingsScreen(app_)));
            return true;
        case ui::Action::Context:
            app_.push(ScreenPtr(new LibraryScreen(app_, LibraryScreen::Mode::History)));
            return true;
        default:
            return false;
    }
}

void HomeScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    const ui::Theme& theme = *ctx.theme;
    const int columns = 5;
    const int gap = 18;
    const int tileWidth = (body.w - gap * (columns - 1)) / columns;
    const int tileHeight = 132;

    for (size_t i = 0; i < tiles_.size(); ++i) {
        const Tile& tile = tiles_[i];
        const int column = static_cast<int>(i) % columns;
        const int row = static_cast<int>(i) / columns;
        const SDL_Rect rect{body.x + column * (tileWidth + gap), body.y + row * (tileHeight + gap),
                            tileWidth, tileHeight};
        const bool focused = static_cast<int>(i) == selected_ && focusRow_ == 0;

        ui::fillRoundedRect(ctx.renderer, rect, 14, focused ? theme.surfaceAlt : theme.surface);
        if (focused) {
            ui::strokeRect(ctx.renderer, rect, theme.accent);
            const SDL_Rect bar{rect.x + 16, rect.y + rect.h - 12, rect.w - 32, 4};
            ui::fillRoundedRect(ctx.renderer, bar, 2, theme.accent);
        }
        const SDL_Rect icon{rect.x + 18, rect.y + 18, 30, 30};
        ui::drawIcon(ctx.renderer, tile.icon, icon, focused ? theme.accent : theme.textDim);
        ctx.fonts->heading.draw(tile.label, rect.x + 18, rect.y + 54,
                                focused ? theme.text : theme.textDim, ui::Align::Left, rect.w - 36);
        ctx.fonts->small.draw(tile.hint, rect.x + 18, rect.y + 54 + ctx.fonts->heading.lineHeight(),
                              theme.textFaint, ui::Align::Left, rect.w - 36);
    }

    const int tileRows = (static_cast<int>(tiles_.size()) + columns - 1) / columns;
    const int listTop = body.y + tileRows * (tileHeight + gap) + 8;
    if (listTop >= body.y + body.h - 40) return;

    ctx.fonts->heading.draw("Continue watching", body.x, listTop,
                            focusRow_ == 1 ? theme.text : theme.textDim);
    const SDL_Rect listRect{body.x, listTop + ctx.fonts->heading.lineHeight() + 6, body.w,
                            body.y + body.h - listTop - ctx.fonts->heading.lineHeight() - 6};
    if (recent_.empty()) {
        ctx.fonts->small.draw("Nothing played yet — pick a channel or a file to get started.",
                              listRect.x, listRect.y + 6, theme.textFaint);
        return;
    }
    recent_.render(ctx, listRect);
}

std::vector<std::pair<std::string, std::string>> HomeScreen::hints() const {
    return {{"cross", "Open"}, {"triangle", "Recent"}, {"options", "Settings"}};
}

}  // namespace app
