#pragma once

#include <lua.hpp>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace Transdersal::Scripting::Lua {

class LuaRuntime {
public:
    LuaRuntime();
    ~LuaRuntime();

    LuaRuntime(const LuaRuntime&) = delete;
    LuaRuntime& operator=(const LuaRuntime&) = delete;

    bool Initialize(std::string* error = nullptr);
    void Shutdown() noexcept;

    bool IsInitialized() const noexcept { return luaState_ != nullptr; }

    lua_State* State() const noexcept { return luaState_; }

    bool RunString(const std::string& code, const std::string& chunkName,
        std::string* error = nullptr);

    bool CallFunction(const std::string& funcName, std::string* error = nullptr);

    bool GetGlobalString(const std::string& name, std::string* out) const noexcept;
    bool SetGlobalString(const std::string& name, const std::string& value) noexcept;

    bool CreateEnvironment(const std::string& envName) noexcept;
    bool SetEnvironment(const std::string& envName) noexcept;

    std::string FormatError(int luaResult, const std::string& chunkName) const noexcept;

private:
    lua_State* luaState_ = nullptr;
    std::string currentEnv_;
    std::unordered_map<std::string, int> envRefs_;
};

} // namespace Transdersal::Scripting::Lua
