#include "PluginManager.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace Transdersal::Plugin {

PluginManager::PluginManager() = default;

PluginManager::~PluginManager() {
    UnloadAll(nullptr);
}

void PluginManager::SetPluginDirectories(const std::filesystem::path& engine_dir,
    const std::filesystem::path& project_dir) noexcept {
    engine_plugin_dir_ = engine_dir;
    project_plugin_dir_ = project_dir;
}

void PluginManager::DiscoverPlugins(const std::string& engine_version, std::string* error) noexcept {
    engine_version_ = engine_version;
    plugins_.clear();
    plugin_index_.clear();
    registries_ = ExtensionRegistries{};

    std::error_code ec;
    std::vector<std::filesystem::path> manifest_candidates;

    const auto scan_dir = [&](const std::filesystem::path& dir) {
        if (dir.empty() || !std::filesystem::exists(dir, ec)) return;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(dir, ec)) {
            if (!entry.is_regular_file()) continue;
            const auto ext = entry.path().extension().wstring();
            if (ext == L".tplugin" || ext == L".TPLUGIN") {
                manifest_candidates.push_back(entry.path());
            }
        }
    };

    scan_dir(engine_plugin_dir_);
    scan_dir(project_plugin_dir_);

    // Sort for deterministic discovery order.
    std::sort(manifest_candidates.begin(), manifest_candidates.end());

    for (const auto& manifest_path : manifest_candidates) {
        PluginManifest manifest{};
        std::string parse_error;
        if (!ParsePluginManifest(manifest_path, manifest, &parse_error)) {
            // Record a failed discovery entry so the UI can show it.
            PluginInfo info;
            info.state = PluginState::Failed;
            info.failure_reason = "Manifest parse error: " + parse_error;
            info.manifest.id = manifest_path.stem().string();
            info.manifest.display_name = manifest_path.stem().string();
            info.manifest.manifest_path = manifest_path;
            plugins_.push_back(std::move(info));
            if (error) *error = "Failed to parse manifest " + manifest_path.string() + ": " + parse_error;
            continue;
        }

        std::string validate_error;
        if (!ValidatePluginManifest(manifest, &validate_error)) {
            PluginInfo info;
            info.state = PluginState::Failed;
            info.failure_reason = "Manifest validation error: " + validate_error;
            info.manifest = manifest;
            plugins_.push_back(std::move(info));
            if (error) *error = "Failed to validate manifest " + manifest_path.string() + ": " + validate_error;
            continue;
        }

        // Engine compatibility check.
        std::string compat_error;
        if (!IsEngineVersionCompatible(engine_version_, manifest, &compat_error)) {
            PluginInfo info;
            info.state = PluginState::Failed;
            info.failure_reason = "Incompatible engine version: " + compat_error;
            info.manifest = manifest;
            plugins_.push_back(std::move(info));
            if (error) *error = compat_error;
            continue;
        }

        PluginInfo info;
        info.manifest = manifest;
        info.state = PluginState::Validated;
        plugins_.push_back(std::move(info));
    }

    // Rebuild the index.
    plugin_index_.clear();
    for (std::size_t i = 0; i < plugins_.size(); ++i) {
        plugin_index_[plugins_[i].manifest.id] = i;
    }

    if (error) error->clear();
}

std::size_t PluginManager::FindIndex(const std::string& plugin_id) const noexcept {
    const auto it = plugin_index_.find(plugin_id);
    if (it == plugin_index_.end()) return static_cast<std::size_t>(-1);
    return it->second;
}

bool PluginManager::HasCycleDFS(const std::string& id,
    std::unordered_set<std::string>& visiting,
    std::unordered_set<std::string>& visited) const noexcept {
    if (visited.find(id) != visited.end()) return false;
    if (visiting.find(id) != visiting.end()) return true; // cycle
    const auto idx = FindIndex(id);
    if (idx == static_cast<std::size_t>(-1)) return false; // missing dep handled elsewhere
    visiting.insert(id);
    const auto& deps = plugins_[idx].manifest.dependencies;
    for (const auto& dep : deps) {
        if (HasCycleDFS(dep, visiting, visited)) return true;
    }
    visiting.erase(id);
    visited.insert(id);
    return false;
}

