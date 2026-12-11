#pragma once

#include "Core/Types.h"
#include "CookManifest.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Transdersal::Assets::Cooking {

// Configuration for how an individual asset is cooked.
struct CookSettings {
    std::string compression = "zstd";   // "zlib", "zstd", "lz4", or "none"
    int compressionLevel = 3;           // 1-9 for zlib/zstd, 1-12 for lz4
    bool generateMips = true;
    bool optimizeMesh = true;
    bool generateTangents = true;
};

// Results of cooking a single asset.
struct CookResult {
    bool success = false;
    std::string error;
    std::uint64_t sourceHash = 0;
    std::uint64_t cookedHash = 0;
    std::uint64_t uncompressedSize = 0;
    std::uint64_t compressedSize = 0;
    bool compressed = false;
    std::string compression;
    std::filesystem::path cookedPath;
};

// AssetCooker cooks individual asset files into cooked binary format
// suitable for packaging into a .tpak archive.
class AssetCooker {
public:
    AssetCooker();
    ~AssetCooker();

    AssetCooker(const AssetCooker&) = delete;
    AssetCooker& operator=(const AssetCooker&) = delete;

    // Cooks a mesh asset (.obj, .fbx, .gltf, etc.) into a .tpmesh blob.
    CookResult CookMesh(const std::filesystem::path& sourcePath,
        const std::filesystem::path& outputDir, const CookSettings& settings,
        std::string* error = nullptr);

    // Cooks a texture asset (.tga, .bmp, .png, etc.) into a compressed texture blob.
    CookResult CookTexture(const std::filesystem::path& sourcePath,
        const std::filesystem::path& outputDir, const CookSettings& settings,
        std::string* error = nullptr);

    // Cooks a material asset (.tmat) into a cooked blob.
    CookResult CookMaterial(const std::filesystem::path& sourcePath,
        const std::filesystem::path& outputDir, const CookSettings& settings,
        std::string* error = nullptr);

    // Cooks a scene asset (.tscene) into a cooked blob.
    CookResult CookScene(const std::filesystem::path& sourcePath,
        const std::filesystem::path& outputDir, const CookSettings& settings,
        std::string* error = nullptr);

    // Cooks an audio asset (.wav, .mp3, .ogg) into a cooked blob.
    CookResult CookAudio(const std::filesystem::path& sourcePath,
        const std::filesystem::path& outputDir, const CookSettings& settings,
        std::string* error = nullptr);

    // Computes xxHash64 of a file. Public for use by CookManager.
    std::uint64_t ComputeFileHash(const std::filesystem::path& path) const;

private:
    std::filesystem::path CookedPathFor(const std::filesystem::path& sourcePath,
        const std::filesystem::path& outputDir, const std::string& extension) const;
    bool WriteCookedBlob(const std::filesystem::path& path,
        const std::vector<std::uint8_t>& data, std::string* error) const;
};

} // namespace Transdersal::Assets::Cooking
