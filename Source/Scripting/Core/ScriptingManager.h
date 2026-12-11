#pragma once

#include "../../Core/Types.h"
#include "ScriptInstance.h"
#include "ScriptLifecycle.h"
#include "../Lua/LuaRuntime.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace Transdersal::Scripting {

class ScriptingManager {
public:
    ScriptingManager();
    ~ScriptingManager();

    ScriptingManager(const ScriptingManager&) = delete;
    ScriptingManager& operator=(const ScriptingManager&) = delete;

    bool Initialize(std::string* error = nullptr);
    void Shutdown() noexcept;

    bool IsInitialized() const noexcept { return luaRuntime_.IsInitialized(); }

    bool LoadScript(const std::filesystem::path& scriptPath, std::string* error = nullptr);

    int CreateInstance(const std::filesystem::path& scriptPath,
        const std::string& className, std::string* error = nullptr);

    void DestroyInstance(int instanceId);

    void TickAll(float deltaTime, std::string* error = nullptr);

    void DispatchEvent(const std::string& eventName, std::string* error = nullptr);

    void HandleInput(const std::string& inputName, const std::string& state,
        std::string* error = nullptr);

    ScriptInstance* GetInstance(int instanceId) noexcept;

    const std::unordered_map<int, std::unique_ptr<ScriptInstance>>& Instances() const noexcept {
        return instances_;
    }

    bool ReloadScript(const std::filesystem::path& scriptPath, std::string* error = nullptr);

private:
    Lua::LuaRuntime luaRuntime_;
    ScriptLifecycle lifecycle_;
    std::unordered_map<int, std::unique_ptr<ScriptInstance>> instances_;
    int nextInstanceId_ = 1;
    std::mutex mutex_;
};

} // namespace Transdersal::Scripting
