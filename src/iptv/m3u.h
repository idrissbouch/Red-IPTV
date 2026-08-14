#pragma once

#include <string>
#include <vector>

#include "iptv/xtream.h"

namespace iptv {

// Parses an extended M3U playlist (#EXTINF with tvg-* attributes) into channels.
// Group titles are returned through `categories`, and each channel's categoryId
// references the group it belongs to.
bool parseM3u(const std::string& text, std::vector<Channel>* channels,
              std::vector<Category>* categories);

// Extracts the variant playlist entries of an HLS master playlist. Returns the
// absolute URLs of each variant, highest bandwidth first.
std::vector<std::string> parseHlsVariants(const std::string& text, const std::string& baseUrl);

}  // namespace iptv
