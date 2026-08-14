#include "core/settings.h"

#include <algorithm>
#include <ctime>

#include "core/json.h"
#include "core/log.h"
#include "core/util.h"

namespace core {
namespace {

constexpr size_t kMaxHistory = 60;

// Writable locations on a jailbroken console, most preferred first.
const char* const kDataRoots[] = {"/data/RedIPTV", "/mnt/usb0/RedIPTV", "/user/data/RedIPTV",
                                  "/download0/RedIPTV"};

}  // namespace

std::string Settings::dataDirectory() {
    static std::string cached;
    if (!cached.empty()) return cached;
    for (const char* root : kDataRoots) {
        if (directoryExists(root) || makeDirectories(root)) {
            cached = root;
            return cached;
        }
    }
    cached = "/data";
    return cached;
}

void Settings::load() {
    const std::string path = dataDirectory() + "/settings.json";
    std::string text;
    if (!readFile(path, &text) || text.empty()) {
        LOGI("settings: no stored configuration at %s, using defaults", path.c_str());
        deviceUuid = makeUuid();
        dirty_ = true;
        return;
    }

    const Json root = Json::parse(text);
    if (!root.isObject()) {
        LOGW("settings: malformed configuration, using defaults");
        deviceUuid = makeUuid();
        dirty_ = true;
        return;
    }

    renderWidth = static_cast<int>(root.num("renderWidth", renderWidth));
    renderHeight = static_cast<int>(root.num("renderHeight", renderHeight));
    accentColor = static_cast<uint32_t>(root.num("accentColor", accentColor));
    trueBlack = root["trueBlack"].asBool(trueBlack);
    animations = root["animations"].asBool(animations);
    showClock = root["showClock"].asBool(showClock);
    showFps = root["showFps"].asBool(showFps);
    fontScalePercent = static_cast<int>(root.num("fontScalePercent", fontScalePercent));
    aspectMode = static_cast<AspectMode>(root.num("aspectMode", static_cast<int64_t>(aspectMode)));
    volumePercent = static_cast<int>(root.num("volumePercent", volumePercent));
    resumePlayback = root["resumePlayback"].asBool(resumePlayback);
    autoplayNext = root["autoplayNext"].asBool(autoplayNext);
    seekStepSeconds = static_cast<int>(root.num("seekStepSeconds", seekStepSeconds));
    osdTimeoutSeconds = static_cast<int>(root.num("osdTimeoutSeconds", osdTimeoutSeconds));
    subtitlesEnabled = root["subtitlesEnabled"].asBool(subtitlesEnabled);
    bufferSizeMb = static_cast<int>(root.num("bufferSizeMb", bufferSizeMb));
    rendererEnabled = root["rendererEnabled"].asBool(rendererEnabled);
    rendererName = root.str("rendererName", rendererName);
    rendererPort = static_cast<int>(root.num("rendererPort", rendererPort));
    rendererAutoPlay = root["rendererAutoPlay"].asBool(rendererAutoPlay);
    epgTimeOffset = root.str("epgTimeOffset", epgTimeOffset);
    activeProfile = static_cast<int>(root.num("activeProfile", activeProfile));
    usbRoot = root.str("usbRoot", usbRoot);
    deviceUuid = root.str("deviceUuid", "");
    if (deviceUuid.empty()) {
        deviceUuid = makeUuid();
        dirty_ = true;
    }

    profiles.clear();
    for (const Json& item : root["profiles"].items()) {
        XtreamProfile profile;
        profile.name = item.str("name");
        profile.server = item.str("server");
        profile.username = item.str("username");
        profile.password = item.str("password");
        if (!profile.server.empty()) profiles.push_back(profile);
    }

    playlists.clear();
    for (const Json& item : root["playlists"].items()) {
        PlaylistProfile playlist;
        playlist.name = item.str("name");
        playlist.url = item.str("url");
        if (!playlist.url.empty()) playlists.push_back(playlist);
    }

    favorites.clear();
    for (const Json& item : root["favorites"].items()) {
        FavoriteEntry entry;
        entry.id = item.str("id");
        entry.title = item.str("title");
        entry.url = item.str("url");
        entry.logo = item.str("logo");
        entry.source = item.str("source");
        if (!entry.id.empty()) favorites.push_back(entry);
    }

    history.clear();
    for (const Json& item : root["history"].items()) {
        HistoryEntry entry;
        entry.id = item.str("id");
        entry.title = item.str("title");
        entry.url = item.str("url");
        entry.source = item.str("source");
        entry.positionMs = item.num("positionMs");
        entry.durationMs = item.num("durationMs");
        entry.timestamp = item.num("timestamp");
        if (!entry.id.empty()) history.push_back(entry);
    }

    if (activeProfile >= static_cast<int>(profiles.size())) activeProfile = profiles.empty() ? -1 : 0;
    LOGI("settings: loaded %zu profile(s), %zu playlist(s), %zu favorite(s)", profiles.size(),
         playlists.size(), favorites.size());
}

void Settings::save() {
    std::lock_guard<std::mutex> lock(mutex_);
    Json root = Json::makeObject();
    const auto setNum = [&root](const char* key, double value) {
        Json v;
        v.setNumber(value);
        root.set(key, v);
    };
    const auto setStr = [&root](const char* key, const std::string& value) {
        Json v;
        v.setString(value);
        root.set(key, v);
    };
    const auto setBool = [&root](const char* key, bool value) {
        Json v;
        v.setBool(value);
        root.set(key, v);
    };

    setNum("renderWidth", renderWidth);
    setNum("renderHeight", renderHeight);
    setNum("accentColor", accentColor);
    setBool("trueBlack", trueBlack);
    setBool("animations", animations);
    setBool("showClock", showClock);
    setBool("showFps", showFps);
    setNum("fontScalePercent", fontScalePercent);
    setNum("aspectMode", static_cast<double>(aspectMode));
    setNum("volumePercent", volumePercent);
    setBool("resumePlayback", resumePlayback);
    setBool("autoplayNext", autoplayNext);
    setNum("seekStepSeconds", seekStepSeconds);
    setNum("osdTimeoutSeconds", osdTimeoutSeconds);
    setBool("subtitlesEnabled", subtitlesEnabled);
    setNum("bufferSizeMb", bufferSizeMb);
    setBool("rendererEnabled", rendererEnabled);
    setStr("rendererName", rendererName);
    setNum("rendererPort", rendererPort);
    setBool("rendererAutoPlay", rendererAutoPlay);
    setStr("epgTimeOffset", epgTimeOffset);
    setNum("activeProfile", activeProfile);
    setStr("usbRoot", usbRoot);
    setStr("deviceUuid", deviceUuid);

    Json profileArray = Json::makeArray();
    for (const XtreamProfile& profile : profiles) {
        Json item = Json::makeObject();
        Json v;
        v.setString(profile.name);
        item.set("name", v);
        v.setString(profile.server);
        item.set("server", v);
        v.setString(profile.username);
        item.set("username", v);
        v.setString(profile.password);
        item.set("password", v);
        profileArray.push(item);
    }
    root.set("profiles", profileArray);

    Json playlistArray = Json::makeArray();
    for (const PlaylistProfile& playlist : playlists) {
        Json item = Json::makeObject();
        Json v;
        v.setString(playlist.name);
        item.set("name", v);
        v.setString(playlist.url);
        item.set("url", v);
        playlistArray.push(item);
    }
    root.set("playlists", playlistArray);

    Json favoriteArray = Json::makeArray();
    for (const FavoriteEntry& entry : favorites) {
        Json item = Json::makeObject();
        Json v;
        v.setString(entry.id);
        item.set("id", v);
        v.setString(entry.title);
        item.set("title", v);
        v.setString(entry.url);
        item.set("url", v);
        v.setString(entry.logo);
        item.set("logo", v);
        v.setString(entry.source);
        item.set("source", v);
        favoriteArray.push(item);
    }
    root.set("favorites", favoriteArray);

    Json historyArray = Json::makeArray();
    for (const HistoryEntry& entry : history) {
        Json item = Json::makeObject();
        Json v;
        v.setString(entry.id);
        item.set("id", v);
        v.setString(entry.title);
        item.set("title", v);
        v.setString(entry.url);
        item.set("url", v);
        v.setString(entry.source);
        item.set("source", v);
        v.setNumber(static_cast<double>(entry.positionMs));
        item.set("positionMs", v);
        v.setNumber(static_cast<double>(entry.durationMs));
        item.set("durationMs", v);
        v.setNumber(static_cast<double>(entry.timestamp));
        item.set("timestamp", v);
        historyArray.push(item);
    }
    root.set("history", historyArray);

    const std::string dir = dataDirectory();
    makeDirectories(dir);
    if (!writeFileAtomic(dir + "/settings.json", root.dump())) {
        LOGE("settings: failed to write %s/settings.json", dir.c_str());
        return;
    }
    dirty_ = false;
}

const XtreamProfile* Settings::activeXtream() const {
    if (activeProfile < 0 || activeProfile >= static_cast<int>(profiles.size())) return nullptr;
    return &profiles[static_cast<size_t>(activeProfile)];
}

bool Settings::isFavorite(const std::string& id) const {
    return std::any_of(favorites.begin(), favorites.end(),
                       [&id](const FavoriteEntry& entry) { return entry.id == id; });
}

void Settings::toggleFavorite(const FavoriteEntry& entry) {
    const auto it = std::find_if(favorites.begin(), favorites.end(),
                                 [&entry](const FavoriteEntry& e) { return e.id == entry.id; });
    if (it != favorites.end()) {
        favorites.erase(it);
    } else {
        favorites.push_back(entry);
    }
    dirty_ = true;
}

void Settings::recordHistory(const HistoryEntry& entry) {
    HistoryEntry updated = entry;
    updated.timestamp = static_cast<int64_t>(time(nullptr));
    const auto it = std::find_if(history.begin(), history.end(),
                                 [&entry](const HistoryEntry& e) { return e.id == entry.id; });
    if (it != history.end()) history.erase(it);
    history.insert(history.begin(), updated);
    if (history.size() > kMaxHistory) history.resize(kMaxHistory);
    dirty_ = true;
}

const HistoryEntry* Settings::findHistory(const std::string& id) const {
    const auto it = std::find_if(history.begin(), history.end(),
                                 [&id](const HistoryEntry& e) { return e.id == id; });
    return it == history.end() ? nullptr : &*it;
}

}  // namespace core
