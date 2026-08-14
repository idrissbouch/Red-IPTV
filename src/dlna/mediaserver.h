#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dlna {

struct MediaServer {
    std::string uuid;
    std::string friendlyName;
    std::string manufacturer;
    std::string modelName;
    std::string location;       // device description URL
    std::string controlUrl;     // absolute ContentDirectory control URL
    std::string address;
};

struct DidlItem {
    std::string id;
    std::string parentId;
    std::string title;
    std::string url;
    std::string thumbnail;
    std::string mimeType;
    std::string upnpClass;
    std::string duration;
    int64_t size = 0;
    int childCount = 0;
    bool isContainer = false;

    bool isVideo() const { return upnpClass.find("videoItem") != std::string::npos; }
    bool isAudio() const { return upnpClass.find("audioItem") != std::string::npos; }
    bool isImage() const { return upnpClass.find("imageItem") != std::string::npos; }
};

// Discovers MediaServers on the LAN via SSDP and fetches their descriptions.
std::vector<MediaServer> discoverMediaServers(int timeoutMs = 3000);

// Fetches and parses a device description document.
bool describeMediaServer(const std::string& location, MediaServer* out);

// Issues ContentDirectory:1 Browse (BrowseDirectChildren) against `server`.
bool browseServer(const MediaServer& server, const std::string& objectId, int startIndex,
                  int requestedCount, std::vector<DidlItem>* items, int* totalMatches);

// Issues ContentDirectory:1 Search when the server advertises it; falls back to
// a recursive browse when the search action is unavailable.
bool searchServer(const MediaServer& server, const std::string& containerId,
                  const std::string& query, std::vector<DidlItem>* items);

// Parses a DIDL-Lite document (also used for cast metadata).
std::vector<DidlItem> parseDidl(const std::string& xml);

}  // namespace dlna
