#include "core/util.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>

namespace core {
namespace {

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

const char* const kVideoExtensions[] = {"mp4", "mkv", "avi", "mov", "m4v", "ts",  "m2ts", "mts",
                                        "wmv", "flv", "webm", "mpg", "mpeg", "3gp", "m3u8", "vob"};
const char* const kAudioExtensions[] = {"mp3", "aac", "m4a", "flac", "wav", "ogg", "opus", "wma"};
const char* const kImageExtensions[] = {"png", "jpg", "jpeg", "bmp", "gif", "tga"};

bool extensionInList(const std::string& path, const char* const* list, size_t count) {
    const std::string ext = toLower(fileExtension(path));
    for (size_t i = 0; i < count; ++i) {
        if (ext == list[i]) return true;
    }
    return false;
}

}  // namespace

bool parseUrl(const std::string& url, Url* out) {
    const size_t schemeEnd = url.find("://");
    if (schemeEnd == std::string::npos) return false;
    out->scheme = toLower(url.substr(0, schemeEnd));
    size_t hostStart = schemeEnd + 3;
    size_t hostEnd = url.find_first_of("/?#", hostStart);
    std::string authority = url.substr(hostStart, hostEnd == std::string::npos ? std::string::npos
                                                                              : hostEnd - hostStart);
    // Strip any userinfo component.
    const size_t at = authority.rfind('@');
    if (at != std::string::npos) authority = authority.substr(at + 1);

    out->port = out->scheme == "https" ? 443 : 80;
    if (!authority.empty() && authority[0] == '[') {  // IPv6 literal
        const size_t close = authority.find(']');
        out->host = close == std::string::npos ? authority : authority.substr(1, close - 1);
        if (close != std::string::npos && close + 1 < authority.size() && authority[close + 1] == ':') {
            out->port = atoi(authority.c_str() + close + 2);
        }
    } else {
        const size_t colon = authority.rfind(':');
        if (colon != std::string::npos) {
            out->host = authority.substr(0, colon);
            out->port = atoi(authority.c_str() + colon + 1);
        } else {
            out->host = authority;
        }
    }
    out->path = hostEnd == std::string::npos ? "/" : url.substr(hostEnd);
    if (out->path.empty() || out->path[0] != '/') out->path = "/" + out->path;
    return !out->host.empty() && out->port > 0;
}

std::string urlEncode(const std::string& in) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    out.reserve(in.size() * 3);
    for (unsigned char c : in) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[c >> 4]);
            out.push_back(kHex[c & 0xF]);
        }
    }
    return out;
}

std::string urlDecode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '%' && i + 2 < in.size()) {
            const int hi = hexValue(in[i + 1]);
            const int lo = hexValue(in[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        if (in[i] == '+') {
            out.push_back(' ');
            continue;
        }
        out.push_back(in[i]);
    }
    return out;
}

std::string urlResolve(const std::string& base, const std::string& relative) {
    if (relative.find("://") != std::string::npos) return relative;
    Url url;
    if (!parseUrl(base, &url)) return relative;
    char origin[512];
    snprintf(origin, sizeof(origin), "%s://%s:%d", url.scheme.c_str(), url.host.c_str(), url.port);
    if (!relative.empty() && relative[0] == '/') return std::string(origin) + relative;
    const size_t slash = url.path.rfind('/');
    const std::string dir = slash == std::string::npos ? "/" : url.path.substr(0, slash + 1);
    return std::string(origin) + dir + relative;
}

std::string trim(const std::string& in) {
    size_t start = 0;
    size_t end = in.size();
    while (start < end && isspace(static_cast<unsigned char>(in[start]))) ++start;
    while (end > start && isspace(static_cast<unsigned char>(in[end - 1]))) --end;
    return in.substr(start, end - start);
}

std::string toLower(const std::string& in) {
    std::string out = in;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(tolower(c)); });
    return out;
}

