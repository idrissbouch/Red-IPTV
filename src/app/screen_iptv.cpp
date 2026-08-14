#include <algorithm>
#include <memory>

#include "app/app.h"
#include "app/screens.h"
#include "core/log.h"
#include "core/util.h"
#include "media/codec.h"

namespace app {
namespace {

std::string favoriteKey(const std::string& source, const std::string& id) {
    return source + "|" + id;
}

// EPG helper: "20:00 - 20:45  Title".
std::string epgLine(const iptv::EpgEntry& entry) {
    std::string line = core::formatClock(entry.startUnix) + " - " + core::formatClock(entry.endUnix);
    return line + "   " + entry.title;
}

}  // namespace

// ---------------------------------------------------------------- categories

CategoryScreen::CategoryScreen(App& app, CatalogKind kind) : Screen(app), kind_(kind) {
    list_.setShowImages(false);
    list_.setRowHeight(58);
}

std::string CategoryScreen::title() const {
    switch (kind_) {
        case CatalogKind::Live: return "Live TV";
        case CatalogKind::Vod: return "Movies";
        case CatalogKind::Series: return "Series";
    }
    return "Catalog";
}

std::string CategoryScreen::subtitle() const {
    if (loading_) return "Loading categories...";
    if (!error_.empty()) return error_;
    return std::to_string(categories_.size()) + " categories";
}

void CategoryScreen::onEnter() {
    if (categories_.empty() && !loading_) load();
}

void CategoryScreen::load() {
    loading_ = true;
    error_.clear();

    auto result = std::make_shared<std::vector<iptv::Category>>();
    const CatalogKind kind = kind_;
    app_.tasks().post(
        [this, kind, result] {
            switch (kind) {
                case CatalogKind::Live: *result = app_.xtream().liveCategories(); break;
                case CatalogKind::Vod: *result = app_.xtream().vodCategories(); break;
                case CatalogKind::Series: *result = app_.xtream().seriesCategories(); break;
            }
        },
        [this, result] {
            loading_ = false;
            categories_ = *result;
            if (categories_.empty()) {
                error_ = "No categories returned — check the portal credentials";
            }

            std::vector<ui::ListItem> items;
            ui::ListItem all;
            all.title = "All";
            all.subtitle = "Everything in this section";
            all.container = true;
            all.payload.clear();
            items.push_back(all);
            for (const iptv::Category& category : categories_) {
                ui::ListItem item;
                item.title = category.name;
                item.container = true;
                item.payload = category.id;
                items.push_back(item);
            }
            list_.setItems(std::move(items), true);
        });
}

void CategoryScreen::update() {}

void CategoryScreen::openCurrent() {
    const ui::ListItem* item = list_.current();
    if (item == nullptr) return;
    const std::string id = item->payload;
    const std::string name = item->title;
    switch (kind_) {
        case CatalogKind::Live: app_.push(ScreenPtr(new ChannelScreen(app_, id, name))); break;
        case CatalogKind::Vod: app_.push(ScreenPtr(new VodScreen(app_, id, name))); break;
        case CatalogKind::Series: app_.push(ScreenPtr(new SeriesScreen(app_, id, name))); break;
    }
}

bool CategoryScreen::handleAction(ui::Action action) {
    if (list_.handleAction(action)) return true;
    switch (action) {
        case ui::Action::Confirm:
        case ui::Action::Right:
            openCurrent();
            return true;
        case ui::Action::Menu:
            load();
            app_.toast("Refreshing categories");
            return true;
        default:
            return false;
    }
}

void CategoryScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (loading_ && list_.empty()) {
        ui::drawSpinner(ctx, body, "Talking to the portal");
        return;
    }
    if (list_.empty()) {
        ui::drawEmptyState(ctx, body, "Nothing here",
                           error_.empty() ? "The portal returned no categories." : error_);
        return;
    }
    list_.render(ctx, body);
}

std::vector<std::pair<std::string, std::string>> CategoryScreen::hints() const {
    return {{"cross", "Open"}, {"options", "Refresh"}};
}

// ------------------------------------------------------------------ channels

ChannelScreen::ChannelScreen(App& app, std::string categoryId, std::string categoryName)
    : Screen(app), categoryId_(std::move(categoryId)), categoryName_(std::move(categoryName)) {
    list_.setRowHeight(68);
}

