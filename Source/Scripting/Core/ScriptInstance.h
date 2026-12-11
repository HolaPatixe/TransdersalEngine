#pragma once

#include "../../Core/Types.h"
#include <lua.hpp>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace Transdersal::Scripting {

struct ScriptProperty {
    std::string name;
    std::string type;
    std::string defaultValue;
    std::string currentValue;
    bool isPublic = false;
    bool isPrivate = false;
    bool isExposed = false;
    std::string owningClass;
    std::string owningScript;
};

class ScriptInstance {
public:
    ScriptInstance() = default;
    ~ScriptInstance() = default;

    ScriptInstance(const ScriptInstance&) = delete;
    ScriptInstance& operator=(const ScriptInstance&) = delete;

    std::filesystem::path scriptPath;
    std::string className;
    bool isActive = false;
    bool isInitialized = false;
    bool isDestroyed = false;

    int luaEnvRef = LUA_NOREF;

    std::unordered_map<std::string, ScriptProperty> properties;
    std::unordered_map<std::string, int> eventHandlerRefs;
    std::unordered_map<std::string, bool> inputListeners;

    int tickCallbackRef = LUA_NOREF;

    std::string lastError;
    bool hasError = false;
};

} // namespace Transdersal::Scripting
