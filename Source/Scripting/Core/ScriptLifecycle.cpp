#include "ScriptLifecycle.h"

#include <lauxlib.h>
#include <lualib.h>

#include <iostream>

namespace Transdersal::Scripting {

bool ScriptLifecycle::Initialize(ScriptInstance& instance, lua_State* L, std::string* error) {
    if (!instance.luaEnvRef || instance.luaEnvRef == LUA_NOREF) {
        if (error) *error = "Script instance has no Lua environment";
        return false;
    }

    instance.isInitialized = true;
    if (error) error->clear();
    return true;
}

bool ScriptLifecycle::Tick(ScriptInstance& instance, lua_State* L, float deltaTime, std::string* error) {
    if (!instance.isInitialized || instance.isDestroyed) return false;
    if (instance.tickCallbackRef == LUA_NOREF) return true;

    lua_rawgeti(L, LUA_REGISTRYINDEX, instance.tickCallbackRef);
    lua_pushvalue(L, LUA_REGISTRYINDEX);
    lua_pushnumber(L, deltaTime);
    if (lua_pcall(L, 2, 0, 0) != LUA_OK) {
        if (error) *error = lua_tostring(L, -1);
        lua_pop(L, 1);
        return false;
    }
    if (error) error->clear();
    return true;
}

bool ScriptLifecycle::DispatchEvent(ScriptInstance& instance, lua_State* L, const std::string& eventName,
    std::string* error) {
    if (!instance.isInitialized || instance.isDestroyed) return false;
    auto it = instance.eventHandlerRefs.find(eventName);
    if (it == instance.eventHandlerRefs.end()) return true;

    lua_rawgeti(L, LUA_REGISTRYINDEX, it->second);
    lua_pushvalue(L, LUA_REGISTRYINDEX);
    if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
        if (error) *error = lua_tostring(L, -1);
        lua_pop(L, 1);
        return false;
    }
    if (error) error->clear();
    return true;
}

bool ScriptLifecycle::HandleInput(ScriptInstance& instance, lua_State* L, const std::string& inputName,
    const std::string& state, std::string* error) {
    if (!instance.isInitialized || instance.isDestroyed) return false;
    if (error) error->clear();
    return true;
}

void ScriptLifecycle::Destroy(ScriptInstance& instance) {
    instance.isDestroyed = true;
    instance.isInitialized = false;
    instance.tickCallbackRef = LUA_NOREF;
    instance.eventHandlerRefs.clear();
    instance.inputListeners.clear();
}

int ScriptLifecycle::GetFunctionRef(ScriptInstance& instance, const std::string& funcName) {
    return LUA_NOREF;
}

} // namespace Transdersal::Scripting
