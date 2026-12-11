#include "IncludeResolver.h"

#include <algorithm>

namespace Transdersal::Scripting::Modules {

bool IncludeResolver::Resolve(const std::string& includePath, const std::filesystem::path& currentFile,
    ResolvedModule& out, std::string* error) {
    out = ResolvedModule{};
    out.originalPath = includePath;

    auto ns = DetectNamespace(includePath);
    out.namespace_ = ns;

    std::filesystem::path searchPath;

    switch (ns) {
    case IncludeNamespace::Content: {
        std::string relPath = includePath.substr(8);
        searchPath = contentRoot_ / std::filesystem::u8path(relPath);
        break;
    }
    case IncludeNamespace::Plugin: {
        std::string relPath = includePath.substr(7);
        auto slashPos = relPath.find('/');
        if (slashPos == std::string::npos) {
            if (error) *error = "Invalid plugin include path: " + includePath;
            return false;
        }
        out.pluginName = relPath.substr(0, slashPos);
        std::string scriptPath = relPath.substr(slashPos + 1);
        searchPath = pluginRoot_ / out.pluginName / "Scripts" / std::filesystem::u8path(scriptPath);
        out.isPlugin = true;
        break;
    }
    case IncludeNamespace::Local: {
        searchPath = currentFile.parent_path() / std::filesystem::u8path(includePath);
        break;
    }
    }

    std::vector<std::filesystem::path> candidates;
    candidates.push_back(searchPath);
    candidates.push_back(searchPath.replace_extension(".tsl"));
    candidates.push_back(searchPath.replace_extension(""));

    std::filesystem::path found;
    for (const auto& cand : candidates) {
        if (std::filesystem::exists(cand)) {
            found = cand;
            break;
        }
    }

    if (found.empty()) {
        if (error) *error = "Module not found: " + includePath;
        return false;
    }

    out.resolvedPath = NormalizePath(found);

    if (HasCycle(out.resolvedPath)) {
        if (error) *error = "Circular include detected: " + includePath;
        return false;
    }

    if (error) error->clear();
    return true;
}

bool IncludeResolver::IsLoaded(const std::filesystem::path& path) const noexcept {
    return loadedModules_.count(path) > 0;
}

void IncludeResolver::MarkLoaded(const std::filesystem::path& path) noexcept {
    loadedModules_.insert(path);
}

bool IncludeResolver::HasCycle(const std::filesystem::path& path) const noexcept {
    for (const auto& p : resolutionStack_) {
        if (p == path) return true;
    }
    return false;
}

void IncludeResolver::PushResolutionStack(const std::filesystem::path& path) noexcept {
    resolutionStack_.push_back(path);
}

void IncludeResolver::PopResolutionStack() noexcept {
    if (!resolutionStack_.empty()) resolutionStack_.pop_back();
}

void IncludeResolver::Clear() noexcept {
    loadedModules_.clear();
    resolutionStack_.clear();
}

IncludeNamespace IncludeResolver::DetectNamespace(const std::string& path) const noexcept {
    if (path.rfind("content/", 0) == 0) return IncludeNamespace::Content;
    if (path.rfind("plugin/", 0) == 0) return IncludeNamespace::Plugin;
    return IncludeNamespace::Local;
}

std::filesystem::path IncludeResolver::NormalizePath(const std::filesystem::path& path) const noexcept {
    std::error_code ec;
    return std::filesystem::weakly_canonical(path, ec);
}

} // namespace Transdersal::Scripting::Modules
