#pragma once

#include "../Core/ModuleApi.h"
#include "../Core/Types.h"
#include <cstdint>
#include <cstddef>

// ============================================================================
// Transdersal Engine Plugin API (public, versioned C ABI).
//
// This header defines the stable boundary between the engine and future
// native plugins. The contract is intentionally minimal and ABI-safe:
//
//   * Only C linkage, fixed-width integer types, opaque handles, and plain
//     old data cross the DLL boundary.
//   * No C++ exceptions, STL containers, or engine implementation classes
//     are exposed across the boundary.
//   * The engine exposes a versioned function table (TD_EngineApiTable) and
//     plugins expose a versioned function table (TD_PluginApiTable).
//   * API versions are checked on load; mismatches are rejected.
//
// ABI compatibility rules:
//   * TD_PLUGIN_API_VERSION is bumped when the function table layout changes.
//   * TD_ENGINE_API_VERSION is bumped when the engine's exposed table changes.
//   * A plugin built for an incompatible version must not be loaded.
// ============================================================================

#ifndef TD_PLUGIN_API_VERSION
#define TD_PLUGIN_API_VERSION 1u
#endif

#ifndef TD_ENGINE_API_VERSION
#define TD_ENGINE_API_VERSION 1u
#endif

#ifdef __cplusplus
extern "C" {
#endif

// Opaque handles. A plugin never dereferences these; they are tokens the
// engine uses to refer to its own objects.
typedef struct TD_Engine* TD_EngineHandle;
typedef struct TD_PluginContext* TD_PluginContextHandle;
typedef struct TD_Panel* TD_PanelHandle;
typedef struct TD_AssetImporter* TD_AssetImporterHandle;
typedef struct TD_ComponentType* TD_ComponentTypeHandle;
typedef struct TD_RuntimeSubsystem* TD_RuntimeSubsystemHandle;
typedef struct TD_EngineService* TD_EngineServiceHandle;

// Plugin lifecycle callback signatures. Plugins provide these; the engine
// calls them through the plugin function table.
typedef void  (*TD_PluginInitFn)(TD_PluginContextHandle context);
typedef void  (*TD_PluginStartupFn)(TD_PluginContextHandle context);
typedef void  (*TD_PluginShutdownFn)(TD_PluginContextHandle context);
typedef void  (*TD_PluginCleanupFn)(TD_PluginContextHandle context);

// Engine-provided service callbacks exposed to plugins.
typedef void  (*TD_EngineLogFn)(TD_EngineHandle engine, int level, const char* category, const char* message);
typedef void* (*TD_EngineAllocateFn)(TD_EngineHandle engine, std::size_t size);
typedef void  (*TD_EngineFreeFn)(TD_EngineHandle engine, void* pointer);

// Extension registration callbacks provided by the engine.
typedef TD_PanelHandle    (*TD_RegisterEditorPanelFn)(TD_EngineHandle engine, TD_PluginContextHandle plugin, const char* id, const char* title);
typedef bool              (*TD_UnregisterEditorPanelFn)(TD_EngineHandle engine, TD_PanelHandle panel);
typedef bool              (*TD_RegisterMenuEntryFn)(TD_EngineHandle engine, TD_PluginContextHandle plugin, const char* menu_path, const char* label, void (*callback)(void* user_data), void* user_data);
typedef bool              (*TD_RegisterAssetImporterFn)(TD_EngineHandle engine, TD_PluginContextHandle plugin, const char* extension, const char* asset_type);
typedef bool              (*TD_RegisterComponentTypeFn)(TD_EngineHandle engine, TD_PluginContextHandle plugin, const char* component_name, const char* category);
typedef bool              (*TD_RegisterRuntimeSubsystemFn)(TD_EngineHandle engine, TD_PluginContextHandle plugin, const char* subsystem_name);

// Plugin-exported function table. The engine loads this from each plugin DLL
// and verifies its version before calling any entry point.
typedef struct TD_PluginApiTable {
    std::uint32_t api_version;            // Must equal TD_PLUGIN_API_VERSION.
    TD_PluginInitFn      init;            // Called after DLL load, before startup.
    TD_PluginStartupFn   startup;         // Called when the plugin becomes active.
    TD_PluginShutdownFn  shutdown;        // Called when the plugin is deactivated.
    TD_PluginCleanupFn   cleanup;         // Called just before DLL unload.
} TD_PluginApiTable;

// Engine-exported function table. The engine fills this and passes a pointer
// to the plugin's init function via TD_PluginContextHandle. Plugins call
// engine services through this table.
typedef struct TD_EngineApiTable {
    std::uint32_t api_version;            // Must equal TD_ENGINE_API_VERSION.
    TD_EngineLogFn             log;
    TD_RegisterEditorPanelFn   register_editor_panel;
    TD_UnregisterEditorPanelFn unregister_editor_panel;
    TD_RegisterMenuEntryFn     register_menu_entry;
    TD_RegisterAssetImporterFn register_asset_importer;
    TD_RegisterComponentTypeFn register_component_type;
    TD_RegisterRuntimeSubsystemFn register_runtime_subsystem;
} TD_EngineApiTable;

// Plugin entry point exported by every native plugin DLL.
// Signature: TD_PLUGIN_API TD_PluginApiTable* TD_GetPluginApiTable(void);
// The engine calls this to obtain the plugin's function table.
typedef TD_PluginApiTable* (*TD_GetPluginApiTableFn)();

// Returns the engine's plugin API version. Plugins can call this before
// deciding whether they are compatible with the running engine.
TD_PLUGIN_API std::uint32_t TD_PluginGetEngineApiVersion() noexcept;

// Returns the plugin API version this header targets.
TD_PLUGIN_API std::uint32_t TD_PluginGetApiVersion() noexcept;

// Returns a human-readable build identifier for diagnostics.
TD_PLUGIN_API const char* TD_PluginGetBuildId() noexcept;

#ifdef __cplusplus
} // extern "C"
#endif
