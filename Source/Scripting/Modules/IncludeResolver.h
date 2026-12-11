#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Transdersal::Scripting::Modules {

enum class IncludeNamespace : std::uint8_t {
    Local,
    Content,
    Plugin
};

struct ResolvedModule {
    IncludeNamespace namespace_ = IncludeNamespace::Local;
    std::filesystem::path resolvedPath;
    std::string originalPath;
    bool isPlugin = false;
    std::string pluginName;
};

class IncludeResolver {
public:
    IncludeResolver() = default;
    ~IncludeResolver() = default;

    void SetContentRoot(const std::filesystem::path& contentRoot) noexcept;
    void SetPluginRoot(const std::filesystem::path& pluginRoot) noexcept;

    bool Resolve(const std::string& includePath, const std::filesystem::path& currentFile,
        ResolvedModule& out, std::string* error = nullptr);

    bool IsLoaded(const std::filesystem::path& path) const noexcept;
    void MarkLoaded(const std::filesystem::path& path) noexcept;
    bool HasCycle(const std::filesystem::path& path) const noexcept;
    void PushResolutionStack(const std::filesystem::path& path) noexcept;
    void PopResolutionStack() noexcept;
    void Clear() noexcept;

private:
    std::filesystem::path contentRoot_;
    std::filesystem::path pluginRoot_;
    std::unordered_set<std::filesystem::path> loadedModules_;
    std::vector<std::filesystem::path> resolutionStack_;

    IncludeNamespace DetectNamespace(const std::string& path) const noexcept;
    std::filesystem::path NormalizePath(const std::filesystem::path& path) const noexcept;
};

} // namespace Transdersal::Scripting::Modules
