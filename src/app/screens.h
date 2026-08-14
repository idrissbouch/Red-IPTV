#pragma once

#include <string>
#include <vector>

#include "app/screen.h"
#include "core/util.h"
#include "dlna/mediaserver.h"
#include "iptv/xtream.h"

namespace app {

// Landing screen: a row of section tiles plus the "continue watching" strip.
class HomeScreen : public Screen {
public:
    explicit HomeScreen(App& app);

    std::string title() const override { return "Red-IPTV"; }
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    struct Tile {
        std::string label;
        std::string hint;
        ui::Icon icon = ui::Icon::Film;
        int id = 0;
    };

    void openTile(int id);

    std::vector<Tile> tiles_;
    int selected_ = 0;
    int focusRow_ = 0;  // 0 = tiles, 1 = continue watching
    ui::ListView recent_;
};

enum class CatalogKind { Live, Vod, Series };

// Category list for live / movies / series.
class CategoryScreen : public Screen {
public:
    CategoryScreen(App& app, CatalogKind kind);

    std::string title() const override;
    std::string subtitle() const override;
    void onEnter() override;
    void update() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void load();
    void openCurrent();

    CatalogKind kind_;
    bool loading_ = false;
    std::string error_;
    std::vector<iptv::Category> categories_;
    ui::ListView list_;
};

// Live channel list with EPG "now/next" and instant playback.
class ChannelScreen : public Screen {
public:
    ChannelScreen(App& app, std::string categoryId, std::string categoryName);

    std::string title() const override { return categoryName_; }
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void load();
    void rebuild();
    void playCurrent();
    void toggleFavoriteCurrent();
    void showEpg();
    void openSearch();

    std::string categoryId_;
    std::string categoryName_;
    std::string filter_;
    std::string error_;
    bool loading_ = false;
    std::vector<iptv::Channel> channels_;
    std::vector<iptv::EpgEntry> epg_;
    bool epgLoading_ = false;
    std::string epgStreamId_;
    ui::ListView list_;
};

// Movie grid.
class VodScreen : public Screen {
public:
    VodScreen(App& app, std::string categoryId, std::string categoryName);

    std::string title() const override { return categoryName_; }
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void load();
    void rebuild();
    void playCurrent();
    void toggleFavoriteCurrent();
    void openSearch();

    std::string categoryId_;
    std::string categoryName_;
    std::string filter_;
    std::string error_;
    bool loading_ = false;
    std::vector<iptv::VodItem> items_;
    ui::PosterGrid grid_;
};

// Series grid; selecting a show opens its seasons/episodes.
class SeriesScreen : public Screen {
public:
    SeriesScreen(App& app, std::string categoryId, std::string categoryName);

    std::string title() const override { return categoryName_; }
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void load();
    void rebuild();
    void openCurrent();
    void openSearch();

    std::string categoryId_;
    std::string categoryName_;
    std::string filter_;
    std::string error_;
    bool loading_ = false;
    std::vector<iptv::SeriesItem> items_;
    ui::PosterGrid grid_;
};

// Season / episode list for one show, with "play from here" queueing.
class SeriesDetailScreen : public Screen {
public:
    SeriesDetailScreen(App& app, iptv::SeriesItem show);

    std::string title() const override { return show_.name; }
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void load();
    void rebuild();
    void playCurrent();

    iptv::SeriesItem show_;
    bool loading_ = false;
    std::string error_;
    std::vector<iptv::Season> seasons_;
    int seasonIndex_ = 0;
    ui::ListView list_;
};

// The M3U playlists saved in Settings.
class PlaylistsScreen : public Screen {
public:
    explicit PlaylistsScreen(App& app);

    std::string title() const override { return "Playlists"; }
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void rebuild();
    void openCurrent();
    void removeCurrent();

    ui::ListView list_;
};

// Channels of one M3U playlist, fetched over http(s) or read from USB/internal
// storage.
class PlaylistChannelsScreen : public Screen {
public:
    PlaylistChannelsScreen(App& app, core::PlaylistProfile playlist);

