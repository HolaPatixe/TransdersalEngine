#include "TpakArchive.h"

#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Transdersal::Assets::Cooking {

struct TpakArchive::Impl {
    std::filesystem::path path;
    std::vector<TpakEntry> entries;
    bool loaded = false;
};

TpakArchive::TpakArchive() = default;

TpakArchive::~TpakArchive() {
    Close();
}

TpakArchive::TpakArchive(TpakArchive&& other) noexcept
    : impl_(other.impl_), isOpen_(other.isOpen_), entryCount_(other.entryCount_) {
    other.impl_ = nullptr;
    other.isOpen_ = false;
    other.entryCount_ = 0;
}

TpakArchive& TpakArchive::operator=(TpakArchive&& other) noexcept {
    if (this != &other) {
        Close();
        impl_ = other.impl_;
        isOpen_ = other.isOpen_;
        entryCount_ = other.entryCount_;
        other.impl_ = nullptr;
        other.isOpen_ = false;
        other.entryCount_ = 0;
    }
    return *this;
}

bool TpakArchive::Open(const std::filesystem::path& path, std::string* error) {
    Close();

    impl_ = new Impl();
    impl_->path = path;
    impl_->loaded = false;
    isOpen_ = false;
    entryCount_ = 0;

    if (error) *error = "TpakArchive reading not yet implemented (stub).";
    return false;
}

void TpakArchive::Close() noexcept {
    if (impl_) {
        delete impl_;
        impl_ = nullptr;
    }
    isOpen_ = false;
    entryCount_ = 0;
}

std::vector<std::string> TpakArchive::ListEntries() const {
    if (!impl_) return {};
    return {};
}

bool TpakArchive::ReadEntry(const std::string& name,
    std::vector<std::uint8_t>& outData, std::string* error) const {
    if (error) *error = "TpakArchive not implemented.";
    return false;
}

std::uint64_t TpakArchive::ReadEntry(const std::string& name, std::uint8_t* outData,
    std::uint64_t bufferSize, std::string* error) const {
    if (error) *error = "TpakArchive not implemented.";
    return 0;
}

std::shared_ptr<TpakEntry> TpakArchive::EntryInfo(const std::string& name) const {
    if (!impl_) return nullptr;
    return nullptr;
}

} // namespace Transdersal::Assets::Cooking
