#include "iptv/xtream.h"

#include <cstdlib>

#include "core/json.h"
#include "core/log.h"
#include "core/util.h"
#include "net/http.h"

namespace iptv {
namespace {

std::string base64Decode(const std::string& in) {
    static const std::string table =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int value = 0;
    int bits = -8;
    for (const char c : in) {
        const size_t index = table.find(c);
        if (index == std::string::npos) {
            if (c == '=') break;
            continue;  // skip whitespace and newlines
        }
        value = (value << 6) + static_cast<int>(index);
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<char>((value >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

// Xtream EPG timestamps arrive either as "YYYY-MM-DD HH:MM:SS" or as an
// epoch string in the `start_timestamp` field.
int64_t parseEpgTime(const core::Json& item, const char* epochKey, const char* textKey) {
    const int64_t epoch = item.num(epochKey, 0);
    if (epoch > 0) return epoch;

    const std::string text = item.str(textKey);
    if (text.size() < 19) return 0;
    tm parts{};
    parts.tm_year = atoi(text.substr(0, 4).c_str()) - 1900;
    parts.tm_mon = atoi(text.substr(5, 2).c_str()) - 1;
    parts.tm_mday = atoi(text.substr(8, 2).c_str());
    parts.tm_hour = atoi(text.substr(11, 2).c_str());
    parts.tm_min = atoi(text.substr(14, 2).c_str());
    parts.tm_sec = atoi(text.substr(17, 2).c_str());
    return static_cast<int64_t>(timegm(&parts));
}

std::string normalizeServer(std::string server) {
    server = core::trim(server);
    while (!server.empty() && server.back() == '/') server.pop_back();
    if (!core::startsWith(core::toLower(server), "http")) server = "http://" + server;
    return server;
}

std::vector<Category> parseCategories(const core::Json& root) {
    std::vector<Category> out;
    for (const core::Json& item : root.items()) {
        Category category;
        category.id = item.str("category_id");
        category.name = core::decodeEntities(item.str("category_name"));
        if (!category.id.empty()) out.push_back(category);
    }
    return out;
}

}  // namespace

void XtreamClient::configure(const core::XtreamProfile& profile) {
    server_ = normalizeServer(profile.server);
    username_ = core::trim(profile.username);
    password_ = core::trim(profile.password);
}

std::string XtreamClient::apiUrl(const std::string& action, const std::string& extra) const {
    std::string url = server_ + "/player_api.php?username=" + core::urlEncode(username_) +
                      "&password=" + core::urlEncode(password_);
    if (!action.empty()) url += "&action=" + action;
    if (!extra.empty()) url += extra;
    return url;
}

std::string XtreamClient::fetch(const std::string& url) {
    lastError_.clear();
    const net::HttpResponse response = net::HttpClient::instance().get(url);
    if (!response.ok()) {
        lastError_ = response.error.empty() ? ("HTTP " + std::to_string(response.status))
                                           : response.error;
        LOGW("xtream: request failed (%s): %s", lastError_.c_str(), url.c_str());
        return std::string();
    }
    return response.body;
}

AccountInfo XtreamClient::authenticate() {
    AccountInfo info;
    if (!configured()) {
        info.message = "Portal, username and password are required";
        return info;
    }

    const std::string body = fetch(apiUrl(std::string()));
    if (body.empty()) {
        info.message = lastError_.empty() ? "No response from portal" : lastError_;
        return info;
    }

    const core::Json root = core::Json::parse(body);
    const core::Json& user = root["user_info"];
    info.username = user.str("username", username_);
    info.status = user.str("status");
    info.maxConnections = user.str("max_connections");
    info.activeConnections = user.str("active_cons");
    info.trial = user.num("is_trial", 0) != 0;

    const int64_t expiry = user.num("exp_date", 0);
    info.expiryDate = expiry > 0 ? core::formatClock(expiry) : "Unlimited";
    info.authenticated = user.num("auth", 0) == 1 || core::toLower(info.status) == "active";
    if (!info.authenticated) {
        info.message = info.status.empty() ? "Authentication rejected by portal" : info.status;
    }
    return info;
}

std::vector<Category> XtreamClient::liveCategories() {
    return parseCategories(core::Json::parse(fetch(apiUrl("get_live_categories"))));
}

std::vector<Category> XtreamClient::vodCategories() {
    return parseCategories(core::Json::parse(fetch(apiUrl("get_vod_categories"))));
}

std::vector<Category> XtreamClient::seriesCategories() {
    return parseCategories(core::Json::parse(fetch(apiUrl("get_series_categories"))));
}

std::vector<Channel> XtreamClient::liveStreams(const std::string& categoryId) {
    const std::string extra =
        categoryId.empty() ? std::string() : "&category_id=" + core::urlEncode(categoryId);
    const core::Json root = core::Json::parse(fetch(apiUrl("get_live_streams", extra)));

    std::vector<Channel> out;
    out.reserve(root.size());
    for (const core::Json& item : root.items()) {
        Channel channel;
        channel.id = item.str("stream_id");
        if (channel.id.empty()) continue;
        channel.name = core::decodeEntities(item.str("name"));
        channel.logo = item.str("stream_icon");
        channel.categoryId = item.str("category_id");
        channel.epgChannelId = item.str("epg_channel_id");
        channel.number = static_cast<int>(item.num("num", 0));
        out.push_back(channel);
    }
    return out;
}

std::vector<VodItem> XtreamClient::vodStreams(const std::string& categoryId) {
    const std::string extra =
        categoryId.empty() ? std::string() : "&category_id=" + core::urlEncode(categoryId);
    const core::Json root = core::Json::parse(fetch(apiUrl("get_vod_streams", extra)));

    std::vector<VodItem> out;
    out.reserve(root.size());
    for (const core::Json& item : root.items()) {
        VodItem movie;
        movie.id = item.str("stream_id");
        if (movie.id.empty()) continue;
        movie.name = core::decodeEntities(item.str("name"));
        movie.cover = item.str("stream_icon");
        if (movie.cover.empty()) movie.cover = item.str("cover");
        movie.categoryId = item.str("category_id");
        movie.rating = item.str("rating");
        movie.added = item.str("added");
        const std::string extension = item.str("container_extension");
        if (!extension.empty()) movie.extension = extension;
        out.push_back(movie);
    }
    return out;
}

std::vector<SeriesItem> XtreamClient::series(const std::string& categoryId) {
    const std::string extra =
        categoryId.empty() ? std::string() : "&category_id=" + core::urlEncode(categoryId);
    const core::Json root = core::Json::parse(fetch(apiUrl("get_series", extra)));

    std::vector<SeriesItem> out;
    out.reserve(root.size());
    for (const core::Json& item : root.items()) {
        SeriesItem show;
        show.id = item.str("series_id");
        if (show.id.empty()) continue;
        show.name = core::decodeEntities(item.str("name"));
        show.cover = item.str("cover");
        show.categoryId = item.str("category_id");
        show.plot = core::decodeEntities(item.str("plot"));
        show.rating = item.str("rating");
        out.push_back(show);
    }
    return out;
}

std::vector<Season> XtreamClient::seriesInfo(const std::string& seriesId) {
    const core::Json root = core::Json::parse(
        fetch(apiUrl("get_series_info", "&series_id=" + core::urlEncode(seriesId))));

    std::vector<Season> seasons;
    const core::Json& episodes = root["episodes"];
    for (const std::string& key : episodes.keys()) {
        Season season;
        season.number = atoi(key.c_str());
        for (const core::Json& item : episodes[key].items()) {
            Episode episode;
            episode.id = item.str("id");
            if (episode.id.empty()) continue;
            episode.title = core::decodeEntities(item.str("title"));
            episode.episode = static_cast<int>(item.num("episode_num", 0));
            episode.season = season.number;
            const std::string extension = item.str("container_extension");
            if (!extension.empty()) episode.extension = extension;
            const core::Json& info = item["info"];
            episode.plot = core::decodeEntities(info.str("plot"));
            episode.durationSeconds = info.num("duration_secs", 0);
            season.episodes.push_back(episode);
        }
        if (!season.episodes.empty()) seasons.push_back(season);
    }
    return seasons;
}

std::vector<EpgEntry> XtreamClient::shortEpg(const std::string& streamId, int limit) {
    const std::string extra = "&stream_id=" + core::urlEncode(streamId) + "&limit=" +
                              std::to_string(limit);
    const core::Json root = core::Json::parse(fetch(apiUrl("get_short_epg", extra)));

    std::vector<EpgEntry> out;
    for (const core::Json& item : root["epg_listings"].items()) {
        EpgEntry entry;
        entry.title = core::decodeEntities(base64Decode(item.str("title")));
        entry.description = core::decodeEntities(base64Decode(item.str("description")));
        if (entry.title.empty()) entry.title = core::decodeEntities(item.str("title"));
        entry.startUnix = parseEpgTime(item, "start_timestamp", "start");
        entry.endUnix = parseEpgTime(item, "stop_timestamp", "end");
        out.push_back(entry);
    }
    return out;
}

std::string XtreamClient::liveUrl(const std::string& streamId, bool preferHls) const {
    const std::string base = server_ + "/live/" + core::urlEncode(username_) + "/" +
                             core::urlEncode(password_) + "/" + streamId;
    return preferHls ? base + ".m3u8" : base + ".ts";
}

std::string XtreamClient::vodUrl(const std::string& streamId, const std::string& extension) const {
    return server_ + "/movie/" + core::urlEncode(username_) + "/" + core::urlEncode(password_) +
           "/" + streamId + "." + (extension.empty() ? "mp4" : extension);
}

std::string XtreamClient::seriesUrl(const std::string& episodeId,
                                    const std::string& extension) const {
    return server_ + "/series/" + core::urlEncode(username_) + "/" + core::urlEncode(password_) +
           "/" + episodeId + "." + (extension.empty() ? "mp4" : extension);
}

}  // namespace iptv
