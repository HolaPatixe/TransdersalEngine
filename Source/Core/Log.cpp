#include "Log.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <deque>
#include <memory>
#include <mutex>
#include <utility>
#include <spdlog/logger.h>
#ifdef _WIN32
#include <spdlog/sinks/msvc_sink.h>
#else
#include <spdlog/sinks/null_sink.h>
#endif

namespace Transdersal::Core {
namespace {
constexpr std::size_t kMaxEntries = 512;
std::mutex& LogMutex() {
    static std::mutex mutex;
    return mutex;
}
std::deque<LogEntry>& LogBuffer() {
    static std::deque<LogEntry> buffer;
    return buffer;
}
spdlog::level::level_enum ToSpdlogLevel(LogLevel level) {
    switch (level) {
    case LogLevel::Info: return spdlog::level::info;
    case LogLevel::Warning: return spdlog::level::warn;
    case LogLevel::Error: return spdlog::level::err;
    }
    return spdlog::level::info;
}
spdlog::logger& EngineLogger() {
    static std::shared_ptr<spdlog::logger> logger = [] {
#ifdef _WIN32
        auto sink = std::make_shared<spdlog::sinks::msvc_sink_mt>();
#else
        auto sink = std::make_shared<spdlog::sinks::null_sink_mt>();
#endif
        auto result = std::make_shared<spdlog::logger>("Transdersal", std::move(sink));
        result->set_level(spdlog::level::info);
        result->set_pattern("%v");
        return result;
    }();
    return *logger;
}
}

void Log::Write(LogLevel level, const std::string& category, const std::string& message) {
    {
        std::lock_guard<std::mutex> lock(LogMutex());
        auto& buffer = LogBuffer();
        if (buffer.size() >= kMaxEntries) buffer.pop_front();
        buffer.push_back({level, category, message});
    }
#ifdef _WIN32
    EngineLogger().log(ToSpdlogLevel(level), "[{}][{}] {}", category, level == LogLevel::Warning ? "WARN" :
        level == LogLevel::Error ? "ERROR" : "INFO", message);
#else
    EngineLogger().log(ToSpdlogLevel(level), "[{}] {}", category, message);
#endif
}

void Log::Info(const std::string& category, const std::string& message) {
    Write(LogLevel::Info, category, message);
}

void Log::Warning(const std::string& category, const std::string& message) {
    Write(LogLevel::Warning, category, message);
}

void Log::Error(const std::string& category, const std::string& message) {
    Write(LogLevel::Error, category, message);
}

std::vector<LogEntry> Log::Entries() {
    std::lock_guard<std::mutex> lock(LogMutex());
    const auto& buffer = LogBuffer();
    return std::vector<LogEntry>(buffer.begin(), buffer.end());
}

void Log::Clear() {
    std::lock_guard<std::mutex> lock(LogMutex());
    LogBuffer().clear();
}
}