bool startsWith(const std::string& in, const std::string& prefix) {
    return in.size() >= prefix.size() && in.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string& in, const std::string& suffix) {
    return in.size() >= suffix.size() &&
           in.compare(in.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool containsNoCase(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    return toLower(haystack).find(toLower(needle)) != std::string::npos;
}

std::vector<std::string> split(const std::string& in, char sep) {
    std::vector<std::string> out;
    std::string current;
    for (char c : in) {
        if (c == sep) {
            out.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    out.push_back(current);
    return out;
}

std::string join(const std::vector<std::string>& parts, const std::string& sep) {
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i != 0) out += sep;
        out += parts[i];
    }
    return out;
}

std::string replaceAll(std::string in, const std::string& from, const std::string& to) {
    if (from.empty()) return in;
    size_t pos = 0;
    while ((pos = in.find(from, pos)) != std::string::npos) {
        in.replace(pos, from.size(), to);
        pos += to.size();
    }
    return in;
}

std::vector<uint32_t> utf8Decode(const std::string& in) {
    std::vector<uint32_t> out;
    size_t i = 0;
    while (i < in.size()) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        uint32_t cp = 0;
        size_t extra = 0;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            extra = 3;
        } else {
            out.push_back(0xFFFD);
            ++i;
            continue;
        }
        if (i + extra >= in.size()) {
            out.push_back(0xFFFD);
            break;
        }
        bool valid = true;
        for (size_t k = 1; k <= extra; ++k) {
            const unsigned char cc = static_cast<unsigned char>(in[i + k]);
            if ((cc & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            cp = (cp << 6) | (cc & 0x3F);
        }
        out.push_back(valid ? cp : 0xFFFD);
        i += extra + 1;
    }
    return out;
}

std::string utf8Encode(const std::vector<uint32_t>& codepoints) {
    std::string out;
    for (uint32_t cp : codepoints) {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

std::string ellipsize(const std::string& in, size_t maxChars) {
    std::vector<uint32_t> cps = utf8Decode(in);
    if (cps.size() <= maxChars) return in;
    if (maxChars <= 1) return "…";
    cps.resize(maxChars - 1);
    return utf8Encode(cps) + "…";
}

std::string decodeEntities(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] != '&') {
            out.push_back(in[i]);
            continue;
        }
        const size_t semi = in.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 10) {
            out.push_back(in[i]);
            continue;
        }
        const std::string name = in.substr(i + 1, semi - i - 1);
        if (name == "amp") {
            out.push_back('&');
        } else if (name == "lt") {
            out.push_back('<');
        } else if (name == "gt") {
            out.push_back('>');
        } else if (name == "quot") {
            out.push_back('"');
        } else if (name == "apos") {
            out.push_back('\'');
        } else if (name == "nbsp") {
            out.push_back(' ');
        } else if (name.size() > 1 && name[0] == '#') {
            const long cp = name[1] == 'x' || name[1] == 'X' ? strtol(name.c_str() + 2, nullptr, 16)
                                                             : strtol(name.c_str() + 1, nullptr, 10);
            if (cp <= 0) {
                out.push_back(in[i]);
                continue;
            }
            out += utf8Encode({static_cast<uint32_t>(cp)});
        } else {
            out.push_back(in[i]);
            continue;
        }
        i = semi;
    }
    return out;
}

std::string xmlEscape(const std::string& in) {
    std::string out;
    for (char c : in) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default: out.push_back(c);
        }
    }
    return out;
}

std::string formatDuration(int64_t seconds) {
    if (seconds < 0) seconds = 0;
    const int64_t hours = seconds / 3600;
    const int64_t minutes = (seconds / 60) % 60;
    const int64_t secs = seconds % 60;
    char buf[32];
    if (hours > 0) {
        snprintf(buf, sizeof(buf), "%lld:%02lld:%02lld", static_cast<long long>(hours),
                 static_cast<long long>(minutes), static_cast<long long>(secs));
    } else {
        snprintf(buf, sizeof(buf), "%lld:%02lld", static_cast<long long>(minutes),
                 static_cast<long long>(secs));
    }
    return buf;
}

