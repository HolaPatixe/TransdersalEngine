#include "ScriptLogger.h"

#include <sstream>

namespace Transdersal::Scripting::Diagnostics {

std::string ScriptLogger::FormatLocation(const std::string& file, int line, int column) {
    std::ostringstream oss;
    oss << file << ":" << line << ":" << column << ": ";
    return oss.str();
}

void ScriptLogger::LogError(const std::string& scriptFile, int line, int column,
    const std::string& message) {
    Core::Log::Error("TSL", FormatLocation(scriptFile, line, column) + message);
}

void ScriptLogger::LogWarning(const std::string& scriptFile, int line, int column,
    const std::string& message) {
    Core::Log::Warning("TSL", FormatLocation(scriptFile, line, column) + message);
}

void ScriptLogger::LogInfo(const std::string& scriptFile, int line, int column,
    const std::string& message) {
    Core::Log::Info("TSL", FormatLocation(scriptFile, line, column) + message);
}

void ScriptLogger::LogLuaError(const std::string& scriptFile, const std::string& luaError) {
    Core::Log::Error("TSL", scriptFile + ": " + luaError);
}

} // namespace Transdersal::Scripting::Diagnostics
