#pragma once

#include "../Core/ModuleApi.h"
#include "ExtensionRegistries.h"
#include "NativePluginLoader.h"
#include "PluginManifest.h"
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Transdersal::Plugin {

// Per-plugin information tracked by the manager.
struct PluginInfo {
    PluginManifest manifest;
    PluginState state = PluginState::Discovered;
    bool enabled = true;
    std::string failure_reason;
    std::unique_ptr<NativePluginLoader> loader;
    std::uint64_t registration_count = 0; // Number of active extension entries.
    bool load_attempted = false;
};

// The central plugin manager. Owns discovery, validation, dependency
// resolution, loading, lifecycle tracking, and safe unloading of plugins.
//
// Threading: intended to be called from the main engine thread only. The
// manager does not load plugins on background threads.
class PluginManager {
public:
    PluginManager();
    ~PluginManager();

    PluginManager(const PluginManager&) = delete;
    PluginManager& operator=(const PluginManager&) = delete;

    // Configures the directories in which the manager looks for plugin
    // manifests. engine_dir is always searched first; project_dir is searched
    // second and may be empty. Both are absolute directory paths.
    void SetPluginDirectories(const std::filesystem::path& engine_dir,
        const std::filesystem::path& project_dir) noexcept;

    // Discovers candidate manifests in the configured directories. Parses and
    // validates them. Does not load any DLLs. Call this at engine startup.
    void DiscoverPlugins(const std::string& engine_version, std::string* error = nullptr) noexcept;

    // Returns all discovered plugin metadata, including failed ones.
    const std::vector<PluginInfo>& Plugins() const noexcept { return plugins_; }

    // Returns the extension registries (all registrations from loaded plugins).
    const ExtensionRegistries& Registries() const noexcept { return registries_; }

    // Loads all plugins that are enabled and whose dependencies can be
    // resolved, in dependency order. Plugins that fail are marked Failed and
    // reported. Returns true if every enabled plugin loaded successfully.
    bool LoadAll(std::string* error = nullptr) noexcept;

    // Unloads every loaded plugin, in reverse dependency order (dependents
    // before dependencies). Safe to call at engine shutdown.
    void UnloadAll(std::string* error = nullptr) noexcept;

    // Enables or disables a plugin by ID. Disabling a loaded plugin unloads
    // it first. Enabling a disabled plugin attempts to load it.
    bool SetPluginEnabled(const std::string& plugin_id, bool enabled, std::string* error = nullptr) noexcept;

    // Returns true if the plugin with the given ID is currently loaded.
    bool IsLoaded(const std::string& plugin_id) const noexcept;

    // Returns true if the plugin with the given ID is enabled.
    bool IsEnabled(const std::string& plugin_id) const noexcept;

    // Returns the failure reason for a failed plugin, or empty string.
    std::string FailureReason(const std::string& plugin_id) const noexcept;

    // Provides the engine API table that will be handed to plugins during
    // init. The manager does not own this table; the engine must keep it
    // alive for the lifetime of any loaded plugin.
    void SetEngineApiTable(const TD_EngineApiTable* api_table) noexcept { engine_api_table_ = api_table; }

private:
    // Dependency graph helpers.
    std::size_t FindIndex(const std::string& plugin_id) const noexcept;
    bool HasCycleDFS(const std::string& id,
        std::unordered_set<std::string>& visiting,
        std::unordered_set<std::string>& visited) const noexcept;
    bool DetectCycles(std::string* error) const noexcept;
    // Resolves load order (dependencies first). Returns false on cycle/missing dep.
    bool ResolveLoadOrder(std::vector<std::size_t>& order, std::string* error) const noexcept;
    bool CanLoad(const std::size_t idx,
        std::unordered_set<std::size_t>& checking) const noexcept;

    void LoadPlugin(std::size_t idx, std::string* error) noexcept;
    void UnloadPlugin(std::size_t idx, std::string* error) noexcept;
    void PurgePluginRegistrations(const std::string& plugin_id) noexcept;

    std::vector<PluginInfo> plugins_;
    std::unordered_map<std::string, std::size_t> plugin_index_;
    ExtensionRegistries registries_;
    std::filesystem::path engine_plugin_dir_;
    std::filesystem::path project_plugin_dir_;
    std::string engine_version_;
    const TD_EngineApiTable* engine_api_table_ = nullptr;
};

} // namespace Transdersal::Plugin
