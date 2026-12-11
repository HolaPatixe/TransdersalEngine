#pragma once

#include "ScriptInstance.h"
#include <lua.hpp>
#include <functional>
#include <string>

namespace Transdersal::Scripting {

class ScriptLifecycle {
public:
    ScriptLifecycle() = default;
    ~ScriptLifecycle() = default;

    bool Initialize(ScriptInstance& instance, lua_State* L, std::string* error = nullptr);

    bool Tick(ScriptInstance& instance, lua_State* L, float deltaTime, std::string* error = nullptr);

    bool DispatchEvent(ScriptInstance& instance, lua_State* L, const std::string& eventName,
        std::string* error = nullptr);

    bool HandleInput(ScriptInstance& instance, lua_State* L, const std::string& inputName,
        const std::string& state, std::string* error = nullptr);

    void Destroy(ScriptInstance& instance);

private:
    int GetFunctionRef(ScriptInstance& instance, const std::string& funcName);
};

} // namespace Transdersal::Scripting
