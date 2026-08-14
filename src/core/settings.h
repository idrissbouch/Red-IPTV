#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace core {

struct XtreamProfile {
    std::string name;
    std::string server;  // http://host:port
    std::string username;
    std::string password;
};

struct PlaylistProfile {
    std::string name;
    std::string url;  // http(s):// or /mnt/usbX/... m3u8 playlist
};

struct FavoriteEntry {
    std::string id;     // stable key: "<source>|<stream id or url>"
    std::string title;
    std::string url;
    std::string logo;
    std::string source;  // "iptv", "dlna", "usb"
};

struct HistoryEntry {
    std::string id;
    std::string title;
    std::string url;
    std::string source;
    int64_t positionMs = 0;
    int64_t durationMs = 0;
    int64_t timestamp = 0;
};

enum class AspectMode { Fit = 0, Fill = 1, Stretch = 2, Zoom = 3 };

// Persistent user configuration. A single instance is owned by the App and
// saved lazily whenever a screen mutates it.
class Settings {
public:
    // Render resolution of the SDL framebuffer; the console scales to 1080p.
    int renderWidth = 1280;
    int renderHeight = 720;

    uint32_t accentColor = 0xFFE00A1E;  // Red-IPTV signature red (ARGB)
    bool trueBlack = true;              // AMOLED-black backgrounds
    bool animations = true;
    bool showClock = true;
    bool showFps = false;
    int fontScalePercent = 100;

    AspectMode aspectMode = AspectMode::Fit;
    int volumePercent = 100;
    bool resumePlayback = true;
    bool autoplayNext = true;
    int seekStepSeconds = 10;
    int osdTimeoutSeconds = 5;
    bool subtitlesEnabled = true;
    int bufferSizeMb = 8;

    bool rendererEnabled = true;   // DLNA MediaRenderer (cast target)
    std::string rendererName = "Red-IPTV (PS4)";
    int rendererPort = 9601;
    bool rendererAutoPlay = true;

    std::string epgTimeOffset = "+00:00";
    int activeProfile = -1;
    std::vector<XtreamProfile> profiles;
    std::vector<PlaylistProfile> playlists;
    std::vector<FavoriteEntry> favorites;
    std::vector<HistoryEntry> history;
    std::string usbRoot = "/mnt/usb0";
    std::string deviceUuid;

    static std::string dataDirectory();

    void load();
    void save();
    void markDirty() { dirty_ = true; }
    void saveIfDirty() {
        if (dirty_) save();
    }

    const XtreamProfile* activeXtream() const;
    bool isFavorite(const std::string& id) const;
    void toggleFavorite(const FavoriteEntry& entry);
    void recordHistory(const HistoryEntry& entry);
    const HistoryEntry* findHistory(const std::string& id) const;

private:
    bool dirty_ = false;
    mutable std::mutex mutex_;
};

}  // namespace core
