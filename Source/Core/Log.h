#pragma once

#include "ModuleApi.h"
#include <cstdint>
#include <string>
#include <vector>

namespace Transdersal::Core {
enum class LogLevel : std::uint8_t {
    Info,
    Warning,
    Error
};

struct LogEntry {
    LogLevel level = LogLevel::Info;
    std::string category;
    std::string message;
};

class TD_CORE_API Log {
public:
    static void Write(LogLevel level, const std::string& category, const std::string& message);
    static void Info(const std::string& category, const std::string& message);
    static void Warning(const std::string& category, const std::string& message);
    static void Error(const std::string& category, const std::string& message);
    static std::vector<LogEntry> Entries();
    static void Clear();
};
}
