#include "iptv/m3u.h"

#include <algorithm>
#include <cstdlib>
#include <map>

#include "core/util.h"

namespace iptv {
namespace {

std::string attributeValue(const std::string& line, const std::string& key) {
    const std::string needle = key + "=\"";
    size_t start = line.find(needle);
    if (start == std::string::npos) {
        // Some providers omit the quotes: tvg-id=abc,Channel name
        const std::string bare = key + "=";
        start = line.find(bare);
        if (start == std::string::npos) return std::string();
        start += bare.size();
        const size_t end = line.find_first_of(" ,", start);
        return line.substr(start, end == std::string::npos ? std::string::npos : end - start);
    }
    start += needle.size();
    const size_t end = line.find('"', start);
    if (end == std::string::npos) return std::string();
    return line.substr(start, end - start);
}

std::string displayName(const std::string& line) {
    const size_t comma = line.rfind(',');
    return comma == std::string::npos ? std::string() : core::trim(line.substr(comma + 1));
}

}  // namespace

bool parseM3u(const std::string& text, std::vector<Channel>* channels,
              std::vector<Category>* categories) {
    if (channels == nullptr || categories == nullptr) return false;
    channels->clear();
    categories->clear();

    std::map<std::string, std::string> groupIds;  // group title -> category id
    Channel pending;
    bool havePending = false;
    int number = 0;

    for (const std::string& rawLine : core::split(text, '\n')) {
        const std::string line = core::trim(rawLine);
        if (line.empty()) continue;

        if (core::startsWith(line, "#EXTINF")) {
            pending = Channel();
            pending.name = core::decodeEntities(displayName(line));
            pending.logo = attributeValue(line, "tvg-logo");
            pending.epgChannelId = attributeValue(line, "tvg-id");
            const std::string tvgName = attributeValue(line, "tvg-name");
            if (pending.name.empty()) pending.name = core::decodeEntities(tvgName);

            std::string group = attributeValue(line, "group-title");
            if (group.empty()) group = "Uncategorised";
            const auto it = groupIds.find(group);
            if (it == groupIds.end()) {
                const std::string id = std::to_string(groupIds.size() + 1);
                groupIds[group] = id;
                categories->push_back({id, core::decodeEntities(group)});
                pending.categoryId = id;
            } else {
                pending.categoryId = it->second;
            }
            havePending = true;
            continue;
        }

        if (line[0] == '#') continue;  // other directives (#EXTGRP, #KODIPROP, ...)
        if (!havePending) {
            pending = Channel();
            pending.name = core::fileName(line);
            pending.categoryId = "1";
            if (categories->empty()) categories->push_back({"1", "Uncategorised"});
        }

        pending.directUrl = line;
        pending.id = line;
        pending.number = ++number;
        pending.isVod = !core::containsNoCase(line, ".m3u8") && !core::containsNoCase(line, "/live/");
        channels->push_back(pending);
        havePending = false;
    }

    return !channels->empty();
}

std::vector<std::string> parseHlsVariants(const std::string& text, const std::string& baseUrl) {
    struct Variant {
        int64_t bandwidth = 0;
        std::string url;
    };
    std::vector<Variant> variants;

    int64_t pendingBandwidth = 0;
    bool expectUrl = false;
    for (const std::string& rawLine : core::split(text, '\n')) {
        const std::string line = core::trim(rawLine);
        if (line.empty()) continue;
        if (core::startsWith(line, "#EXT-X-STREAM-INF")) {
            pendingBandwidth = atoll(attributeValue(line + ",", "BANDWIDTH").c_str());
            if (pendingBandwidth == 0) {
                const size_t pos = line.find("BANDWIDTH=");
                if (pos != std::string::npos) pendingBandwidth = atoll(line.c_str() + pos + 10);
            }
            expectUrl = true;
            continue;
        }
        if (line[0] == '#' || !expectUrl) continue;
        variants.push_back({pendingBandwidth, core::urlResolve(baseUrl, line)});
        expectUrl = false;
    }

    std::stable_sort(variants.begin(), variants.end(),
                     [](const Variant& a, const Variant& b) { return a.bandwidth > b.bandwidth; });

    std::vector<std::string> urls;
    urls.reserve(variants.size());
    for (const Variant& variant : variants) urls.push_back(variant.url);
    return urls;
}

}  // namespace iptv