std::string ChannelScreen::subtitle() const {
    if (loading_) return "Loading channels...";
    if (!error_.empty()) return error_;
    std::string line = std::to_string(list_.size()) + " channels";
    if (!filter_.empty()) line += " matching \"" + filter_ + "\"";
    return line;
}

void ChannelScreen::onEnter() {
    if (channels_.empty() && !loading_) load();
    rebuild();
}

void ChannelScreen::load() {
    loading_ = true;
    error_.clear();

    auto result = std::make_shared<std::vector<iptv::Channel>>();
    const std::string categoryId = categoryId_;
    app_.tasks().post([this, categoryId, result] { *result = app_.xtream().liveStreams(categoryId); },
                      [this, result] {
                          loading_ = false;
                          channels_ = *result;
                          if (channels_.empty()) error_ = "No channels in this category";
                          rebuild();
                      });
}

void ChannelScreen::rebuild() {
    std::vector<ui::ListItem> items;
    for (const iptv::Channel& channel : channels_) {
        if (!filter_.empty() && !core::containsNoCase(channel.name, filter_)) continue;
        ui::ListItem item;
        item.title = channel.name;
        item.imageUrl = channel.logo;
        item.icon = ui::Icon::Live;
        // IPTV channel names carry the codec far more often than the URL does.
        const media::Codec codec = media::codecFromString(channel.name);
        item.badge = codec == media::Codec::Unknown ? "LIVE" : media::codecName(codec);
        item.payload = channel.id;
        item.favorite = app_.settings().isFavorite(favoriteKey("iptv", channel.id));
        if (channel.number > 0) item.subtitle = "Channel " + std::to_string(channel.number);
        items.push_back(item);
    }
    list_.setItems(std::move(items), true);
}

void ChannelScreen::playCurrent() {
    const ui::ListItem* item = list_.current();
    if (item == nullptr) return;
    const auto found = std::find_if(channels_.begin(), channels_.end(),
                                    [item](const iptv::Channel& channel) {
                                        return channel.id == item->payload;
                                    });
    if (found == channels_.end()) return;

    PlayRequest request;
    request.url = found->directUrl.empty() ? app_.xtream().liveUrl(found->id, true) : found->directUrl;
    request.title = found->name;
    request.subtitle = categoryName_;
    request.logo = found->logo;
    request.source = "iptv";
    request.id = favoriteKey("iptv", found->id);
    request.codecHint = found->name;
    request.live = true;
    app_.play(std::move(request));
}

void ChannelScreen::toggleFavoriteCurrent() {
    const ui::ListItem* item = list_.current();
    if (item == nullptr) return;
    const auto found = std::find_if(channels_.begin(), channels_.end(),
                                    [item](const iptv::Channel& channel) {
                                        return channel.id == item->payload;
                                    });
    if (found == channels_.end()) return;

    core::FavoriteEntry entry;
    entry.id = favoriteKey("iptv", found->id);
    entry.title = found->name;
    entry.url = found->directUrl.empty() ? app_.xtream().liveUrl(found->id, true) : found->directUrl;
    entry.logo = found->logo;
    entry.source = "iptv";
    app_.settings().toggleFavorite(entry);
    app_.toast(app_.settings().isFavorite(entry.id) ? "Added to favorites" : "Removed from favorites");
    rebuild();
}

void ChannelScreen::showEpg() {
    const ui::ListItem* item = list_.current();
    if (item == nullptr || epgLoading_) return;

    epgLoading_ = true;
    epgStreamId_ = item->payload;
    const std::string streamId = epgStreamId_;
    const std::string channelName = item->title;
    auto result = std::make_shared<std::vector<iptv::EpgEntry>>();
    app_.tasks().post([this, streamId, result] { *result = app_.xtream().shortEpg(streamId, 8); },
                      [this, result, channelName] {
                          epgLoading_ = false;
                          epg_ = *result;
                          if (epg_.empty()) {
                              app_.dialog().openMessage(channelName, "No EPG data for this channel.");
                              return;
                          }
                          std::string body;
                          for (const iptv::EpgEntry& entry : epg_) {
                              body += epgLine(entry) + "\n";
                              if (!entry.description.empty() && body.size() < 400) {
                                  body += "   " + core::ellipsize(entry.description, 120) + "\n";
                              }
                          }
                          app_.dialog().openMessage(channelName + " — Guide", body);
                      });
}

void ChannelScreen::openSearch() {
    app_.keyboard().open("Search channels", filter_, false, [this](const std::string& text) {
        filter_ = core::trim(text);
        rebuild();
    });
}

