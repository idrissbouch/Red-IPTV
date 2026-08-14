#include <algorithm>
#include <memory>

#include "app/app.h"
#include "app/screens.h"
#include "core/log.h"
#include "core/util.h"

namespace app {
namespace {

const char* const kUsbRoots[] = {"/mnt/usb0", "/mnt/usb1", "/mnt/usb2", "/mnt/usb3",
                                 "/mnt/ext0", "/mnt/ext1", "/data",     "/user/data",
                                 "/download0"};

}  // namespace

// ------------------------------------------------------------ DLNA servers

DlnaServersScreen::DlnaServersScreen(App& app) : Screen(app) {
    list_.setShowImages(false);
    list_.setRowHeight(70);
}

std::string DlnaServersScreen::subtitle() const {
    if (scanning_) return "Searching the network for DLNA servers...";
    if (servers_.empty()) return "No servers found — press OPTIONS to search again";
    return std::to_string(servers_.size()) + " media servers";
}

void DlnaServersScreen::onEnter() {
    if (servers_.empty() && !scanning_) scan();
}

void DlnaServersScreen::scan() {
    scanning_ = true;
    auto result = std::make_shared<std::vector<dlna::MediaServer>>();
    app_.tasks().post([result] { *result = dlna::discoverMediaServers(3000); },
                      [this, result] {
                          scanning_ = false;
                          servers_ = *result;
                          rebuild();
                          app_.toast(servers_.empty() ? "No DLNA servers responded"
                                                      : "Found " + std::to_string(servers_.size()) +
                                                            " server(s)");
                      });
}

void DlnaServersScreen::rebuild() {
    std::vector<ui::ListItem> items;
    for (const dlna::MediaServer& server : servers_) {
        ui::ListItem item;
        item.title = server.friendlyName.empty() ? server.address : server.friendlyName;
        item.subtitle = server.manufacturer.empty() ? server.location
                                                    : server.manufacturer + " · " + server.address;
        item.icon = ui::Icon::Folder;
        item.container = true;
        item.payload = server.uuid;
        items.push_back(item);
    }
    list_.setItems(std::move(items), true);
}

bool DlnaServersScreen::handleAction(ui::Action action) {
    if (list_.handleAction(action)) return true;
    switch (action) {
        case ui::Action::Confirm:
        case ui::Action::Right: {
            const ui::ListItem* item = list_.current();
            if (item == nullptr) return true;
            const auto found = std::find_if(servers_.begin(), servers_.end(),
                                            [item](const dlna::MediaServer& server) {
                                                return server.uuid == item->payload;
                                            });
            if (found == servers_.end()) return true;
            app_.push(ScreenPtr(new DlnaBrowseScreen(app_, *found, "0", found->friendlyName)));
            return true;
        }
        case ui::Action::Menu:
            scan();
            return true;
        default:
            return false;
    }
}

void DlnaServersScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (scanning_ && list_.empty()) {
        ui::drawSpinner(ctx, body, "Sending SSDP discovery");
        return;
    }
    if (list_.empty()) {
        ui::drawEmptyState(ctx, body, "No DLNA servers",
                           "Make sure the server (Plex, Jellyfin, Windows Media Player, a NAS...) "
                           "is on the same network, then press OPTIONS to search again.");
        return;
    }
    list_.render(ctx, body);
}

std::vector<std::pair<std::string, std::string>> DlnaServersScreen::hints() const {
    return {{"cross", "Browse"}, {"options", "Search again"}};
}

// ------------------------------------------------------------- DLNA browse

DlnaBrowseScreen::DlnaBrowseScreen(App& app, dlna::MediaServer server, std::string objectId,
                                   std::string folderName)
    : Screen(app),
      server_(std::move(server)),
      objectId_(std::move(objectId)),
      folderName_(folderName.empty() ? "Media" : std::move(folderName)) {
    list_.setRowHeight(66);
}

std::string DlnaBrowseScreen::subtitle() const {
    if (loading_) return "Browsing...";
    if (!error_.empty()) return error_;
    return server_.friendlyName + "  ·  " + std::to_string(items_.size()) + " of " +
           std::to_string(total_) + " items";
}

void DlnaBrowseScreen::onEnter() {
    if (items_.empty() && !loading_) load();
}

