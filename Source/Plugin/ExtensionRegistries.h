#pragma once

#include "../Core/ModuleApi.h"
#include "PluginApi.h"
#include <cstdint>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace Transdersal::Plugin {

// Opaque registration token. Returned when a plugin registers an extension;
// used by the manager to remove the entry when the plugin unloads.
struct RegistrationToken {
    std::uint64_t id = 0;
    bool is_valid() const noexcept { return id != 0; }
};

// Base entry for every registered extension. Every entry knows its owning
// plugin so the manager can purge all of a plugin's entries on unload.
struct ExtensionEntryBase {
    RegistrationToken token;
    std::string plugin_id;   // Owning plugin ID.
    bool active = true;
};

// ---------------------------------------------------------------------------
// Editor panel registration
// ---------------------------------------------------------------------------
struct EditorPanelEntry : ExtensionEntryBase {
    std::string panel_id;    // Stable panel identifier.
    std::string panel_title; // Human-readable title shown in the Window menu.
};

// ---------------------------------------------------------------------------
// Editor menu entry registration
// ---------------------------------------------------------------------------
struct EditorMenuEntry : ExtensionEntryBase {
    std::string menu_path;   // e.g. "Tools/My Plugin/Do Something".
    std::string label;       // Menu item label.
    // Opaque user data pointer owned by the plugin; the engine never touches it.
    void* user_data = nullptr;
    void (*callback)(void*) = nullptr;
};

// ---------------------------------------------------------------------------
// Asset importer registration
// ---------------------------------------------------------------------------
struct AssetImporterEntry : ExtensionEntryBase {
    std::string file_extension; // e.g. ".gltf"
    std::string asset_type;     // e.g. "mesh"
};

// ---------------------------------------------------------------------------
// Asset type registration
// ---------------------------------------------------------------------------
struct AssetTypeEntry : ExtensionEntryBase {
    std::string type_name;     // e.g. "speedtree"
    std::string type_code;     // short code used in catalogs
};

// ---------------------------------------------------------------------------
// Component type registration
// ---------------------------------------------------------------------------
struct ComponentTypeEntry : ExtensionEntryBase {
    std::string component_name; // e.g. "WindZone"
    std::string category;       // e.g. "Environment"
};

// ---------------------------------------------------------------------------
// Runtime subsystem registration
// ---------------------------------------------------------------------------
struct RuntimeSubsystemEntry : ExtensionEntryBase {
    std::string subsystem_name; // e.g. "navigation"
};

// ---------------------------------------------------------------------------
// Engine service registration
// ---------------------------------------------------------------------------
struct EngineServiceEntry : ExtensionEntryBase {
    std::string service_name;  // e.g. "analytics"
};

// ---------------------------------------------------------------------------
// Registry collection. All entries live here; the manager owns this and can
// purge by plugin_id. All data is plain old data plus opaque pointers — no
// STL containers cross the DLL boundary because the engine stores these
// internally and plugins only register through the C API.
// ---------------------------------------------------------------------------
struct ExtensionRegistries {
    std::vector<EditorPanelEntry> editor_panels;
    std::vector<EditorMenuEntry> editor_menus;
    std::vector<AssetImporterEntry> asset_importers;
    std::vector<AssetTypeEntry> asset_types;
    std::vector<ComponentTypeEntry> component_types;
    std::vector<RuntimeSubsystemEntry> runtime_subsystems;
    std::vector<EngineServiceEntry> engine_services;

    // Removes every entry owned by the given plugin id. Returns the count
    // of removed entries.
    std::size_t PurgePlugin(const std::string& plugin_id) noexcept;

    // Returns true if any entry owned by plugin_id is currently active.
    bool HasActiveEntries(const std::string& plugin_id) const noexcept;
};

} // namespace Transdersal::Plugin