bool ChannelScreen::handleAction(ui::Action action) {
    if (list_.handleAction(action)) return true;
    switch (action) {
        case ui::Action::Confirm: playCurrent(); return true;
        case ui::Action::Favorite: toggleFavoriteCurrent(); return true;
        case ui::Action::Context: showEpg(); return true;
        case ui::Action::Menu: openSearch(); return true;
        case ui::Action::Back:
            if (!filter_.empty()) {
                filter_.clear();
                rebuild();
                return true;
            }
            return false;
        default:
            return false;
    }
}

void ChannelScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (loading_ && list_.empty()) {
        ui::drawSpinner(ctx, body, "Loading channels");
        return;
    }
    if (list_.empty()) {
        ui::drawEmptyState(ctx, body, "No channels",
                           filter_.empty() ? error_ : "Nothing matches \"" + filter_ + "\"");
        return;
    }
    list_.render(ctx, body);
}

std::vector<std::pair<std::string, std::string>> ChannelScreen::hints() const {
    return {{"cross", "Watch"}, {"square", "Favorite"}, {"triangle", "Guide"}, {"options", "Search"}};
}

// ---------------------------------------------------------------------- vod

VodScreen::VodScreen(App& app, std::string categoryId, std::string categoryName)
    : Screen(app), categoryId_(std::move(categoryId)), categoryName_(std::move(categoryName)) {}

std::string VodScreen::subtitle() const {
    if (loading_) return "Loading movies...";
    if (!error_.empty()) return error_;
    std::string line = std::to_string(items_.size()) + " movies";
    if (!filter_.empty()) line += " matching \"" + filter_ + "\"";
    return line;
}

void VodScreen::onEnter() {
    if (items_.empty() && !loading_) load();
    rebuild();
}

void VodScreen::load() {
    loading_ = true;
    error_.clear();
    auto result = std::make_shared<std::vector<iptv::VodItem>>();
    const std::string categoryId = categoryId_;
    app_.tasks().post([this, categoryId, result] { *result = app_.xtream().vodStreams(categoryId); },
                      [this, result] {
                          loading_ = false;
                          items_ = *result;
                          if (items_.empty()) error_ = "No movies in this category";
                          rebuild();
                      });
}

void VodScreen::rebuild() {
    std::vector<ui::ListItem> items;
    for (const iptv::VodItem& movie : items_) {
        if (!filter_.empty() && !core::containsNoCase(movie.name, filter_)) continue;
        ui::ListItem item;
        item.title = movie.name;
        item.imageUrl = movie.cover;
        item.icon = ui::Icon::Film;
        item.payload = movie.id;
        item.favorite = app_.settings().isFavorite(favoriteKey("vod", movie.id));
        items.push_back(item);
    }
    grid_.setItems(std::move(items), true);
}

void VodScreen::playCurrent() {
    const ui::ListItem* item = grid_.current();
    if (item == nullptr) return;
    const auto found = std::find_if(items_.begin(), items_.end(), [item](const iptv::VodItem& movie) {
        return movie.id == item->payload;
    });
    if (found == items_.end()) return;

    PlayRequest request;
    request.url = app_.xtream().vodUrl(found->id, found->extension);
    request.title = found->name;
    request.subtitle = categoryName_;
    request.logo = found->cover;
    request.source = "vod";
    request.id = favoriteKey("vod", found->id);
    request.live = false;
    app_.play(std::move(request));
}

void VodScreen::toggleFavoriteCurrent() {
    const ui::ListItem* item = grid_.current();
    if (item == nullptr) return;
    const auto found = std::find_if(items_.begin(), items_.end(), [item](const iptv::VodItem& movie) {
        return movie.id == item->payload;
    });
    if (found == items_.end()) return;

    core::FavoriteEntry entry;
    entry.id = favoriteKey("vod", found->id);
    entry.title = found->name;
    entry.url = app_.xtream().vodUrl(found->id, found->extension);
    entry.logo = found->cover;
    entry.source = "vod";
    app_.settings().toggleFavorite(entry);
    app_.toast(app_.settings().isFavorite(entry.id) ? "Added to favorites" : "Removed from favorites");
    rebuild();
}

void VodScreen::openSearch() {
    app_.keyboard().open("Search movies", filter_, false, [this](const std::string& text) {
        filter_ = core::trim(text);
        rebuild();
    });
}

