#include "LuaRuntime.h"

#include <lauxlib.h>
#include <lualib.h>

#include <iostream>

namespace Transdersal::Scripting::Lua {

LuaRuntime::LuaRuntime() = default;

LuaRuntime::~LuaRuntime() {
    Shutdown();
}

bool LuaRuntime::Initialize(std::string* error) {
    if (luaState_) return true;

    luaState_ = luaL_newstate();
    if (!luaState_) {
        if (error) *error = "Failed to create Lua state";
        return false;
    }

    luaL_openlibs(luaState_);

    if (error) error->clear();
    return true;
}

void LuaRuntime::Shutdown() noexcept {
    if (luaState_) {
        lua_close(luaState_);
        luaState_ = nullptr;
    }
    currentEnv_.clear();
    envRefs_.clear();
}

bool LuaRuntime::RunString(const std::string& code, const std::string& chunkName,
    std::string* error) {
    if (!luaState_) {
        if (error) *error = "Lua runtime not initialized";
        return false;
    }

    int result = luaL_loadbuffer(luaState_, code.c_str(), code.size(), chunkName.c_str());
    if (result != LUA_OK) {
        if (error) *error = FormatError(result, chunkName);
        return false;
    }

    if (!currentEnv_.empty()) {
        auto it = envRefs_.find(currentEnv_);
        if (it != envRefs_.end()) {
            lua_rawgeti(luaState_, LUA_REGISTRYINDEX, it->second);
            lua_setglobal(luaState_, "_ENV");
        }
    }

    result = lua_pcall(luaState_, 0, LUA_MULTRET, 0);
    if (result != LUA_OK) {
        if (error) *error = FormatError(result, chunkName);
        return false;
    }

    if (error) error->clear();
    return true;
}

bool LuaRuntime::CallFunction(const std::string& funcName, std::string* error) {
    if (!luaState_) {
        if (error) *error = "Lua runtime not initialized";
        return false;
    }

    lua_getglobal(luaState_, funcName.c_str());
    if (lua_isnil(luaState_, -1)) {
        lua_pop(luaState_, 1);
        if (error) *error = "Function not found: " + funcName;
        return false;
    }

    int result = lua_pcall(luaState_, 0, 0, 0);
    if (result != LUA_OK) {
        if (error) *error = FormatError(result, funcName);
        return false;
    }

    if (error) error->clear();
    return true;
}

bool LuaRuntime::GetGlobalString(const std::string& name, std::string* out) const noexcept {
    if (!luaState_) return false;

    lua_getglobal(luaState_, name.c_str());
    if (lua_isstring(luaState_, -1)) {
        if (out) *out = lua_tostring(luaState_, -1);
        lua_pop(luaState_, 1);
        return true;
    }
    lua_pop(luaState_, 1);
    return false;
}

bool LuaRuntime::SetGlobalString(const std::string& name, const std::string& value) noexcept {
    if (!luaState_) return false;

    lua_pushstring(luaState_, value.c_str());
    lua_setglobal(luaState_, name.c_str());
    return true;
}

bool LuaRuntime::CreateEnvironment(const std::string& envName) noexcept {
    if (!luaState_) return false;

    lua_newtable(luaState_);
    int ref = luaL_ref(luaState_, LUA_REGISTRYINDEX);
    envRefs_[envName] = ref;
    return true;
}

bool LuaRuntime::SetEnvironment(const std::string& envName) noexcept {
    currentEnv_ = envName;
    return true;
}

std::string LuaRuntime::FormatError(int luaResult, const std::string& chunkName) const noexcept {
    std::string err;
    if (luaState_) {
        size_t len = 0;
        const char* msg = lua_tolstring(luaState_, -1, &len);
        if (msg) {
            err.assign(msg, len);
        }
        lua_pop(luaState_, 1);
    }
    if (err.empty()) err = "Lua error (code " + std::to_string(luaResult) + ")";
    return chunkName + ": " + err;
}

} // namespace Transdersal::Scripting::Lua
