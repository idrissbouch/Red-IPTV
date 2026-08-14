#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/settings.h"

namespace iptv {

struct Category {
    std::string id;
    std::string name;
};

struct Channel {
    std::string id;          // Xtream stream_id, or the URL for plain playlists
    std::string name;
    std::string logo;
    std::string categoryId;
    std::string epgChannelId;
    std::string directUrl;   // set for M3U entries, empty for Xtream streams
    int number = 0;
    bool isVod = false;
};

struct VodItem {
    std::string id;
    std::string name;
    std::string cover;
    std::string categoryId;
    std::string extension = "mp4";
    std::string rating;
    std::string added;
};

struct SeriesItem {
    std::string id;
    std::string name;
    std::string cover;
    std::string categoryId;
    std::string plot;
    std::string rating;
};

struct Episode {
    std::string id;
    std::string title;
    std::string extension = "mp4";
    std::string plot;
    int season = 1;
    int episode = 1;
    int64_t durationSeconds = 0;
};

struct Season {
    int number = 1;
    std::vector<Episode> episodes;
};

struct EpgEntry {
    std::string title;
    std::string description;
    int64_t startUnix = 0;
    int64_t endUnix = 0;
};

struct AccountInfo {
    std::string username;
    std::string status;
    std::string expiryDate;
    std::string maxConnections;
    std::string activeConnections;
    bool trial = false;
    bool authenticated = false;
    std::string message;
};

// Xtream Codes player_api.php client. All calls are blocking and intended to be
// issued from a worker thread.
class XtreamClient {
public:
    void configure(const core::XtreamProfile& profile);
    bool configured() const { return !server_.empty() && !username_.empty(); }
    const std::string& lastError() const { return lastError_; }

    AccountInfo authenticate();
    std::vector<Category> liveCategories();
    std::vector<Category> vodCategories();
    std::vector<Category> seriesCategories();
    std::vector<Channel> liveStreams(const std::string& categoryId = std::string());
    std::vector<VodItem> vodStreams(const std::string& categoryId = std::string());
    std::vector<SeriesItem> series(const std::string& categoryId = std::string());
    std::vector<Season> seriesInfo(const std::string& seriesId);
    std::vector<EpgEntry> shortEpg(const std::string& streamId, int limit = 8);

    std::string liveUrl(const std::string& streamId, bool preferHls = true) const;
    std::string vodUrl(const std::string& streamId, const std::string& extension) const;
    std::string seriesUrl(const std::string& episodeId, const std::string& extension) const;

private:
    std::string apiUrl(const std::string& action, const std::string& extra = std::string()) const;
    std::string fetch(const std::string& url);

    std::string server_;
    std::string username_;
    std::string password_;
    std::string lastError_;
};

}  // namespace iptv
