#pragma once

#include <windows.h>

#include "../Core/ModuleApi.h"
#include "PluginApi.h"
#include <cstdint>
#include <filesystem>
#include <string>

namespace Transdersal::Plugin {

// Internal engine-side native DLL loader. Not exposed across the plugin ABI.
// Wraps Windows LoadLibrary/GetProcAddress/FreeLibrary for plugin DLLs and
// validates the plugin's exported API table version before the manager uses it.
class NativePluginLoader {
public:
    NativePluginLoader() = default;
    ~NativePluginLoader();

    NativePluginLoader(const NativePluginLoader&) = delete;
    NativePluginLoader& operator=(const NativePluginLoader&) = delete;
    NativePluginLoader(NativePluginLoader&&) noexcept;
    NativePluginLoader& operator=(NativePluginLoader&&) noexcept;

    // Loads the plugin DLL at the given absolute path and resolves its
    // TD_GetPluginApiTable export. Returns false with a descriptive error if
    // the DLL cannot be loaded, the export is missing, or the API version is
    // incompatible with the running engine.
    bool Load(const std::filesystem::path& dll_path, std::string* error = nullptr) noexcept;

    // Unloads the DLL if currently loaded. Safe to call when not loaded.
    void Unload() noexcept;

    bool IsLoaded() const noexcept { return module_ != nullptr; }

    // Returns the plugin's API table. Only valid after a successful Load().
    const TD_PluginApiTable* ApiTable() const noexcept { return api_table_; }

    // Returns the plugin's reported API version.
    std::uint32_t PluginApiVersion() const noexcept { return api_table_ ? api_table_->api_version : 0u; }

    // Returns the absolute DLL path last loaded.
    const std::filesystem::path& DllPath() const noexcept { return dll_path_; }

    // Returns the last load error, if any.
    const std::string& LastError() const noexcept { return last_error_; }

private:
    HMODULE module_ = nullptr;
    const TD_PluginApiTable* api_table_ = nullptr;
    std::filesystem::path dll_path_;
    std::string last_error_;
};

} // namespace Transdersal::Plugin
