#pragma once

#include "CookManifest.h"
#include "AssetCooker.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Transdersal::Assets::Cooking {

// CookManager orchestrates cooking an entire project directory.
// It scans source assets, cooks each one, and writes a cook manifest.
class CookManager {
public:
    CookManager();
    ~CookManager();

    CookManager(const CookManager&) = delete;
    CookManager& operator=(const CookManager&) = delete;

    // Cooks all assets found in sourceDir, writing cooked output to outputDir
    // and a cook manifest to manifestPath.
    bool CookProject(const std::filesystem::path& sourceDir,
        const std::filesystem::path& outputDir,
        const std::filesystem::path& manifestPath,
        const CookSettings& settings, std::string* error = nullptr);

    // Verifies that all entries in a cook manifest still match their
    // source files (hash-based change detection).
    bool VerifyCookedAssets(const CookManifest& manifest,
        std::string* error = nullptr) const;

    // Returns the last cook result summary.
    std::uint64_t CookedCount() const noexcept { return cookedCount_; }
    std::uint64_t FailedCount() const noexcept { return failedCount_; }

private:
    CookSettings settings_;
    AssetCooker cooker_;
    std::uint64_t cookedCount_ = 0;
    std::uint64_t failedCount_ = 0;

    bool CookDirectory(const std::filesystem::path& sourceDir,
        const std::filesystem::path& outputDir, CookManifest& manifest,
        std::string* error);
    std::string AssetTypeForExtension(const std::filesystem::path& path) const;
};

} // namespace Transdersal::Assets::Cooking
