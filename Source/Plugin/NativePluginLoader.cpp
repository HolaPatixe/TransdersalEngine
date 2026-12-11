#include "NativePluginLoader.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace Transdersal::Plugin {

NativePluginLoader::~NativePluginLoader() {
    Unload();
}

NativePluginLoader::NativePluginLoader(NativePluginLoader&& other) noexcept
    : module_(other.module_), api_table_(other.api_table_), dll_path_(std::move(other.dll_path_)), last_error_(std::move(other.last_error_)) {
    other.module_ = nullptr;
    other.api_table_ = nullptr;
}

NativePluginLoader& NativePluginLoader::operator=(NativePluginLoader&& other) noexcept {
    if (this != &other) {
        Unload();
        module_ = other.module_;
        api_table_ = other.api_table_;
        dll_path_ = std::move(other.dll_path_);
        last_error_ = std::move(other.last_error_);
        other.module_ = nullptr;
        other.api_table_ = nullptr;
    }
    return *this;
}

void NativePluginLoader::Unload() noexcept {
    if (module_) {
        // Do not call FreeLibrary while plugin code may still be executing.
        // The manager guarantees no plugin callbacks are active before calling this.
        FreeLibrary(module_);
        module_ = nullptr;
        api_table_ = nullptr;
        dll_path_.clear();
        last_error_.clear();
    }
}

bool NativePluginLoader::Load(const std::filesystem::path& dll_path, std::string* error) noexcept {
    Unload();

    if (!std::filesystem::exists(dll_path)) {
        last_error_ = "Plugin DLL does not exist: " + dll_path.string();
        if (error) *error = last_error_;
        return false;
    }
    if (!std::filesystem::is_regular_file(dll_path)) {
        last_error_ = "Plugin DLL path is not a regular file: " + dll_path.string();
        if (error) *error = last_error_;
        return false;
    }

    // Reject path traversal before loading.
    const auto file_name = dll_path.filename().string();
    if (file_name.find("..") != std::string::npos) {
        last_error_ = "Plugin DLL path contains traversal: " + dll_path.string();
        if (error) *error = last_error_;
        return false;
    }

    // Load with LOAD_LIBRARY_SEARCH_DEFAULT_DIRS to reduce DLL hijacking risk.
    const std::wstring wpath = dll_path.wstring();
    module_ = LoadLibraryExW(wpath.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module_) {
        const DWORD err = GetLastError();
        char buf[256] = {};
        FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr, err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), buf, sizeof(buf), nullptr);
        last_error_ = "LoadLibrary failed for " + dll_path.string() + ": " + buf;
        if (error) *error = last_error_;
        return false;
    }

    // Resolve the plugin's exported API table function.
    const auto get_api_table = reinterpret_cast<TD_GetPluginApiTableFn>(
        GetProcAddress(module_, "TD_GetPluginApiTable"));
    if (!get_api_table) {
        last_error_ = "Plugin DLL missing required export TD_GetPluginApiTable: " + dll_path.string();
        if (error) *error = last_error_;
        FreeLibrary(module_);
        module_ = nullptr;
        return false;
    }

    api_table_ = get_api_table();
    if (!api_table_) {
        last_error_ = "Plugin DLL returned null API table: " + dll_path.string();
        if (error) *error = last_error_;
        FreeLibrary(module_);
        module_ = nullptr;
        return false;
    }

    // Version compatibility check.
    if (api_table_->api_version != TD_PLUGIN_API_VERSION) {
        char expected[32], actual[32];
        std::snprintf(expected, sizeof(expected), "%u", TD_PLUGIN_API_VERSION);
        std::snprintf(actual, sizeof(actual), "%u", api_table_->api_version);
        last_error_ = "Plugin API version mismatch for " + dll_path.string() +
            ": engine expects " + expected + ", plugin provides " + actual;
        if (error) *error = last_error_;
        FreeLibrary(module_);
        module_ = nullptr;
        api_table_ = nullptr;
        return false;
    }

    dll_path_ = dll_path;
    last_error_.clear();
    if (error) error->clear();
    return true;
}

} // namespace Transdersal::Plugin