bool VodScreen::handleAction(ui::Action action) {
    if (grid_.handleAction(action)) return true;
    switch (action) {
        case ui::Action::Confirm: playCurrent(); return true;
        case ui::Action::Favorite: toggleFavoriteCurrent(); return true;
        case ui::Action::Menu: openSearch(); return true;
        case ui::Action::Back:
            if (!filter_.empty()) {
                filter_.clear();
                rebuild();
                return true;
            }
            return false;
        default:
            return false;
    }
}

void VodScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (loading_ && grid_.empty()) {
        ui::drawSpinner(ctx, body, "Loading movies");
        return;
    }
    if (grid_.empty()) {
        ui::drawEmptyState(ctx, body, "No movies",
                           filter_.empty() ? error_ : "Nothing matches \"" + filter_ + "\"");
        return;
    }
    grid_.render(ctx, body);
}

std::vector<std::pair<std::string, std::string>> VodScreen::hints() const {
    return {{"cross", "Play"}, {"square", "Favorite"}, {"options", "Search"}};
}

// ------------------------------------------------------------------- series

SeriesScreen::SeriesScreen(App& app, std::string categoryId, std::string categoryName)
    : Screen(app), categoryId_(std::move(categoryId)), categoryName_(std::move(categoryName)) {}

std::string SeriesScreen::subtitle() const {
    if (loading_) return "Loading series...";
    if (!error_.empty()) return error_;
    std::string line = std::to_string(items_.size()) + " shows";
    if (!filter_.empty()) line += " matching \"" + filter_ + "\"";
    return line;
}

void SeriesScreen::onEnter() {
    if (items_.empty() && !loading_) load();
    rebuild();
}

void SeriesScreen::load() {
    loading_ = true;
    error_.clear();
    auto result = std::make_shared<std::vector<iptv::SeriesItem>>();
    const std::string categoryId = categoryId_;
    app_.tasks().post([this, categoryId, result] { *result = app_.xtream().series(categoryId); },
                      [this, result] {
                          loading_ = false;
                          items_ = *result;
                          if (items_.empty()) error_ = "No series in this category";
                          rebuild();
                      });
}

void SeriesScreen::rebuild() {
    std::vector<ui::ListItem> items;
    for (const iptv::SeriesItem& show : items_) {
        if (!filter_.empty() && !core::containsNoCase(show.name, filter_)) continue;
        ui::ListItem item;
        item.title = show.name;
        item.imageUrl = show.cover;
        item.icon = ui::Icon::Film;
        item.payload = show.id;
        items.push_back(item);
    }
    grid_.setItems(std::move(items), true);
}

void SeriesScreen::openCurrent() {
    const ui::ListItem* item = grid_.current();
    if (item == nullptr) return;
    const auto found =
        std::find_if(items_.begin(), items_.end(),
                     [item](const iptv::SeriesItem& show) { return show.id == item->payload; });
    if (found == items_.end()) return;
    app_.push(ScreenPtr(new SeriesDetailScreen(app_, *found)));
}

void SeriesScreen::openSearch() {
    app_.keyboard().open("Search series", filter_, false, [this](const std::string& text) {
        filter_ = core::trim(text);
        rebuild();
    });
}

bool SeriesScreen::handleAction(ui::Action action) {
    if (grid_.handleAction(action)) return true;
    switch (action) {
        case ui::Action::Confirm: openCurrent(); return true;
        case ui::Action::Menu: openSearch(); return true;
        case ui::Action::Back:
            if (!filter_.empty()) {
                filter_.clear();
                rebuild();
                return true;
            }
            return false;
        default:
            return false;
    }
}

void SeriesScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (loading_ && grid_.empty()) {
        ui::drawSpinner(ctx, body, "Loading series");
        return;
    }
    if (grid_.empty()) {
        ui::drawEmptyState(ctx, body, "No series",
                           filter_.empty() ? error_ : "Nothing matches \"" + filter_ + "\"");
        return;
    }
    grid_.render(ctx, body);
}

std::vector<std::pair<std::string, std::string>> SeriesScreen::hints() const {
    return {{"cross", "Open"}, {"options", "Search"}};
}

// ------------------------------------------------------------ series detail

SeriesDetailScreen::SeriesDetailScreen(App& app, iptv::SeriesItem show)
    : Screen(app), show_(std::move(show)) {
    list_.setShowImages(false);
    list_.setRowHeight(62);
}

