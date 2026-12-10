#pragma once

#include "../Core/ModuleApi.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Transdersal {
struct TextureImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;
};
}

namespace Transdersal::Assets {
class TD_ASSETS_API TextureIO {
public:
    static bool LoadImageFile(const std::filesystem::path& path, TextureImage& image, std::string* error = nullptr);
};
}
