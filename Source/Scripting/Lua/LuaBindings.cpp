#include "LuaBindings.h"

#include <lauxlib.h>

#include <string>

namespace Transdersal::Scripting::Lua {

namespace {

void RegisterGlobalTable(lua_State* L, const char* name) {
    lua_newtable(L);
    lua_setglobal(L, name);
}

void RegisterFunction(lua_State* L, const char* tableName, const char* funcName,
    lua_CFunction func) {
    lua_getglobal(L, tableName);
    lua_pushcfunction(L, func);
    lua_setfield(L, -2, funcName);
    lua_pop(L, 1);
}

} // namespace

void LuaBindings::Register(lua_State* L) {
    RegisterGlobalTable(L, "Entity");
    RegisterGlobalTable(L, "Scene");
    RegisterGlobalTable(L, "Transform");
    RegisterGlobalTable(L, "Movement");
    RegisterGlobalTable(L, "Audio");
    RegisterGlobalTable(L, "Time");
    RegisterGlobalTable(L, "Events");

    RegisterFunction(L, "Entity", "GetId", EntityGetId);
    RegisterFunction(L, "Entity", "GetName", EntityGetName);
    RegisterFunction(L, "Entity", "SetName", EntitySetName);

    RegisterFunction(L, "Scene", "CreateEntity", SceneCreateEntity);
    RegisterFunction(L, "Scene", "FindEntity", SceneFindEntity);

    RegisterFunction(L, "Transform", "SetLocation", TransformSetLocation);
    RegisterFunction(L, "Transform", "GetLocation", TransformGetLocation);

    RegisterFunction(L, "Movement", "Forward", MovementForward);
    RegisterFunction(L, "Movement", "Backward", MovementBackward);

    RegisterFunction(L, "Audio", "Play", AudioPlay);
    RegisterFunction(L, "Audio", "SetVolume", AudioSetVolume);

    RegisterFunction(L, "Time", "DeltaTime", TimeDeltaTime);
    RegisterFunction(L, "Time", "Time", TimeTime);

    RegisterFunction(L, "Events", "Dispatch", EventsDispatch);
    RegisterFunction(L, "Events", "Subscribe", EventsSubscribe);
}

int LuaBindings::PushError(lua_State* L, const std::string& message) {
    lua_pushstring(L, message.c_str());
    lua_error(L);
    return 0;
}

int LuaBindings::EntityGetId(lua_State* L) {
    lua_pushinteger(L, 0);
    return 1;
}

int LuaBindings::EntityGetName(lua_State* L) {
    lua_pushstring(L, "entity");
    return 1;
}

int LuaBindings::EntitySetName(lua_State* L) {
    if (lua_isstring(L, 2)) {
    }
    return 0;
}

int LuaBindings::SceneCreateEntity(lua_State* L) {
    if (lua_isstring(L, 1)) {
        const char* name = lua_tostring(L, 1);
        lua_pushstring(L, name);
        lua_pushinteger(L, 0);
        return 2;
    }
    return PushError(L, "Scene.CreateEntity requires a name string");
}

int LuaBindings::SceneFindEntity(lua_State* L) {
    if (lua_isnumber(L, 1)) {
        lua_pushnil(L);
        return 1;
    }
    return PushError(L, "Scene.FindEntity requires an entity id");
}

int LuaBindings::TransformSetLocation(lua_State* L) {
    if (lua_isnumber(L, 1) && lua_isnumber(L, 2) && lua_isnumber(L, 3)) {
        double x = lua_tonumber(L, 1);
        double y = lua_tonumber(L, 2);
        double z = lua_tonumber(L, 3);
        return 0;
    }
    return PushError(L, "Transform.SetLocation requires x, y, z numbers");
}

int LuaBindings::TransformGetLocation(lua_State* L) {
    lua_pushnumber(L, 0.0);
    lua_pushnumber(L, 0.0);
    lua_pushnumber(L, 0.0);
    return 3;
}

int LuaBindings::MovementForward(lua_State* L) {
    if (lua_isnumber(L, 1)) {
        double speed = lua_tonumber(L, 1);
        return 0;
    }
    return PushError(L, "Movement.Forward requires a speed number");
}

int LuaBindings::MovementBackward(lua_State* L) {
    if (lua_isnumber(L, 1)) {
        double speed = lua_tonumber(L, 1);
        return 0;
    }
    return PushError(L, "Movement.Backward requires a speed number");
}

int LuaBindings::AudioPlay(lua_State* L) {
    if (lua_isstring(L, 1)) {
        const char* clip = lua_tostring(L, 1);
        return 0;
    }
    return PushError(L, "Audio.Play requires a clip name string");
}

int LuaBindings::AudioSetVolume(lua_State* L) {
    if (lua_isnumber(L, 1)) {
        double volume = lua_tonumber(L, 1);
        return 0;
    }
    return PushError(L, "Audio.SetVolume requires a volume number");
}

int LuaBindings::TimeDeltaTime(lua_State* L) {
    lua_pushnumber(L, 0.016667);
    return 1;
}

int LuaBindings::TimeTime(lua_State* L) {
    lua_pushnumber(L, 0.0);
    return 1;
}

int LuaBindings::EventsDispatch(lua_State* L) {
    if (lua_isstring(L, 1)) {
        const char* eventName = lua_tostring(L, 1);
        return 0;
    }
    return PushError(L, "Events.Dispatch requires an event name string");
}

int LuaBindings::EventsSubscribe(lua_State* L) {
    if (lua_isstring(L, 1) && lua_isfunction(L, 2)) {
        const char* eventName = lua_tostring(L, 1);
        return 0;
    }
    return PushError(L, "Events.Subscribe requires an event name and callback function");
}

} // namespace Transdersal::Scripting::Lua