    std::string title() const override { return playlist_.name; }
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void load();
    void rebuild();
    void playCurrent();
    void toggleFavoriteCurrent();
    void openSearch();
    void cycleGroup(int delta);
    const iptv::Channel* channelFor(const ui::ListItem* item) const;

    core::PlaylistProfile playlist_;
    bool loading_ = false;
    std::string error_;
    std::vector<iptv::Channel> channels_;
    std::vector<iptv::Category> groups_;
    int groupIndex_ = 0;  // 0 = every group
    std::string filter_;
    ui::ListView list_;
};

// Favourites across every source, and the resume list.
class LibraryScreen : public Screen {
public:
    enum class Mode { Favorites, History };

    LibraryScreen(App& app, Mode mode);

    std::string title() const override;
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void rebuild();

    Mode mode_;
    ui::ListView list_;
};

// SSDP discovery results (DLNA/UPnP MediaServers).
class DlnaServersScreen : public Screen {
public:
    explicit DlnaServersScreen(App& app);

    std::string title() const override { return "Network Media"; }
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void scan();
    void rebuild();

    bool scanning_ = false;
    std::vector<dlna::MediaServer> servers_;
    ui::ListView list_;
};

// ContentDirectory browser for one MediaServer.
class DlnaBrowseScreen : public Screen {
public:
    DlnaBrowseScreen(App& app, dlna::MediaServer server, std::string objectId,
                     std::string folderName);

    std::string title() const override { return folderName_; }
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void load();
    void rebuild();
    void openCurrent();
    void openSearch();

    dlna::MediaServer server_;
    std::string objectId_;
    std::string folderName_;
    bool loading_ = false;
    std::string error_;
    int total_ = 0;
    std::vector<dlna::DidlItem> items_;
    ui::ListView list_;
};

// USB / internal storage browser.
class UsbScreen : public Screen {
public:
    UsbScreen(App& app, std::string path);

    std::string title() const override;
    std::string subtitle() const override { return path_; }
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    void load();
    void openCurrent();

    std::string path_;
    bool roots_ = false;  // showing the list of mount points
    std::vector<core::DirEntry> entries_;
    ui::ListView list_;
};

// Cast target status: how to reach the console from a phone/PC.
class CastScreen : public Screen {
public:
    explicit CastScreen(App& app);

    std::string title() const override { return "Cast Receiver"; }
    std::string subtitle() const override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;
};

// Settings, including the Xtream portal editor.
class SettingsScreen : public Screen {
public:
    explicit SettingsScreen(App& app);

    std::string title() const override { return "Settings"; }
    std::string subtitle() const override;
    void onEnter() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;

private:
    enum class Row {
        Portal,
        AddPortal,
        RemovePortal,
        TestPortal,
        Playlist,
        UsbRoot,
        Renderer,
        RendererName,
        RendererPort,
        Aspect,
        SeekStep,
        Volume,
        Subtitles,
        Resume,
        Autoplay,
        TrueBlack,
        Accent,
        FontScale,
        Clock,
        Fps,
        ClearFavorites,
        ClearHistory,
        ViewLog,
        About,
    };

    struct Entry {
        Row row;
        std::string label;
        std::string value;
        std::string hint;
        bool header = false;
    };

    void rebuild();
    void activate(Row row);
    void adjust(Row row, int delta);
    void editPortal(int index);

    std::vector<Entry> entries_;
    int selected_ = 1;
    int scroll_ = 0;
};

// About / credits.
class AboutScreen : public Screen {
public:
    explicit AboutScreen(App& app) : Screen(app) {}

    std::string title() const override { return "About"; }
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;
    std::vector<std::pair<std::string, std::string>> hints() const override;
};

// Fullscreen playback with an auto-hiding OSD.
class PlayerScreen : public Screen {
public:
    explicit PlayerScreen(App& app);

    std::string title() const override { return "Now Playing"; }
    bool fullscreen() const override { return true; }
    void onEnter() override;
    void onExit() override;
    void update() override;
    bool handleAction(ui::Action action) override;
    void render(const ui::UiContext& ctx, const SDL_Rect& body) override;

private:
    void showOsd();
    void saveProgress();

    uint64_t osdUntil_ = 0;
    uint64_t lastSaveMs_ = 0;
};

}  // namespace app
