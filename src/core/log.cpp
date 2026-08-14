#include "core/log.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <deque>
#include <mutex>

namespace core {
namespace {

std::mutex g_mutex;
std::deque<std::string> g_ring;
FILE* g_file = nullptr;
constexpr size_t kRingCapacity = 256;

const char* levelName(LogLevel level) {
    switch (level) {
        case LogLevel::Debug: return "DBG";
        case LogLevel::Info: return "INF";
        case LogLevel::Warn: return "WRN";
        case LogLevel::Error: return "ERR";
    }
    return "???";
}

}  // namespace

void logInit(const std::string& filePath) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file != nullptr) {
        fclose(g_file);
    }
    g_file = fopen(filePath.c_str(), "w");
}

void logWrite(LogLevel level, const char* fmt, ...) {
    char body[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(body, sizeof(body), fmt, args);
    va_end(args);

    char line[1152];
    snprintf(line, sizeof(line), "[%s] %s", levelName(level), body);

    std::lock_guard<std::mutex> lock(g_mutex);
    printf("%s\n", line);
    if (g_file != nullptr) {
        fprintf(g_file, "%s\n", line);
        fflush(g_file);
    }
    g_ring.emplace_back(line);
    while (g_ring.size() > kRingCapacity) {
        g_ring.pop_front();
    }
}

std::vector<std::string> logTail(size_t count) {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<std::string> out;
    const size_t start = g_ring.size() > count ? g_ring.size() - count : 0;
    for (size_t i = start; i < g_ring.size(); ++i) {
        out.push_back(g_ring[i]);
    }
    return out;
}

}  // namespace core
