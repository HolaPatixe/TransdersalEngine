#pragma once

#include "../../Core/Log.h"
#include <cstdint>
#include <string>

namespace Transdersal::Scripting::Diagnostics {

class ScriptLogger {
public:
    ScriptLogger() = default;
    ~ScriptLogger() = default;

    static void LogError(const std::string& scriptFile, int line, int column,
        const std::string& message);

    static void LogWarning(const std::string& scriptFile, int line, int column,
        const std::string& message);

    static void LogInfo(const std::string& scriptFile, int line, int column,
        const std::string& message);

    static void LogLuaError(const std::string& scriptFile, const std::string& luaError);

private:
    static std::string FormatLocation(const std::string& file, int line, int column);
};

} // namespace Transdersal::Scripting::Diagnostics
