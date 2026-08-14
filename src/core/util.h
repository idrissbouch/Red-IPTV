#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace core {

struct Url {
    std::string scheme;
    std::string host;
    int port = 0;
    std::string path;  // includes query string
};

bool parseUrl(const std::string& url, Url* out);
std::string urlEncode(const std::string& in);
std::string urlDecode(const std::string& in);
std::string urlResolve(const std::string& base, const std::string& relative);

std::string trim(const std::string& in);
std::string toLower(const std::string& in);
bool startsWith(const std::string& in, const std::string& prefix);
bool endsWith(const std::string& in, const std::string& suffix);
bool containsNoCase(const std::string& haystack, const std::string& needle);
std::vector<std::string> split(const std::string& in, char sep);
std::string join(const std::vector<std::string>& parts, const std::string& sep);
std::string replaceAll(std::string in, const std::string& from, const std::string& to);

// Truncates a UTF-8 string to at most `maxChars` codepoints, appending an
// ellipsis when characters were dropped.
std::string ellipsize(const std::string& in, size_t maxChars);
// Decodes UTF-8 into codepoints, replacing malformed sequences with U+FFFD.
std::vector<uint32_t> utf8Decode(const std::string& in);
std::string utf8Encode(const std::vector<uint32_t>& codepoints);
// Decodes numeric and named XML/HTML entities (&amp; &#39; &#x27; ...).
std::string decodeEntities(const std::string& in);
std::string xmlEscape(const std::string& in);

std::string formatDuration(int64_t seconds);
std::string formatBytes(uint64_t bytes);
std::string formatClock(int64_t unixSeconds);

std::string fileExtension(const std::string& path);
std::string fileName(const std::string& path);
std::string parentPath(const std::string& path);
bool isVideoFile(const std::string& path);
bool isAudioFile(const std::string& path);
bool isImageFile(const std::string& path);
bool isPlayableFile(const std::string& path);

struct DirEntry {
    std::string name;
    bool isDirectory = false;
    int64_t size = 0;
};

// Lists `path`, skipping dot entries. Directories sort before files, both
// alphabetically.
bool listDirectory(const std::string& path, std::vector<DirEntry>* out);

bool fileExists(const std::string& path);
bool directoryExists(const std::string& path);
bool makeDirectories(const std::string& path);
bool readFile(const std::string& path, std::string* out);
bool writeFileAtomic(const std::string& path, const std::string& data);

uint64_t monotonicMs();
std::string randomHex(size_t bytes);
std::string makeUuid();

}  // namespace core
