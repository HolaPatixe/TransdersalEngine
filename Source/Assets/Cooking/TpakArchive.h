#pragma once

#include "Core/Types.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Transdersal::Assets::Cooking {

// Opaque handle to an open .tpak archive entry.
struct TpakEntry {
    std::string name;
    std::uint64_t uncompressedSize = 0;
    std::uint64_t compressedSize = 0;
    bool compressed = false;
    std::string compression;  // "zlib", "zstd", "lz4", or "none"
};

// A .tpak archive is a ZIP container (via minizip-ng) holding cooked assets.
// Supports reading entries and listing the archive contents.
class TpakArchive {
public:
    TpakArchive();
    ~TpakArchive();

    TpakArchive(const TpakArchive&) = delete;
    TpakArchive& operator=(const TpakArchive&) = delete;
    TpakArchive(TpakArchive&&) noexcept;
    TpakArchive& operator=(TpakArchive&&) noexcept;

    // Opens an existing .tpak archive for reading.
    bool Open(const std::filesystem::path& path, std::string* error = nullptr);

    // Closes the archive.
    void Close() noexcept;

    bool IsOpen() const noexcept { return isOpen_; }

    // Returns the number of entries in the archive.
    std::uint64_t EntryCount() const noexcept { return entryCount_; }

    // Lists all entry names in the archive.
    std::vector<std::string> ListEntries() const;

    // Reads an entry's full contents into a byte vector.
    bool ReadEntry(const std::string& name,
        std::vector<std::uint8_t>& outData, std::string* error = nullptr) const;

    // Reads an entry into a pre-allocated buffer. Returns bytes read.
    std::uint64_t ReadEntry(const std::string& name, std::uint8_t* outData,
        std::uint64_t bufferSize, std::string* error = nullptr) const;

    // Returns metadata for an entry, or nullopt if not found.
    std::shared_ptr<TpakEntry> EntryInfo(const std::string& name) const;

private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool isOpen_ = false;
    std::uint64_t entryCount_ = 0;
};

} // namespace Transdersal::Assets::Cooking
