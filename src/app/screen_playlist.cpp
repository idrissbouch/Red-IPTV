#include <algorithm>
#include <memory>

#include "app/app.h"
#include "app/screens.h"
#include "core/log.h"
#include "core/util.h"
#include "iptv/m3u.h"
#include "media/codec.h"
#include "net/http.h"

namespace app {
namespace {

std::string playlistFavoriteKey(const std::string& url) { return "playlist|" + url; }

bool isRemote(const std::string& url) {
    return core::startsWith(core::toLower(url), "http://") ||
           core::startsWith(core::toLower(url), "https://");
}

}  // namespace

// ----------------------------------------------------------------- playlists

PlaylistsScreen::PlaylistsScreen(App& app) : Screen(app) {
    list_.setShowImages(false);
    list_.setRowHeight(64);
}

std::string PlaylistsScreen::subtitle() const {
    const size_t count = app_.settings().playlists.size();
    if (count == 0) return "Add one from Settings → Add M3U playlist";
    return std::to_string(count) + " saved";
}

void PlaylistsScreen::onEnter() { rebuild(); }

void PlaylistsScreen::rebuild() {
    std::vector<ui::ListItem> items;
    for (const core::PlaylistProfile& playlist : app_.settings().playlists) {
        ui::ListItem item;
        item.title = playlist.name.empty() ? playlist.url : playlist.name;
        item.subtitle = playlist.url;
        item.icon = ui::Icon::Folder;
        item.badge = isRemote(playlist.url) ? "URL" : "FILE";
        item.container = true;
        item.payload = playlist.url;
        items.push_back(item);
    }
    list_.setItems(std::move(items), false);
}

void PlaylistsScreen::openCurrent() {
    const ui::ListItem* item = list_.current();
    if (item == nullptr) return;
    const auto found = std::find_if(app_.settings().playlists.begin(),
                                   app_.settings().playlists.end(),
                                   [item](const core::PlaylistProfile& playlist) {
                                       return playlist.url == item->payload;
                                   });
    if (found == app_.settings().playlists.end()) return;
    app_.push(ScreenPtr(new PlaylistChannelsScreen(app_, *found)));
}

void PlaylistsScreen::removeCurrent() {
    const ui::ListItem* item = list_.current();
    if (item == nullptr) return;
    const std::string url = item->payload;
    app_.dialog().open("Remove playlist?", url, {"Remove", "Keep"}, [this, url](int choice) {
        if (choice != 0) return;
        std::vector<core::PlaylistProfile>& playlists = app_.settings().playlists;
        playlists.erase(std::remove_if(playlists.begin(), playlists.end(),
                                       [&url](const core::PlaylistProfile& playlist) {
                                           return playlist.url == url;
                                       }),
                        playlists.end());
        app_.settings().markDirty();
        app_.settings().save();
        app_.toast("Playlist removed");
        rebuild();
    });
}

bool PlaylistsScreen::handleAction(ui::Action action) {
    if (list_.handleAction(action)) return true;
    switch (action) {
        case ui::Action::Confirm:
        case ui::Action::Right: openCurrent(); return true;
        case ui::Action::Context: removeCurrent(); return true;
        default: return false;
    }
}

void PlaylistsScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (list_.empty()) {
        ui::drawEmptyState(ctx, body, "No playlists yet",
                           "Settings → Add M3U playlist accepts an http(s) address or a path on "
                           "USB storage such as /mnt/usb0/tv.m3u.");
        return;
    }
    list_.render(ctx, body);
}

std::vector<std::pair<std::string, std::string>> PlaylistsScreen::hints() const {
    return {{"cross", "Open"}, {"triangle", "Remove"}, {"circle", "Back"}};
}

// ---------------------------------------------------------- playlist channels

PlaylistChannelsScreen::PlaylistChannelsScreen(App& app, core::PlaylistProfile playlist)
    : Screen(app), playlist_(std::move(playlist)) {
    if (playlist_.name.empty()) playlist_.name = core::fileName(playlist_.url);
    list_.setRowHeight(68);
}

std::string PlaylistChannelsScreen::subtitle() const {
    if (loading_) return "Loading playlist...";
    if (!error_.empty()) return error_;
    std::string line = std::to_string(channels_.size()) + " entries";
    if (groupIndex_ > 0 && groupIndex_ <= static_cast<int>(groups_.size())) {
        line += "   ·   " + groups_[groupIndex_ - 1].name;
    }
    if (!filter_.empty()) line += "   ·   \"" + filter_ + "\"";
    return line;
}

void PlaylistChannelsScreen::onEnter() {
    if (channels_.empty() && !loading_) load();
}

