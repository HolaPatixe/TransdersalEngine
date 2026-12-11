#include "CookManager.h"

#include <algorithm>
#include <filesystem>

namespace Transdersal::Assets::Cooking {

CookManager::CookManager() = default;

CookManager::~CookManager() = default;

std::string CookManager::AssetTypeForExtension(
    const std::filesystem::path& path) const {
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".obj" || ext == ".fbx" || ext == ".gltf" || ext == ".glb")
        return "mesh";
    if (ext == ".tga" || ext == ".bmp" || ext == ".png" || ext == ".jpg" ||
        ext == ".jpeg" || ext == ".dds" || ext == ".tif" || ext == ".tiff")
        return "texture";
    if (ext == ".tmat") return "material";
    if (ext == ".tscene") return "scene";
    if (ext == ".wav" || ext == ".mp3" || ext == ".ogg" || ext == ".flac")
        return "audio";
    return "unknown";
}

bool CookManager::CookDirectory(const std::filesystem::path& sourceDir,
    const std::filesystem::path& outputDir, CookManifest& manifest,
    std::string* error) {
    std::error_code ec;
    if (!std::filesystem::exists(sourceDir, ec)) {
        if (error) *error = "Source directory does not exist: " + sourceDir.string();
        return false;
    }
    std::filesystem::create_directories(outputDir, ec);

    for (const auto& entry : std::filesystem::recursive_directory_iterator(sourceDir, ec)) {
        if (!entry.is_regular_file()) continue;
        const auto& sourcePath = entry.path();
        std::string type = AssetTypeForExtension(sourcePath);
        if (type == "unknown") continue;

        std::string err;
        CookResult result;
        if (type == "mesh") {
            result = cooker_.CookMesh(sourcePath, outputDir, settings_, &err);
        } else if (type == "texture") {
            result = cooker_.CookTexture(sourcePath, outputDir, settings_, &err);
        } else if (type == "material") {
            result = cooker_.CookMaterial(sourcePath, outputDir, settings_, &err);
        } else if (type == "scene") {
            result = cooker_.CookScene(sourcePath, outputDir, settings_, &err);
        } else if (type == "audio") {
            result = cooker_.CookAudio(sourcePath, outputDir, settings_, &err);
        }

        if (result.success) {
            CookEntry entry;
            entry.assetId = result.sourceHash;
            entry.sourcePath = sourcePath;
            entry.cookedPath = result.cookedPath;
            entry.assetType = type;
            entry.sourceHash = result.sourceHash;
            entry.cookedHash = result.cookedHash;
            entry.uncompressedSize = result.uncompressedSize;
            entry.compressedSize = result.compressedSize;
            entry.compressed = result.compressed;
            entry.compression = settings_.compression;
            std::string relKey = result.cookedPath.filename().generic_string();
            manifest.entries[relKey] = entry;
            ++cookedCount_;
        } else {
            ++failedCount_;
            if (error) *error += "Failed to cook " + sourcePath.string() + ": " + err + "\n";
        }
    }
    return true;
}

bool CookManager::CookProject(const std::filesystem::path& sourceDir,
    const std::filesystem::path& outputDir,
    const std::filesystem::path& manifestPath,
    const CookSettings& settings, std::string* error) {
    cookedCount_ = 0;
    failedCount_ = 0;
    settings_ = settings;

    CookManifest manifest;
    manifest.version = 1;

    if (!CookDirectory(sourceDir, outputDir, manifest, error)) {
        return false;
    }

    if (!WriteCookManifest(manifestPath, manifest, error)) {
        return false;
    }

    if (error) error->clear();
    return true;
}

bool CookManager::VerifyCookedAssets(const CookManifest& manifest,
    std::string* error) const {
    for (const auto& [relKey, entry] : manifest.entries) {
        if (!std::filesystem::exists(entry.sourcePath)) {
            if (error) *error = "Source missing: " + entry.sourcePath.string();
            return false;
        }
        std::uint64_t currentHash = cooker_.ComputeFileHash(entry.sourcePath);
        if (currentHash != entry.sourceHash) {
            if (error) *error = "Source changed (hash mismatch): " +
                entry.sourcePath.string();
            return false;
        }
    }
    if (error) error->clear();
    return true;
}

} // namespace Transdersal::Assets::Cooking
