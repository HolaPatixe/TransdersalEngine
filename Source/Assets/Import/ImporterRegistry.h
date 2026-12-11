#pragma once

#include "Core/Types.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace Transdersal::Assets::Import {

// Function signature for an importer callback.
// Returns true on success, false on failure with error message.
using ImporterFn = std::function<bool(const std::filesystem::path& source,
    const std::filesystem::path& output, std::string* error)>;

// ImporterRegistry maps file extensions to importer callbacks.
// Multiple importers can be registered for the same extension; the
// first one that returns true wins.
class ImporterRegistry {
public:
    ImporterRegistry();
    ~ImporterRegistry();

    ImporterRegistry(const ImporterRegistry&) = delete;
    ImporterRegistry& operator=(const ImporterRegistry&) = delete;

    // Registers an importer for a file extension (e.g., ".obj", ".tga").
    // Returns true if registered, false if extension already registered.
    bool Register(const std::string& extension, ImporterFn importer);

    // Looks up the importer for a file extension. Returns nullptr if none.
    ImporterFn Lookup(const std::filesystem::path& path) const;

    // Returns all registered extensions.
    std::vector<std::string> Extensions() const;

    // Returns true if any importer is registered for the extension.
    bool HasImporter(const std::filesystem::path& path) const;

private:
    std::map<std::string, ImporterFn> importers_;
};

} // namespace Transdersal::Assets::Import