std::string SeriesDetailScreen::subtitle() const {
    if (loading_) return "Loading episodes...";
    if (!error_.empty()) return error_;
    if (seasons_.empty()) return show_.rating;
    return "Season " + std::to_string(seasons_[static_cast<size_t>(seasonIndex_)].number) + " of " +
           std::to_string(seasons_.size()) + "  ·  L1/R1 change season";
}

void SeriesDetailScreen::onEnter() {
    if (seasons_.empty() && !loading_) load();
}

void SeriesDetailScreen::load() {
    loading_ = true;
    error_.clear();
    auto result = std::make_shared<std::vector<iptv::Season>>();
    const std::string seriesId = show_.id;
    app_.tasks().post([this, seriesId, result] { *result = app_.xtream().seriesInfo(seriesId); },
                      [this, result] {
                          loading_ = false;
                          seasons_ = *result;
                          if (seasons_.empty()) error_ = "No episodes found for this show";
                          seasonIndex_ = 0;
                          rebuild();
                      });
}

void SeriesDetailScreen::rebuild() {
    std::vector<ui::ListItem> items;
    if (!seasons_.empty()) {
        const iptv::Season& season = seasons_[static_cast<size_t>(seasonIndex_)];
        for (const iptv::Episode& episode : season.episodes) {
            ui::ListItem item;
            char prefix[16];
            snprintf(prefix, sizeof(prefix), "S%02dE%02d", season.number, episode.episode);
            item.title = std::string(prefix) + "  " + episode.title;
            item.subtitle = core::ellipsize(episode.plot, 110);
            item.payload = episode.id;
            if (episode.durationSeconds > 0) {
                item.badge = core::formatDuration(episode.durationSeconds);
            }
            items.push_back(item);
        }
    }
    list_.setItems(std::move(items), true);
}

void SeriesDetailScreen::playCurrent() {
    if (seasons_.empty()) return;
    const ui::ListItem* item = list_.current();
    if (item == nullptr) return;
    const iptv::Season& season = seasons_[static_cast<size_t>(seasonIndex_)];

    // Queue the rest of the season so playback continues automatically.
    std::vector<PlayRequest> queue;
    size_t index = 0;
    for (size_t i = 0; i < season.episodes.size(); ++i) {
        const iptv::Episode& episode = season.episodes[i];
        PlayRequest entry;
        entry.url = app_.xtream().seriesUrl(episode.id, episode.extension);
        entry.title = show_.name + " · S" + std::to_string(season.number) + "E" +
                      std::to_string(episode.episode);
        entry.subtitle = episode.title;
        entry.logo = show_.cover;
        entry.source = "series";
        entry.id = favoriteKey("series", episode.id);
        queue.push_back(entry);
        if (episode.id == item->payload) index = i;
    }
    if (queue.empty()) return;

    PlayRequest request = queue[index];
    request.queue = std::move(queue);
    request.queueIndex = index;
    app_.play(std::move(request));
}

bool SeriesDetailScreen::handleAction(ui::Action action) {
    switch (action) {
        case ui::Action::PageUp:
            if (seasonIndex_ > 0) {
                --seasonIndex_;
                list_.select(0);
                rebuild();
            }
            return true;
        case ui::Action::PageDown:
            if (seasonIndex_ + 1 < static_cast<int>(seasons_.size())) {
                ++seasonIndex_;
                list_.select(0);
                rebuild();
            }
            return true;
        case ui::Action::Confirm: playCurrent(); return true;
        case ui::Action::Context:
            app_.dialog().openMessage(show_.name,
                                      show_.plot.empty() ? "No description available." : show_.plot);
            return true;
        default:
            return list_.handleAction(action);
    }
}

void SeriesDetailScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (loading_ && list_.empty()) {
        ui::drawSpinner(ctx, body, "Loading episodes");
        return;
    }

    const ui::Theme& theme = *ctx.theme;
    const int posterWidth = 200;
    const SDL_Rect poster{body.x, body.y, posterWidth, static_cast<int>(posterWidth * 1.5f)};
    ui::fillRoundedRect(ctx.renderer, poster, 12, theme.surface);
    if (SDL_Texture* texture = ctx.images->get(show_.cover)) {
        SDL_RenderCopy(ctx.renderer, texture, nullptr, &poster);
    }
    if (!show_.plot.empty()) {
        int y = poster.y + poster.h + 12;
        for (const std::string& line : ctx.fonts->small.wrap(show_.plot, posterWidth)) {
            if (y > body.y + body.h - ctx.fonts->small.lineHeight()) break;
            ctx.fonts->small.draw(line, poster.x, y, theme.textFaint);
            y += ctx.fonts->small.lineHeight();
        }
    }

    const SDL_Rect listRect{body.x + posterWidth + 24, body.y, body.w - posterWidth - 24, body.h};
    if (list_.empty()) {
        ui::drawEmptyState(ctx, listRect, "No episodes", error_);
        return;
    }
    list_.render(ctx, listRect);
}

