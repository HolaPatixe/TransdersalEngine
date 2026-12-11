#pragma once

#include <lua.hpp>
#include <string>

namespace Transdersal::Scripting::Lua {

class LuaBindings {
public:
    LuaBindings() = default;
    ~LuaBindings() = default;

    static void Register(lua_State* luaState);

private:
    static int EntityGetId(lua_State* L);
    static int EntityGetName(lua_State* L);
    static int EntitySetName(lua_State* L);

    static int SceneCreateEntity(lua_State* L);
    static int SceneFindEntity(lua_State* L);

    static int TransformSetLocation(lua_State* L);
    static int TransformGetLocation(lua_State* L);

    static int MovementForward(lua_State* L);
    static int MovementBackward(lua_State* L);

    static int AudioPlay(lua_State* L);
    static int AudioSetVolume(lua_State* L);

    static int TimeDeltaTime(lua_State* L);
    static int TimeTime(lua_State* L);

    static int EventsDispatch(lua_State* L);
    static int EventsSubscribe(lua_State* L);

    static int PushError(lua_State* L, const std::string& message);
};

} // namespace Transdersal::Scripting::Lua
