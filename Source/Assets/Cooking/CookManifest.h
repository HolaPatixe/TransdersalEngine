#pragma once

#include "Core/Types.h"
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace Transdersal::Assets::Cooking {

// A single entry in the cook manifest describing one cooked asset.
struct CookEntry {
    std::uint64_t assetId = 0;
    std::filesystem::path sourcePath;
    std::filesystem::path cookedPath;
    std::string assetType;       // "mesh", "texture", "material", "scene", "audio"
    std::uint64_t sourceHash = 0;   // xxHash of source file
    std::uint64_t cookedHash = 0;   // xxHash of cooked file
    std::uint64_t uncompressedSize = 0;
    std::uint64_t compressedSize = 0;
    bool compressed = false;
    std::string compression;     // "zlib", "zstd", "lz4", or "none"
};

// Versioned cook manifest describing all cooked assets in a project.
struct CookManifest {
    std::uint32_t version = 1;
    std::string engineVersion;
    std::map<std::string, CookEntry> entries;  // keyed by cooked path (relative)
};

// Serializes a cook manifest to a text file.
bool WriteCookManifest(const std::filesystem::path& path,
    const CookManifest& manifest, std::string* error = nullptr);

// Deserializes a cook manifest from a text file.
bool ReadCookManifest(const std::filesystem::path& path,
    CookManifest& manifest, std::string* error = nullptr);

} // namespace Transdersal::Assets::Cooking