std::string formatBytes(uint64_t bytes) {
    static const char* kUnits[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    size_t unit = 0;
    while (value >= 1024.0 && unit + 1 < sizeof(kUnits) / sizeof(kUnits[0])) {
        value /= 1024.0;
        ++unit;
    }
    char buf[32];
    snprintf(buf, sizeof(buf), unit == 0 ? "%.0f %s" : "%.1f %s", value, kUnits[unit]);
    return buf;
}

std::string formatClock(int64_t unixSeconds) {
    const time_t t = static_cast<time_t>(unixSeconds);
    struct tm tmv {};
    localtime_r(&t, &tmv);
    char buf[32];
    strftime(buf, sizeof(buf), "%H:%M", &tmv);
    return buf;
}

std::string fileExtension(const std::string& path) {
    const size_t dot = path.rfind('.');
    const size_t slash = path.find_last_of("/\\");
    if (dot == std::string::npos) return "";
    if (slash != std::string::npos && dot < slash) return "";
    std::string ext = path.substr(dot + 1);
    const size_t query = ext.find_first_of("?#");
    if (query != std::string::npos) ext = ext.substr(0, query);
    return ext;
}

std::string fileName(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string parentPath(const std::string& path) {
    std::string trimmed = path;
    while (trimmed.size() > 1 && trimmed.back() == '/') trimmed.pop_back();
    const size_t slash = trimmed.find_last_of('/');
    if (slash == std::string::npos) return "/";
    if (slash == 0) return "/";
    return trimmed.substr(0, slash);
}

bool isVideoFile(const std::string& path) {
    return extensionInList(path, kVideoExtensions,
                           sizeof(kVideoExtensions) / sizeof(kVideoExtensions[0]));
}

bool isAudioFile(const std::string& path) {
    return extensionInList(path, kAudioExtensions,
                           sizeof(kAudioExtensions) / sizeof(kAudioExtensions[0]));
}

bool isImageFile(const std::string& path) {
    return extensionInList(path, kImageExtensions,
                           sizeof(kImageExtensions) / sizeof(kImageExtensions[0]));
}

bool isPlayableFile(const std::string& path) { return isVideoFile(path) || isAudioFile(path); }

bool fileExists(const std::string& path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool directoryExists(const std::string& path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool makeDirectories(const std::string& path) {
    std::string current;
    for (size_t i = 0; i < path.size(); ++i) {
        current.push_back(path[i]);
        if (path[i] == '/' || i + 1 == path.size()) {
            if (current == "/" || current.empty()) continue;
            std::string dir = current;
            while (dir.size() > 1 && dir.back() == '/') dir.pop_back();
            if (!directoryExists(dir) && mkdir(dir.c_str(), 0777) != 0 && !directoryExists(dir)) {
                return false;
            }
        }
    }
    return directoryExists(path) || directoryExists(path.substr(0, path.size() - 1));
}

bool readFile(const std::string& path, std::string* out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (f == nullptr) return false;
    out->clear();
    char buf[8192];
    size_t got = 0;
    while ((got = fread(buf, 1, sizeof(buf), f)) > 0) out->append(buf, got);
    fclose(f);
    return true;
}

bool writeFileAtomic(const std::string& path, const std::string& data) {
    const std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (f == nullptr) return false;
    const bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    if (!ok) {
        unlink(tmp.c_str());
        return false;
    }
    unlink(path.c_str());
    if (rename(tmp.c_str(), path.c_str()) != 0) {
        unlink(tmp.c_str());
        return false;
    }
    return true;
}

bool listDirectory(const std::string& path, std::vector<DirEntry>* out) {
    if (out == nullptr) return false;
    out->clear();

    DIR* dir = opendir(path.c_str());
    if (dir == nullptr) return false;

    while (const struct dirent* entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.') continue;

        DirEntry item;
        item.name = name;
        const std::string full = path + (endsWith(path, "/") ? "" : "/") + name;
        struct stat info {};
        if (stat(full.c_str(), &info) == 0) {
            item.isDirectory = S_ISDIR(info.st_mode);
            item.size = static_cast<int64_t>(info.st_size);
        } else {
            item.isDirectory = entry->d_type == DT_DIR;
        }
        out->push_back(item);
    }
    closedir(dir);

    std::sort(out->begin(), out->end(), [](const DirEntry& a, const DirEntry& b) {
        if (a.isDirectory != b.isDirectory) return a.isDirectory;
        return toLower(a.name) < toLower(b.name);
    });
    return true;
}

uint64_t monotonicMs() {
    struct timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000ULL + static_cast<uint64_t>(ts.tv_nsec) / 1000000ULL;
}

std::string randomHex(size_t bytes) {
    static const char* kHex = "0123456789abcdef";
    static std::mt19937_64 rng(monotonicMs() ^ static_cast<uint64_t>(getpid()));
    std::string out;
    for (size_t i = 0; i < bytes; ++i) {
        const unsigned value = static_cast<unsigned>(rng() & 0xFF);
        out.push_back(kHex[value >> 4]);
        out.push_back(kHex[value & 0xF]);
    }
    return out;
}

std::string makeUuid() {
    const std::string hex = randomHex(16);
    return hex.substr(0, 8) + "-" + hex.substr(8, 4) + "-" + hex.substr(12, 4) + "-" +
           hex.substr(16, 4) + "-" + hex.substr(20, 12);
}

}  // namespace core