bool PluginManager::DetectCycles(std::string* error) const noexcept {
    std::unordered_set<std::string> visiting;
    std::unordered_set<std::string> visited;
    for (const auto& info : plugins_) {
        if (info.state == PluginState::Failed) continue;
        if (HasCycleDFS(info.manifest.id, visiting, visited)) {
            if (error) *error = "Circular plugin dependency detected involving '" + info.manifest.id + "'.";
            return true;
        }
    }
    return false;
}

bool PluginManager::CanLoad(const std::size_t idx,
    std::unordered_set<std::size_t>& checking) const noexcept {
    const auto& info = plugins_[idx];
    if (!info.enabled) return false;
    if (info.state == PluginState::Loaded) return true;
    if (info.state == PluginState::Failed) return false;
    // Check all required dependencies are loaded.
    for (const auto& dep_id : info.manifest.dependencies) {
        const auto dep_idx = FindIndex(dep_id);
        if (dep_idx == static_cast<std::size_t>(-1)) return false; // missing dep
        if (!CanLoad(dep_idx, checking)) return false;
    }
    return true;
}

bool PluginManager::ResolveLoadOrder(std::vector<std::size_t>& order,
    std::string* error) const noexcept {
    if (DetectCycles(error)) return false;

    std::vector<std::size_t> remaining;
    for (std::size_t i = 0; i < plugins_.size(); ++i) {
        const auto& info = plugins_[i];
        if (!info.enabled) continue;
        if (info.state == PluginState::Failed) continue;
        remaining.push_back(i);
    }

    // Topological sort: dependencies first.
    std::unordered_set<std::size_t> resolved;
    std::vector<std::size_t> result;
    result.reserve(remaining.size());

    bool progress = true;
    while (!remaining.empty() && progress) {
        progress = false;
        std::vector<std::size_t> next_remaining;
        for (const auto idx : remaining) {
            const auto& info = plugins_[idx];
            bool deps_ok = true;
            for (const auto& dep_id : info.manifest.dependencies) {
                const auto dep_idx = FindIndex(dep_id);
                if (dep_idx == static_cast<std::size_t>(-1)) {
                    deps_ok = false;
                    break;
                }
                if (resolved.find(dep_idx) == resolved.end()) {
                    deps_ok = false;
                    break;
                }
            }
            if (deps_ok) {
                resolved.insert(idx);
                result.push_back(idx);
                progress = true;
            } else {
                next_remaining.push_back(idx);
            }
        }
        remaining = std::move(next_remaining);
    }

    if (!remaining.empty()) {
        if (error) *error = "Unable to resolve plugin load order (unsatisfied dependencies).";
        return false;
    }

    order = std::move(result);
    if (error) error->clear();
    return true;
}

bool PluginManager::LoadAll(std::string* error) noexcept {
    std::vector<std::size_t> order;
    if (!ResolveLoadOrder(order, error)) return false;

    bool all_ok = true;
    for (const auto idx : order) {
        auto& info = plugins_[idx];
        if (info.state == PluginState::Loaded || info.state == PluginState::Disabled) continue;
        info.state = PluginState::Loading;
        info.load_attempted = true;
        LoadPlugin(idx, error);
        if (info.state == PluginState::Failed) {
            all_ok = false;
        }
    }
    return all_ok;
}

void PluginManager::LoadPlugin(std::size_t idx, std::string* error) noexcept {
    auto& info = plugins_[idx];
    const auto& manifest = info.manifest;

    // Resolve the DLL path relative to the manifest's directory.
    std::filesystem::path dll_path = manifest.manifest_path.parent_path() / manifest.entry_library;
    if (!std::filesystem::exists(dll_path)) {
        info.state = PluginState::Failed;
        info.failure_reason = "Entry library not found: " + dll_path.string();
        if (error) *error = info.failure_reason;
        return;
    }

    info.loader = std::make_unique<NativePluginLoader>();
    std::string load_error;
    if (!info.loader->Load(dll_path, &load_error)) {
        info.state = PluginState::Failed;
        info.failure_reason = load_error;
        info.loader.reset();
        if (error) *error = info.failure_reason;
        return;
    }

    // Give the plugin its context and the engine API table via init.
    // The context handle is the PluginInfo itself (opaque to the plugin).
    TD_PluginContextHandle context = reinterpret_cast<TD_PluginContextHandle>(&info);

    if (info.loader->ApiTable() && info.loader->ApiTable()->init) {
        info.loader->ApiTable()->init(context);
    }

    info.state = PluginState::Loaded;
    info.failure_reason.clear();
    info.load_attempted = true;
    if (error) error->clear();
}