void PlaylistChannelsScreen::load() {
    loading_ = true;
    error_.clear();

    const std::string url = playlist_.url;
    auto text = std::make_shared<std::string>();
    auto failure = std::make_shared<std::string>();
    app_.tasks().post(
        [url, text, failure] {
            if (isRemote(url)) {
                const net::HttpResponse response = net::HttpClient::instance().get(url, {}, 30000);
                if (!response.ok()) {
                    *failure = response.error.empty()
                                   ? "HTTP " + std::to_string(response.status)
                                   : response.error;
                    return;
                }
                *text = response.body;
                return;
            }
            if (!core::readFile(url, text.get())) *failure = "Could not read " + url;
        },
        [this, text, failure] {
            loading_ = false;
            if (!failure->empty()) {
                error_ = *failure;
                LOGW("playlist: %s", error_.c_str());
                return;
            }
            if (!iptv::parseM3u(*text, &channels_, &groups_)) {
                error_ = "The file is not a valid M3U playlist";
                return;
            }
            if (channels_.empty()) error_ = "The playlist has no entries";
            groupIndex_ = 0;
            rebuild();
        });
}

void PlaylistChannelsScreen::rebuild() {
    const std::string group = groupIndex_ > 0 && groupIndex_ <= static_cast<int>(groups_.size())
                                  ? groups_[groupIndex_ - 1].id
                                  : std::string();

    std::vector<ui::ListItem> items;
    for (const iptv::Channel& channel : channels_) {
        if (!group.empty() && channel.categoryId != group) continue;
        if (!filter_.empty() && !core::containsNoCase(channel.name, filter_)) continue;

        ui::ListItem item;
        item.title = channel.name;
        item.imageUrl = channel.logo;
        item.icon = ui::Icon::Live;
        const media::Codec codec = media::codecFromString(channel.name) == media::Codec::Unknown
                                       ? media::codecFromUrl(channel.directUrl)
                                       : media::codecFromString(channel.name);
        if (codec != media::Codec::Unknown) item.badge = media::codecName(codec);
        item.payload = channel.directUrl;
        item.favorite = app_.settings().isFavorite(playlistFavoriteKey(channel.directUrl));
        items.push_back(item);
    }
    list_.setItems(std::move(items), true);
}

const iptv::Channel* PlaylistChannelsScreen::channelFor(const ui::ListItem* item) const {
    if (item == nullptr) return nullptr;
    const auto found = std::find_if(channels_.begin(), channels_.end(),
                                    [item](const iptv::Channel& channel) {
                                        return channel.directUrl == item->payload;
                                    });
    return found == channels_.end() ? nullptr : &*found;
}

void PlaylistChannelsScreen::playCurrent() {
    const iptv::Channel* channel = channelFor(list_.current());
    if (channel == nullptr) return;

    PlayRequest request;
    request.url = channel->directUrl;
    request.title = channel->name;
    request.subtitle = playlist_.name;
    request.logo = channel->logo;
    request.source = "iptv";
    request.id = playlistFavoriteKey(channel->directUrl);
    request.codecHint = channel->name;
    request.live = !channel->isVod;
    app_.play(std::move(request));
}

void PlaylistChannelsScreen::toggleFavoriteCurrent() {
    const iptv::Channel* channel = channelFor(list_.current());
    if (channel == nullptr) return;

    core::FavoriteEntry entry;
    entry.id = playlistFavoriteKey(channel->directUrl);
    entry.title = channel->name;
    entry.url = channel->directUrl;
    entry.logo = channel->logo;
    entry.source = "iptv";
    app_.settings().toggleFavorite(entry);
    app_.toast(app_.settings().isFavorite(entry.id) ? "Added to favorites"
                                                    : "Removed from favorites");
    rebuild();
}

void PlaylistChannelsScreen::openSearch() {
    app_.keyboard().open("Search playlist", filter_, false, [this](const std::string& text) {
        filter_ = core::trim(text);
        rebuild();
    });
}

void PlaylistChannelsScreen::cycleGroup(int delta) {
    if (groups_.empty()) return;
    const int count = static_cast<int>(groups_.size()) + 1;
    groupIndex_ = (groupIndex_ + delta + count) % count;
    rebuild();
}

bool PlaylistChannelsScreen::handleAction(ui::Action action) {
    if (list_.handleAction(action)) return true;
    switch (action) {
        case ui::Action::Confirm: playCurrent(); return true;
        case ui::Action::Favorite: toggleFavoriteCurrent(); return true;
        case ui::Action::Menu: openSearch(); return true;
        case ui::Action::Left: cycleGroup(-1); return true;
        case ui::Action::Right: cycleGroup(1); return true;
        case ui::Action::Back:
            if (!filter_.empty()) {
                filter_.clear();
                rebuild();
                return true;
            }
            return false;
        default: return false;
    }
}

void PlaylistChannelsScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (loading_ && list_.empty()) {
        ui::drawSpinner(ctx, body, "Loading playlist");
        return;
    }
    if (list_.empty()) {
        ui::drawEmptyState(ctx, body, "Nothing to show",
                           error_.empty() ? "No entry matches the current filter." : error_);
        return;
    }
    list_.render(ctx, body);
}

std::vector<std::pair<std::string, std::string>> PlaylistChannelsScreen::hints() const {
    return {{"cross", "Play"},
            {"square", "Favourite"},
            {"dpad-lr", "Group"},
            {"options", "Search"},
            {"circle", "Back"}};
}

}  // namespace app