void DlnaBrowseScreen::load() {
    loading_ = true;
    error_.clear();

    auto result = std::make_shared<std::vector<dlna::DidlItem>>();
    auto total = std::make_shared<int>(0);
    auto ok = std::make_shared<bool>(false);
    const dlna::MediaServer server = server_;
    const std::string objectId = objectId_;
    app_.tasks().post(
        [server, objectId, result, total, ok] {
            *ok = dlna::browseServer(server, objectId, 0, 500, result.get(), total.get());
        },
        [this, result, total, ok] {
            loading_ = false;
            items_ = *result;
            total_ = *total;
            if (!*ok) error_ = "The server refused the Browse request";
            rebuild();
        });
}

void DlnaBrowseScreen::rebuild() {
    std::vector<ui::ListItem> items;
    for (const dlna::DidlItem& entry : items_) {
        ui::ListItem item;
        item.title = entry.title;
        item.imageUrl = entry.thumbnail;
        item.container = entry.isContainer;
        item.icon = entry.isContainer ? ui::Icon::Folder : ui::Icon::Film;
        item.payload = entry.id;
        if (entry.isContainer) {
            item.subtitle = entry.childCount > 0 ? std::to_string(entry.childCount) + " items" : "";
        } else {
            item.subtitle = entry.mimeType;
            if (!entry.duration.empty()) item.badge = entry.duration;
            else if (entry.size > 0) item.badge = core::formatBytes(static_cast<uint64_t>(entry.size));
        }
        item.favorite = app_.settings().isFavorite("dlna|" + entry.url);
        items.push_back(item);
    }
    list_.setItems(std::move(items), true);
}

void DlnaBrowseScreen::openCurrent() {
    const ui::ListItem* item = list_.current();
    if (item == nullptr) return;
    const auto found = std::find_if(items_.begin(), items_.end(),
                                    [item](const dlna::DidlItem& entry) {
                                        return entry.id == item->payload;
                                    });
    if (found == items_.end()) return;

    if (found->isContainer) {
        app_.push(ScreenPtr(new DlnaBrowseScreen(app_, server_, found->id, found->title)));
        return;
    }

    // Queue the remaining playable siblings so a folder plays through.
    std::vector<PlayRequest> queue;
    size_t index = 0;
    for (const dlna::DidlItem& entry : items_) {
        if (entry.isContainer || entry.url.empty()) continue;
        PlayRequest request;
        request.url = entry.url;
        request.title = entry.title;
        request.subtitle = server_.friendlyName;
        request.logo = entry.thumbnail;
        request.source = "dlna";
        request.id = "dlna|" + entry.url;
        if (entry.id == found->id) index = queue.size();
        queue.push_back(request);
    }
    if (queue.empty()) {
        app_.toast("This item has no playable resource");
        return;
    }

    PlayRequest request = queue[index];
    request.queue = std::move(queue);
    request.queueIndex = index;
    app_.play(std::move(request));
}

void DlnaBrowseScreen::openSearch() {
    app_.keyboard().open("Search this server", std::string(), false, [this](const std::string& text) {
        const std::string query = core::trim(text);
        if (query.empty()) return;
        loading_ = true;
        auto result = std::make_shared<std::vector<dlna::DidlItem>>();
        const dlna::MediaServer server = server_;
        const std::string objectId = objectId_;
        app_.tasks().post(
            [server, objectId, query, result] {
                dlna::searchServer(server, objectId, query, result.get());
            },
            [this, result, query] {
                loading_ = false;
                items_ = *result;
                total_ = static_cast<int>(items_.size());
                folderName_ = "Search: " + query;
                if (items_.empty()) error_ = "No results (the server may not support Search)";
                rebuild();
            });
    });
}

bool DlnaBrowseScreen::handleAction(ui::Action action) {
    if (list_.handleAction(action)) return true;
    switch (action) {
        case ui::Action::Confirm:
        case ui::Action::Right:
            openCurrent();
            return true;
        case ui::Action::Favorite: {
            const ui::ListItem* item = list_.current();
            if (item == nullptr) return true;
            const auto found = std::find_if(items_.begin(), items_.end(),
                                            [item](const dlna::DidlItem& entry) {
                                                return entry.id == item->payload;
                                            });
            if (found == items_.end() || found->isContainer) return true;
            core::FavoriteEntry entry;
            entry.id = "dlna|" + found->url;
            entry.title = found->title;
            entry.url = found->url;
            entry.logo = found->thumbnail;
            entry.source = "dlna";
            app_.settings().toggleFavorite(entry);
            app_.toast(app_.settings().isFavorite(entry.id) ? "Added to favorites"
                                                            : "Removed from favorites");
            rebuild();
            return true;
        }
        case ui::Action::Menu:
            openSearch();
            return true;
        default:
            return false;
    }
}

void DlnaBrowseScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (loading_ && list_.empty()) {
        ui::drawSpinner(ctx, body, "Browsing " + server_.friendlyName);
        return;
    }
    if (list_.empty()) {
        ui::drawEmptyState(ctx, body, "Empty folder", error_);
        return;
    }
    list_.render(ctx, body);
}

std::vector<std::pair<std::string, std::string>> DlnaBrowseScreen::hints() const {
    return {{"cross", "Open"}, {"square", "Favorite"}, {"options", "Search"}};
}

// -------------------------------------------------------------------- USB

UsbScreen::UsbScreen(App& app, std::string path) : Screen(app), path_(std::move(path)) {
    roots_ = path_.empty();
    list_.setRowHeight(62);
    list_.setShowImages(false);
}

std::string UsbScreen::title() const { return roots_ ? "USB & Storage" : core::fileName(path_); }

void UsbScreen::onEnter() { load(); }

void UsbScreen::load() {
    entries_.clear();
    std::vector<ui::ListItem> items;

    if (roots_) {
        const std::string configured = app_.settings().usbRoot;
        std::vector<std::string> roots;
        if (!configured.empty()) roots.push_back(configured);
        for (const char* root : kUsbRoots) {
            if (std::find(roots.begin(), roots.end(), root) == roots.end()) roots.push_back(root);
        }
        for (const std::string& root : roots) {
            if (!core::directoryExists(root)) continue;
            ui::ListItem item;
            item.title = root;
            item.subtitle = root == configured ? "Default location" : "Storage";
            item.icon = ui::Icon::Usb;
            item.container = true;
            item.payload = root;
            items.push_back(item);
        }
        list_.setItems(std::move(items), true);
        return;
    }

    core::listDirectory(path_, &entries_);
    for (const core::DirEntry& entry : entries_) {
        const std::string full = path_ + "/" + entry.name;
        if (!entry.isDirectory && !core::isPlayableFile(full) && !core::isImageFile(full)) continue;
        ui::ListItem item;
        item.title = entry.name;
        item.container = entry.isDirectory;
        item.icon = entry.isDirectory ? ui::Icon::Folder
                                      : (core::isAudioFile(full) ? ui::Icon::Live : ui::Icon::Film);
        item.payload = entry.name;
        if (!entry.isDirectory) item.badge = core::formatBytes(static_cast<uint64_t>(entry.size));
        item.favorite = app_.settings().isFavorite("usb|" + full);
        items.push_back(item);
    }
    list_.setItems(std::move(items), true);
}

void UsbScreen::openCurrent() {
    const ui::ListItem* item = list_.current();
    if (item == nullptr) return;

    if (roots_) {
        app_.push(ScreenPtr(new UsbScreen(app_, item->payload)));
        return;
    }

    const std::string full = path_ + "/" + item->payload;
    if (item->container) {
        app_.push(ScreenPtr(new UsbScreen(app_, full)));
        return;
    }
    if (!core::isPlayableFile(full)) {
        app_.toast("This file type cannot be played");
        return;
    }

    std::vector<PlayRequest> queue;
    size_t index = 0;
    for (const core::DirEntry& entry : entries_) {
        if (entry.isDirectory) continue;
        const std::string candidate = path_ + "/" + entry.name;
        if (!core::isPlayableFile(candidate)) continue;
        PlayRequest request;
        request.url = candidate;
        request.title = entry.name;
        request.subtitle = path_;
        request.source = "usb";
        request.id = "usb|" + candidate;
        if (candidate == full) index = queue.size();
        queue.push_back(request);
    }

    PlayRequest request = queue[index];
    request.queue = std::move(queue);
    request.queueIndex = index;
    app_.play(std::move(request));
}

bool UsbScreen::handleAction(ui::Action action) {
    if (list_.handleAction(action)) return true;
    switch (action) {
        case ui::Action::Confirm:
        case ui::Action::Right:
            openCurrent();
            return true;
        case ui::Action::Favorite: {
            const ui::ListItem* item = list_.current();
            if (item == nullptr || roots_ || item->container) return true;
            const std::string full = path_ + "/" + item->payload;
            core::FavoriteEntry entry;
            entry.id = "usb|" + full;
            entry.title = item->payload;
            entry.url = full;
            entry.source = "usb";
            app_.settings().toggleFavorite(entry);
            app_.toast(app_.settings().isFavorite(entry.id) ? "Added to favorites"
                                                            : "Removed from favorites");
            load();
            return true;
        }
        case ui::Action::Menu:
            load();
            app_.toast("Refreshed");
            return true;
        default:
            return false;
    }
}

void UsbScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (list_.empty()) {
        ui::drawEmptyState(ctx, body, roots_ ? "No storage found" : "No playable files",
                           roots_ ? "Plug a USB drive into the console (exFAT/FAT32) and press "
                                    "OPTIONS to refresh."
                                  : "This folder has no supported media.");
        return;
    }
    list_.render(ctx, body);
}

std::vector<std::pair<std::string, std::string>> UsbScreen::hints() const {
    return {{"cross", "Open"}, {"square", "Favorite"}, {"options", "Refresh"}};
}

// ------------------------------------------------------------------- cast

CastScreen::CastScreen(App& app) : Screen(app) {}

std::string CastScreen::subtitle() const {
    return app_.castTarget().running() ? "Ready — waiting for a control point"
                                       : "Disabled in Settings";
}

bool CastScreen::handleAction(ui::Action action) {
    switch (action) {
        case ui::Action::Confirm:
            if (app_.nowPlaying().url.empty()) {
                app_.toast("Nothing has been cast yet");
                return true;
            }
            app_.play(app_.nowPlaying());
            return true;
        case ui::Action::Menu:
            app_.settings().rendererEnabled = !app_.settings().rendererEnabled;
            app_.settings().markDirty();
            app_.applyRendererSettings();
            app_.toast(app_.settings().rendererEnabled ? "Cast receiver enabled"
                                                       : "Cast receiver disabled");
            return true;
        default:
            return false;
    }
}

void CastScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    const ui::Theme& theme = *ctx.theme;
    const bool running = app_.castTarget().running();

    const SDL_Rect card{body.x, body.y, body.w, 200};
    ui::fillRoundedRect(ctx.renderer, card, 16, theme.surface);
    const SDL_Rect icon{card.x + 32, card.y + 40, 72, 54};
    ui::drawIcon(ctx.renderer, ui::Icon::Cast, icon, running ? theme.accent : theme.textFaint);

    const int textX = card.x + 140;
    ctx.fonts->title.draw(app_.settings().rendererName, textX, card.y + 28, theme.text,
                          ui::Align::Left, card.w - 180);
    ctx.fonts->body.draw(running ? "Discoverable on your network" : "Receiver is turned off",
                         textX, card.y + 32 + ctx.fonts->title.lineHeight(),
                         running ? theme.success : theme.warning);
    ctx.fonts->small.draw(running ? app_.castTarget().descriptionUrl()
                                  : "Press OPTIONS to enable the receiver",
                          textX, card.y + 36 + ctx.fonts->title.lineHeight() +
                                     ctx.fonts->body.lineHeight(),
                          theme.textDim, ui::Align::Left, card.w - 180);

    int y = card.y + card.h + 24;
    ctx.fonts->heading.draw("How to cast", body.x, y, theme.text);
    y += ctx.fonts->heading.lineHeight() + 6;
    const std::vector<std::string> steps = {
        "1. Connect your phone or PC to the same network as the PS4.",
        "2. Open a DLNA-capable app (VLC, BubbleUPnP, Windows \"Cast to device\", Kodi...).",
        "3. Pick \"" + app_.settings().rendererName + "\" as the playback device.",
        "4. Start the video — it appears here instantly and the remote keeps control of "
        "play, pause, seek and volume.",
    };
    for (const std::string& step : steps) {
        for (const std::string& line : ctx.fonts->body.wrap(step, body.w - 20)) {
            ctx.fonts->body.draw(line, body.x, y, theme.textDim);
            y += ctx.fonts->body.lineHeight();
        }
        y += 4;
    }

    y += 12;
    char buffer[160];
    snprintf(buffer, sizeof(buffer), "Console address: %s    Port: %d    Sessions received: %d",
             app_.localAddress().empty() ? "unknown" : app_.localAddress().c_str(),
             app_.settings().rendererPort, app_.castClients());
    ctx.fonts->small.draw(buffer, body.x, y, theme.textFaint);

    if (!app_.nowPlaying().url.empty()) {
        y += ctx.fonts->small.lineHeight() + 12;
        ctx.fonts->body.draw("Last cast: " + app_.nowPlaying().title, body.x, y, theme.text,
                             ui::Align::Left, body.w);
    }
}

std::vector<std::pair<std::string, std::string>> CastScreen::hints() const {
    return {{"cross", "Play last cast"}, {"options", "Toggle receiver"}};
}

}  // namespace app
