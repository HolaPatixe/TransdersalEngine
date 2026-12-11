#include "ImporterRegistry.h"

#include <algorithm>
#include <cctype>

namespace Transdersal::Assets::Import {

ImporterRegistry::ImporterRegistry() = default;

ImporterRegistry::~ImporterRegistry() = default;

bool ImporterRegistry::Register(const std::string& extension, ImporterFn importer) {
    if (!importer) return false;
    std::string ext = extension;
    std::transform(ext.begin(), ext.end(), ext.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (importers_.find(ext) != importers_.end()) return false;
    importers_[ext] = std::move(importer);
    return true;
}

ImporterFn ImporterRegistry::Lookup(const std::filesystem::path& path) const {
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    auto it = importers_.find(ext);
    if (it == importers_.end()) return nullptr;
    return it->second;
}

std::vector<std::string> ImporterRegistry::Extensions() const {
    std::vector<std::string> result;
    result.reserve(importers_.size());
    for (const auto& [ext, _] : importers_) {
        result.push_back(ext);
    }
    return result;
}

bool ImporterRegistry::HasImporter(const std::filesystem::path& path) const {
    return Lookup(path) != nullptr;
}

} // namespace Transdersal::Assets::Import
