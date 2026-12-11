#pragma once

#include "../Core/ModuleApi.h"
#include "../Core/Types.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Transdersal::Plugin {

// Versioned plugin manifest. Stable IDs are used as identifiers, never
// display names. The manifest format is intentionally a simple line-based
// text format consistent with the rest of the engine's asset/project files.
//
// Format:
//   TRANSDERSAL_PLUGIN_MANIFEST 1
//   id=com.transdersal.example
//   name=Example Plugin
//   version=1.0.0
//   api_version=1
//   required_engine_version=0.1.0-dev
//   engine_version_range=0.1.0-dev..0.2.0
//   display_name=Example Plugin
//   description=A sample plugin manifest entry.
//   author=Transdersal Studios
//   platform=windows
//   architecture=x64
//   module_type=native
//   entry_library=ExamplePlugin.dll
//   load_phase=startup
//   enabled=1
//   dependency=com.transdersal.core
//   optional_dependency=com.transdersal.audio

struct PluginVersion {
    std::uint32_t major = 0;
    std::uint32_t minor = 0;
    std::uint32_t patch = 0;
    bool operator==(const PluginVersion& other) const noexcept {
        return major == other.major && minor == other.minor && patch == other.patch;
    }
    bool operator!=(const PluginVersion& other) const noexcept {
        return !(*this == other);
    }
    bool operator<(const PluginVersion& other) const noexcept;
    bool operator<=(const PluginVersion& other) const noexcept;
    bool operator>=(const PluginVersion& other) const noexcept;
    bool operator>(const PluginVersion& other) const noexcept;
    std::string to_string() const noexcept;
    static bool parse(const std::string& text, PluginVersion& out) noexcept;
};

enum class PluginModuleType : std::uint8_t {
    Native,  // A native DLL loaded by the engine.
};

enum class PluginLoadPhase : std::uint8_t {
    Startup,   // Load during engine/editor startup.
    Runtime,   // Load when runtime simulation begins.
    OnDemand,  // Load only when explicitly requested by user/code.
};

enum class PluginState : std::uint8_t {
    Discovered,          // Manifest found on disk.
    Validated,           // Manifest parsed and validated.
    WaitingDependencies, // Waiting for dependencies to load.
    ReadyToLoad,         // All dependencies resolved.
    Loading,             // Currently being loaded.
    Loaded,              // Successfully loaded and initialized.
    Failed,              // Failed to load (see failure reason).
    Unloading,           // In the process of unloading.
    Unloaded,            // Fully unloaded.
    Disabled,            // Disabled by user or configuration.
};

// A parsed, validated plugin manifest ready for the manager to consume.
struct TD_PLUGIN_API PluginManifest {
    std::string id;                       // Stable unique identifier (reverse-domain style).
    std::string display_name;             // Human-readable name shown in UI.
    std::string description;              // Short description shown in UI.
    std::string author;                   // Author/organization.
    PluginVersion version{};              // Plugin version.
    PluginVersion api_version{1, 0, 0};   // Plugin API version the plugin targets.
    PluginVersion required_engine_version{}; // Minimum engine version required.
    std::string engine_version_range;     // Optional inclusive version range text.
    std::string platform = "windows";     // Target platform identifier.
    std::string architecture = "x64";     // Target architecture identifier.
    PluginModuleType module_type = PluginModuleType::Native;
    std::filesystem::path entry_library;  // DLL/Dylib file name (not absolute path).
    PluginLoadPhase load_phase = PluginLoadPhase::Startup;
    bool enabled = true;                  // Whether the plugin is enabled.
    std::vector<std::string> dependencies;            // Required plugin IDs.
    std::vector<std::string> optional_dependencies;   // Optional plugin IDs.
    std::filesystem::path manifest_path;              // Absolute path to the manifest file.
    std::string failure_reason;                 // Set when validation/loading fails.
    PluginState state = PluginState::Discovered;      // Current lifecycle state.

    // Returns true if this manifest passes basic structural validation.
    bool is_valid() const noexcept;
};

// Parses a manifest file from disk. Returns false with a descriptive error
// message if the file is missing, malformed, or uses an unsupported version.
bool ParsePluginManifest(const std::filesystem::path& manifest_path,
    PluginManifest& out, std::string* error = nullptr) noexcept;

// Validates a fully parsed manifest against engine constraints (IDs, versions,
// paths, etc.). Does not load any binary.
bool ValidatePluginManifest(const PluginManifest& manifest,
    std::string* error = nullptr) noexcept;

// Returns true if the given engine version string satisfies the required
// minimum / range described by the manifest.
bool IsEngineVersionCompatible(const std::string& engine_version,
    const PluginManifest& manifest, std::string* error = nullptr) noexcept;

} // namespace Transdersal::Plugin
