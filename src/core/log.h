#pragma once

#include <string>
#include <vector>

namespace core {

enum class LogLevel { Debug, Info, Warn, Error };

void logInit(const std::string& filePath);
void logWrite(LogLevel level, const char* fmt, ...);
std::vector<std::string> logTail(size_t count);

}  // namespace core

#define LOGD(...) core::logWrite(core::LogLevel::Debug, __VA_ARGS__)
#define LOGI(...) core::logWrite(core::LogLevel::Info, __VA_ARGS__)
#define LOGW(...) core::logWrite(core::LogLevel::Warn, __VA_ARGS__)
#define LOGE(...) core::logWrite(core::LogLevel::Error, __VA_ARGS__)