void PluginManager::UnloadPlugin(std::size_t idx, std::string* error) noexcept {
    auto& info = plugins_[idx];
    if (info.state != PluginState::Loaded && info.state != PluginState::Failed) return;

    // Call cleanup before unloading the DLL.
    if (info.loader && info.loader->ApiTable() && info.loader->ApiTable()->cleanup) {
        TD_PluginContextHandle context = reinterpret_cast<TD_PluginContextHandle>(&info);
        info.loader->ApiTable()->cleanup(context);
    }

    // Purge all registrations owned by this plugin.
    PurgePluginRegistrations(info.manifest.id);

    info.loader->Unload();
    info.loader.reset();
    info.state = PluginState::Unloaded;
    info.failure_reason.clear();
    info.registration_count = 0;
    if (error) error->clear();
}

void PluginManager::UnloadAll(std::string* error) noexcept {
    // Unload in reverse dependency order: dependents before dependencies.
    std::vector<std::size_t> order;
    if (!ResolveLoadOrder(order, error)) {
        // Even if order resolution fails, attempt to unload everything loaded.
    }

    // Reverse the resolved order so dependents unload first.
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        auto& info = plugins_[*it];
        if (info.state == PluginState::Loaded || info.state == PluginState::Failed) {
            UnloadPlugin(*it, error);
        }
    }

    // Also unload anything still loaded that wasn't in the order (e.g. disabled ones that got loaded).
    for (std::size_t i = 0; i < plugins_.size(); ++i) {
        auto& info = plugins_[i];
        if (info.state == PluginState::Loaded || info.state == PluginState::Failed) {
            UnloadPlugin(i, error);
        }
    }

    if (error) error->clear();
}

bool PluginManager::SetPluginEnabled(const std::string& plugin_id, bool enabled, std::string* error) noexcept {
    const auto idx = FindIndex(plugin_id);
    if (idx == static_cast<std::size_t>(-1)) {
        if (error) *error = "Plugin not found: " + plugin_id;
        return false;
    }
    auto& info = plugins_[idx];
    if (info.enabled == enabled) {
        if (error) error->clear();
        return true;
    }
    info.enabled = enabled;
    if (enabled) {
        // Attempt to load now.
        LoadPlugin(idx, error);
    } else {
        // Unload first.
        if (info.state == PluginState::Loaded || info.state == PluginState::Failed) {
            UnloadPlugin(idx, error);
        }
        info.state = PluginState::Disabled;
    }
    return true;
}

bool PluginManager::IsLoaded(const std::string& plugin_id) const noexcept {
    const auto idx = FindIndex(plugin_id);
    if (idx == static_cast<std::size_t>(-1)) return false;
    return plugins_[idx].state == PluginState::Loaded;
}

bool PluginManager::IsEnabled(const std::string& plugin_id) const noexcept {
    const auto idx = FindIndex(plugin_id);
    if (idx == static_cast<std::size_t>(-1)) return false;
    return plugins_[idx].enabled;
}

std::string PluginManager::FailureReason(const std::string& plugin_id) const noexcept {
    const auto idx = FindIndex(plugin_id);
    if (idx == static_cast<std::size_t>(-1)) return {};
    return plugins_[idx].failure_reason;
}

void PluginManager::PurgePluginRegistrations(const std::string& plugin_id) noexcept {
    const auto removed = registries_.PurgePlugin(plugin_id);
    (void)removed;
    // Find the plugin info to reset its registration count.
    const auto idx = FindIndex(plugin_id);
    if (idx != static_cast<std::size_t>(-1)) {
        plugins_[idx].registration_count = 0;
    }
}

} // namespace Transdersal::Plugin