std::vector<std::pair<std::string, std::string>> SeriesDetailScreen::hints() const {
    return {{"cross", "Play"}, {"l1,r1", "Season"}, {"triangle", "Plot"}};
}

// ------------------------------------------------------------------ library

LibraryScreen::LibraryScreen(App& app, Mode mode) : Screen(app), mode_(mode) {
    list_.setRowHeight(68);
}

std::string LibraryScreen::title() const {
    return mode_ == Mode::Favorites ? "Favorites" : "Recently played";
}

std::string LibraryScreen::subtitle() const {
    return std::to_string(list_.size()) + (mode_ == Mode::Favorites ? " favorites" : " entries");
}

void LibraryScreen::onEnter() { rebuild(); }

void LibraryScreen::rebuild() {
    std::vector<ui::ListItem> items;
    if (mode_ == Mode::Favorites) {
        for (const core::FavoriteEntry& entry : app_.settings().favorites) {
            ui::ListItem item;
            item.title = entry.title;
            item.subtitle = entry.source;
            item.imageUrl = entry.logo;
            item.icon = entry.source == "usb" ? ui::Icon::Usb : ui::Icon::Film;
            item.favorite = true;
            item.payload = entry.id;
            items.push_back(item);
        }
    } else {
        for (const core::HistoryEntry& entry : app_.settings().history) {
            ui::ListItem item;
            item.title = entry.title;
            item.subtitle = entry.durationMs > 0
                                ? core::formatDuration(entry.positionMs / 1000) + " / " +
                                      core::formatDuration(entry.durationMs / 1000)
                                : entry.source;
            item.icon = entry.source == "usb" ? ui::Icon::Usb : ui::Icon::Film;
            item.payload = entry.id;
            items.push_back(item);
        }
    }
    list_.setItems(std::move(items), true);
}

bool LibraryScreen::handleAction(ui::Action action) {
    if (list_.handleAction(action)) return true;
    const ui::ListItem* item = list_.current();

    switch (action) {
        case ui::Action::Confirm: {
            if (item == nullptr) return true;
            PlayRequest request;
            if (mode_ == Mode::Favorites) {
                for (const core::FavoriteEntry& entry : app_.settings().favorites) {
                    if (entry.id != item->payload) continue;
                    request.url = entry.url;
                    request.title = entry.title;
                    request.logo = entry.logo;
                    request.source = entry.source;
                    request.id = entry.id;
                    request.live = entry.source == "iptv";
                }
            } else {
                for (const core::HistoryEntry& entry : app_.settings().history) {
                    if (entry.id != item->payload) continue;
                    request.url = entry.url;
                    request.title = entry.title;
                    request.source = entry.source;
                    request.id = entry.id;
                    request.live = entry.durationMs <= 0;
                }
            }
            app_.play(std::move(request));
            return true;
        }
        case ui::Action::Favorite: {
            if (item == nullptr || mode_ != Mode::Favorites) return true;
            for (const core::FavoriteEntry& entry : app_.settings().favorites) {
                if (entry.id != item->payload) continue;
                app_.settings().toggleFavorite(entry);
                break;
            }
            app_.toast("Removed from favorites");
            rebuild();
            return true;
        }
        default:
            return false;
    }
}

void LibraryScreen::render(const ui::UiContext& ctx, const SDL_Rect& body) {
    if (list_.empty()) {
        ui::drawEmptyState(ctx, body,
                           mode_ == Mode::Favorites ? "No favorites yet" : "Nothing played yet",
                           mode_ == Mode::Favorites
                               ? "Press Square on any channel, movie or file to pin it here."
                               : "Playback progress shows up here so you can resume later.");
        return;
    }
    list_.render(ctx, body);
}

std::vector<std::pair<std::string, std::string>> LibraryScreen::hints() const {
    if (mode_ == Mode::Favorites) return {{"cross", "Play"}, {"square", "Remove"}};
    return {{"cross", "Resume"}};
}

}  // namespace app
