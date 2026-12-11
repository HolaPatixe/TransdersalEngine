#include "CookManifest.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace Transdersal::Assets::Cooking {
namespace {

std::string Trim(std::string s) noexcept {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

bool ReadKeyValue(std::istringstream& row, std::string& key, std::string& value) {
    std::string token;
    if (!(row >> token)) return false;
    key = token;
    std::getline(row, value);
    value = Trim(value);
    // Remove leading '=' if present
    if (!value.empty() && value[0] == '=') value = Trim(value.substr(1));
    return true;
}

} // namespace

bool WriteCookManifest(const std::filesystem::path& path,
    const CookManifest& manifest, std::string* error) {
    std::filesystem::path tempPath = path;
    tempPath += L".tmp";
    {
        std::ofstream output(tempPath, std::ios::trunc);
        output.imbue(std::locale::classic());
        if (!output) {
            if (error) *error = "Could not create cook manifest: " + path.string();
            return false;
        }
        output << std::setprecision(7)
            << "TRANSDERSAL_COOK_MANIFEST 1\n"
            << "engine_version " << manifest.engineVersion << '\n';
        for (const auto& [relPath, entry] : manifest.entries) {
            output << "entry " << relPath << '\n';
            output << "  asset_id " << entry.assetId << '\n';
            output << "  source_path " << entry.sourcePath.generic_string() << '\n';
            output << "  cooked_path " << entry.cookedPath.generic_string() << '\n';
            output << "  asset_type " << entry.assetType << '\n';
            output << "  source_hash " << entry.sourceHash << '\n';
            output << "  cooked_hash " << entry.cookedHash << '\n';
            output << "  uncompressed_size " << entry.uncompressedSize << '\n';
            output << "  compressed_size " << entry.compressedSize << '\n';
            output << "  compressed " << (entry.compressed ? 1 : 0) << '\n';
            output << "  compression " << entry.compression << '\n';
        }
        output.flush();
        if (!output) {
            if (error) *error = "Failed while writing cook manifest: " + path.string();
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(tempPath, path, ec);
    if (ec) {
        if (error) *error = "Failed to finalize cook manifest: " + path.string();
        return false;
    }
    if (error) error->clear();
    return true;
}

bool ReadCookManifest(const std::filesystem::path& path,
    CookManifest& manifest, std::string* error) {
    manifest = CookManifest{};
    if (!std::filesystem::exists(path)) {
        if (error) *error = "Cook manifest does not exist: " + path.string();
        return false;
    }
    std::ifstream input(path);
    input.imbue(std::locale::classic());
    if (!input) {
        if (error) *error = "Could not open cook manifest: " + path.string();
        return false;
    }
    std::string line;
    std::string currentEntry;
    while (std::getline(input, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        std::string key, value;
        if (!ReadKeyValue(row, key, value)) continue;
        if (key == "TRANSDERSAL_COOK_MANIFEST") {
            // header line, skip version parsing for now
        } else if (key == "engine_version") {
            manifest.engineVersion = value;
        } else if (key == "entry") {
            currentEntry = value;
            manifest.entries[currentEntry] = CookEntry{};
            manifest.entries[currentEntry].cookedPath = std::filesystem::u8path(value);
        } else if (key == "asset_id" && !currentEntry.empty()) {
            manifest.entries[currentEntry].assetId = std::stoull(value);
        } else if (key == "source_path" && !currentEntry.empty()) {
            manifest.entries[currentEntry].sourcePath = std::filesystem::u8path(value);
        } else if (key == "cooked_path" && !currentEntry.empty()) {
            manifest.entries[currentEntry].cookedPath = std::filesystem::u8path(value);
        } else if (key == "asset_type" && !currentEntry.empty()) {
            manifest.entries[currentEntry].assetType = value;
        } else if (key == "source_hash" && !currentEntry.empty()) {
            manifest.entries[currentEntry].sourceHash = std::stoull(value);
        } else if (key == "cooked_hash" && !currentEntry.empty()) {
            manifest.entries[currentEntry].cookedHash = std::stoull(value);
        } else if (key == "uncompressed_size" && !currentEntry.empty()) {
            manifest.entries[currentEntry].uncompressedSize = std::stoull(value);
        } else if (key == "compressed_size" && !currentEntry.empty()) {
            manifest.entries[currentEntry].compressedSize = std::stoull(value);
        } else if (key == "compressed" && !currentEntry.empty()) {
            manifest.entries[currentEntry].compressed = (value == "1");
        } else if (key == "compression" && !currentEntry.empty()) {
            manifest.entries[currentEntry].compression = value;
        }
    }
    if (error) error->clear();
    return true;
}

} // namespace Transdersal::Assets::Cooking
