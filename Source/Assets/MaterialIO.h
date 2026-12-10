#pragma once

#include "Material.h"
#include "../Core/ModuleApi.h"
#include <filesystem>
#include <string>

namespace Transdersal::Assets {
class TD_ASSETS_API MaterialIO {
public:
    static bool Save(const std::filesystem::path& path, const MaterialData& material, std::string* error = nullptr);
    static bool Load(const std::filesystem::path& path, MaterialData& material, std::string* error = nullptr);
    static bool LoadResolved(const std::filesystem::path& projectRoot, const std::filesystem::path& relativePath,
        MaterialData& material, std::string* error = nullptr);
};
}
