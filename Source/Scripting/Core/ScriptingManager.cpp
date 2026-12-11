#include "ScriptingManager.h"

#include <lauxlib.h>
#include <lualib.h>

#include <algorithm>
#include <fstream>
#include <memory>

#include "../Diagnostics/Diagnostic.h"
#include "../TSL/CodeGenerator.h"
#include "../TSL/Lexer.h"
#include "../TSL/Parser.h"
#include "../TSL/SemanticAnalyzer.h"
#include "../Lua/LuaBindings.h"

namespace Transdersal::Scripting {

ScriptingManager::ScriptingManager() = default;

ScriptingManager::~ScriptingManager() {
    Shutdown();
}

bool ScriptingManager::Initialize(std::string* error) {
    if (!luaRuntime_.Initialize(error)) return false;

    Lua::LuaBindings::Register(luaRuntime_.State());

    if (error) error->clear();
    return true;
}

void ScriptingManager::Shutdown() noexcept {
    for (auto& [id, instance] : instances_) {
        lifecycle_.Destroy(*instance);
    }
    instances_.clear();
    luaRuntime_.Shutdown();
}

bool ScriptingManager::LoadScript(const std::filesystem::path& scriptPath,
    std::string* error) {
    std::ifstream input(scriptPath);
    if (!input) {
        if (error) *error = "Could not open script: " + scriptPath.string();
        return false;
    }
    std::string source((std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());

    auto tokens = TSL::Tokenize(source, scriptPath.string(), error);
    if (error && !error->empty()) return false;

    TSL::Parser parser(std::move(tokens), scriptPath.string());
    auto ast = parser.Parse(error);
    if (error && !error->empty()) return false;
    if (!ast) {
        if (error) *error = "Failed to parse script: " + scriptPath.string();
        return false;
    }

    Diagnostics::DiagnosticCollector collector;
    SemanticAnalyzer analyzer;
    if (!analyzer.Analyze(ast.get(), collector)) {
        if (error) *error = collector.Format();
        return false;
    }

    CodeGenerator generator;
    auto genResult = generator.Generate(ast.get());
    if (!genResult.success) {
        if (error) *error = genResult.error;
        return false;
    }

    if (!luaRuntime_.RunString(genResult.luaSource, scriptPath.string(), error)) {
        return false;
    }

    if (error) error->clear();
    return true;
}

int ScriptingManager::CreateInstance(const std::filesystem::path& scriptPath,
    const std::string& className, std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);

    int instanceId = nextInstanceId_++;
    auto instance = std::make_unique<ScriptInstance>();
    instance->scriptPath = scriptPath;
    instance->className = className;
    instance->isActive = true;

    lua_State* L = luaRuntime_.State();
    lua_newtable(L);
    int envRef = luaL_ref(L, LUA_REGISTRYINDEX);
    instance->luaEnvRef = envRef;

    instances_.emplace(instanceId, std::move(instance));

    auto it = instances_.find(instanceId);
    if (it != instances_.end()) {
        lifecycle_.Initialize(*it->second, L, error);
    }

    return instanceId;
}

void ScriptingManager::DestroyInstance(int instanceId) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = instances_.find(instanceId);
    if (it != instances_.end()) {
        lifecycle_.Destroy(*it->second);
        instances_.erase(it);
    }
}

void ScriptingManager::TickAll(float deltaTime, std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [id, instance] : instances_) {
        if (instance->isActive && !instance->isDestroyed) {
            lifecycle_.Tick(*instance, luaRuntime_.State(), deltaTime, error);
        }
    }
}

void ScriptingManager::DispatchEvent(const std::string& eventName,
    std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [id, instance] : instances_) {
        if (instance->isActive && !instance->isDestroyed) {
            lifecycle_.DispatchEvent(*instance, luaRuntime_.State(), eventName, error);
        }
    }
}

void ScriptingManager::HandleInput(const std::string& inputName,
    const std::string& state, std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [id, instance] : instances_) {
        if (instance->isActive && !instance->isDestroyed) {
            if (instance->inputListeners.count(inputName) > 0) {
                lifecycle_.HandleInput(*instance, luaRuntime_.State(), inputName, state, error);
            }
        }
    }
}

ScriptInstance* ScriptingManager::GetInstance(int instanceId) noexcept {
    auto it = instances_.find(instanceId);
    return (it != instances_.end()) ? it->second.get() : nullptr;
}

bool ScriptingManager::ReloadScript(const std::filesystem::path& scriptPath,
    std::string* error) {
    return LoadScript(scriptPath, error);
}

} // namespace Transdersal::Scripting
