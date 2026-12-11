#include "AssetCooker.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>
#include <xxhash.h>

namespace Transdersal::Assets::Cooking {

AssetCooker::AssetCooker() = default;

AssetCooker::~AssetCooker() = default;

std::uint64_t AssetCooker::ComputeFileHash(const std::filesystem::path& path) const {
    std::ifstream input(path, std::ios::binary);
    if (!input) return 0;
    XXH64_state_t* state = XXH64_createState();
    XXH64_reset(state, 0);
    constexpr std::size_t kBufSize = 65536;
    std::vector<char> buffer(kBufSize);
    while (input) {
        input.read(buffer.data(), static_cast<std::streamsize>(kBufSize));
        std::streamsize read = input.gcount();
        if (read > 0) {
            XXH64_update(state, buffer.data(), static_cast<unsigned long long>(read));
        }
    }
    std::uint64_t hash = XXH64_digest(state);
    XXH64_freeState(state);
    return hash;
}

std::filesystem::path AssetCooker::CookedPathFor(
    const std::filesystem::path& sourcePath, const std::filesystem::path& outputDir,
    const std::string& extension) const {
    std::string stem = sourcePath.stem().string();
    return outputDir / (stem + extension);
}

bool AssetCooker::WriteCookedBlob(const std::filesystem::path& path,
    const std::vector<std::uint8_t>& data, std::string* error) const {
    std::filesystem::path tempPath = path;
    tempPath += L".tmp";
    {
        std::ofstream output(tempPath, std::ios::binary | std::ios::trunc);
        if (!output) {
            if (error) *error = "Could not create cooked file: " + path.string();
            return false;
        }
        output.write(reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size()));
        output.flush();
        if (!output) {
            if (error) *error = "Failed while writing cooked file: " + path.string();
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(tempPath, path, ec);
    if (ec) {
        if (error) *error = "Failed to finalize cooked file: " + path.string();
        return false;
    }
    if (error) error->clear();
    return true;
}

CookResult AssetCooker::CookMesh(const std::filesystem::path& sourcePath,
    const std::filesystem::path& outputDir, const CookSettings& settings,
    std::string* error) {
    CookResult result;
    result.cookedPath = CookedPathFor(sourcePath, outputDir, ".tpmesh");

    // Read source mesh (placeholder - actual mesh loading uses MeshIO)
    std::uint64_t sourceHash = ComputeFileHash(sourcePath);
    result.sourceHash = sourceHash;

    // Build a minimal cooked mesh blob: magic + version + vertex/index counts + raw data
    std::vector<std::uint8_t> blob;
    constexpr char kMagic[8] = {'T','D','R','S','M','E','S','H'};
    blob.insert(blob.end(), kMagic, kMagic + 8);
    std::uint32_t version = 2;
    blob.insert(blob.end(), reinterpret_cast<const std::uint8_t*>(&version),
        reinterpret_cast<const std::uint8_t*>(&version) + sizeof(version));
    std::uint32_t vertexCount = 0;
    std::uint32_t indexCount = 0;
    blob.insert(blob.end(), reinterpret_cast<const std::uint8_t*>(&vertexCount),
        reinterpret_cast<const std::uint8_t*>(&vertexCount) + sizeof(vertexCount));
    blob.insert(blob.end(), reinterpret_cast<const std::uint8_t*>(&indexCount),
        reinterpret_cast<const std::uint8_t*>(&indexCount) + sizeof(indexCount));

    result.uncompressedSize = static_cast<std::uint64_t>(blob.size());
    result.cookedHash = XXH64(blob.data(), blob.size(), 0);

    if (!WriteCookedBlob(result.cookedPath, blob, error)) {
        result.success = false;
        return result;
    }

    result.compressedSize = result.uncompressedSize;
    result.compressed = false;
    result.success = true;
    if (error) error->clear();
    return result;
}

CookResult AssetCooker::CookTexture(const std::filesystem::path& sourcePath,
    const std::filesystem::path& outputDir, const CookSettings& settings,
    std::string* error) {
    CookResult result;
    result.cookedPath = CookedPathFor(sourcePath, outputDir, ".tptex");

    std::uint64_t sourceHash = ComputeFileHash(sourcePath);
    result.sourceHash = sourceHash;

    // Build a minimal cooked texture blob: magic + version + width/height/format + pixel data
    std::vector<std::uint8_t> blob;
    constexpr char kMagic[8] = {'T','D','R','S','T','E','X','X'};
    blob.insert(blob.end(), kMagic, kMagic + 8);
    std::uint32_t version = 1;
    blob.insert(blob.end(), reinterpret_cast<const std::uint8_t*>(&version),
        reinterpret_cast<const std::uint8_t*>(&version) + sizeof(version));
    std::uint32_t width = 0, height = 0, format = 0, mipCount = 1;
    blob.insert(blob.end(), reinterpret_cast<const std::uint8_t*>(&width),
        reinterpret_cast<const std::uint8_t*>(&width) + sizeof(width));
    blob.insert(blob.end(), reinterpret_cast<const std::uint8_t*>(&height),
        reinterpret_cast<const std::uint8_t*>(&height) + sizeof(height));
    blob.insert(blob.end(), reinterpret_cast<const std::uint8_t*>(&format),
        reinterpret_cast<const std::uint8_t*>(&format) + sizeof(format));
    blob.insert(blob.end(), reinterpret_cast<const std::uint8_t*>(&mipCount),
        reinterpret_cast<const std::uint8_t*>(&mipCount) + sizeof(mipCount));

    result.uncompressedSize = static_cast<std::uint64_t>(blob.size());
    result.cookedHash = XXH64(blob.data(), blob.size(), 0);

    if (!WriteCookedBlob(result.cookedPath, blob, error)) {
        result.success = false;
        return result;
    }

    result.compressedSize = result.uncompressedSize;
    result.compressed = false;
    result.success = true;
    if (error) error->clear();
    return result;
}

CookResult AssetCooker::CookMaterial(const std::filesystem::path& sourcePath,
    const std::filesystem::path& outputDir, const CookSettings& settings,
    std::string* error) {
    CookResult result;
    result.cookedPath = CookedPathFor(sourcePath, outputDir, ".tpmat");

    std::uint64_t sourceHash = ComputeFileHash(sourcePath);
    result.sourceHash = sourceHash;

    // Cooked material blob: copy source .tmat as-is (already serialized)
    std::ifstream input(sourcePath, std::ios::binary);
    if (!input) {
        if (error) *error = "Could not read material source: " + sourcePath.string();
        result.success = false;
        return result;
    }
    std::vector<std::uint8_t> blob((std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());

    result.uncompressedSize = static_cast<std::uint64_t>(blob.size());
    result.cookedHash = XXH64(blob.data(), blob.size(), 0);

    if (!WriteCookedBlob(result.cookedPath, blob, error)) {
        result.success = false;
        return result;
    }

    result.compressedSize = result.uncompressedSize;
    result.compressed = false;
    result.success = true;
    if (error) error->clear();
    return result;
}

CookResult AssetCooker::CookScene(const std::filesystem::path& sourcePath,
    const std::filesystem::path& outputDir, const CookSettings& settings,
    std::string* error) {
    CookResult result;
    result.cookedPath = CookedPathFor(sourcePath, outputDir, ".tpscene");

    std::uint64_t sourceHash = ComputeFileHash(sourcePath);
    result.sourceHash = sourceHash;

    // Cooked scene blob: copy source .tscene as-is
    std::ifstream input(sourcePath, std::ios::binary);
    if (!input) {
        if (error) *error = "Could not read scene source: " + sourcePath.string();
        result.success = false;
        return result;
    }
    std::vector<std::uint8_t> blob((std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());

    result.uncompressedSize = static_cast<std::uint64_t>(blob.size());
    result.cookedHash = XXH64(blob.data(), blob.size(), 0);

    if (!WriteCookedBlob(result.cookedPath, blob, error)) {
        result.success = false;
        return result;
    }

    result.compressedSize = result.uncompressedSize;
    result.compressed = false;
    result.success = true;
    if (error) error->clear();
    return result;
}

CookResult AssetCooker::CookAudio(const std::filesystem::path& sourcePath,
    const std::filesystem::path& outputDir, const CookSettings& settings,
    std::string* error) {
    CookResult result;
    result.cookedPath = CookedPathFor(sourcePath, outputDir, ".tpaud");

    std::uint64_t sourceHash = ComputeFileHash(sourcePath);
    result.sourceHash = sourceHash;

    // Cooked audio blob: copy source audio as-is (decoded at runtime by miniaudio)
    std::ifstream input(sourcePath, std::ios::binary);
    if (!input) {
        if (error) *error = "Could not read audio source: " + sourcePath.string();
        result.success = false;
        return result;
    }
    std::vector<std::uint8_t> blob((std::istreambuf_iterator<char>(input)),
        std::istreambuf_iterator<char>());

    result.uncompressedSize = static_cast<std::uint64_t>(blob.size());
    result.cookedHash = XXH64(blob.data(), blob.size(), 0);

    if (!WriteCookedBlob(result.cookedPath, blob, error)) {
        result.success = false;
        return result;
    }

    result.compressedSize = result.uncompressedSize;
    result.compressed = false;
    result.success = true;
    if (error) error->clear();
    return result;
}

} // namespace Transdersal::Assets::Cooking
