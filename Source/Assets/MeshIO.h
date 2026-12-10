#pragma once

#include "Mesh.h"
#include "../Core/ModuleApi.h"
#include <filesystem>
#include <string>

namespace Transdersal::Assets {
class TD_ASSETS_API MeshIO {
public:
    // OBJ supports polygon faces, positive/negative indices, normals and vertex colors.
    static bool ReadObj(const std::filesystem::path& path, MeshData& mesh, std::string* error = nullptr);
    // Assimp-backed interchange import; OBJ continues through the compatibility parser.
    static bool ReadModel(const std::filesystem::path& path, MeshData& mesh, std::string* error = nullptr);
    static bool WriteObj(const std::filesystem::path& path, const MeshData& mesh, std::string* error = nullptr);

    // Versioned little-endian Transdersal format; preserves the complete GPU vertex layout.
    static bool ReadTMesh(const std::filesystem::path& path, MeshData& mesh, std::string* error = nullptr);
    static bool WriteTMesh(const std::filesystem::path& path, const MeshData& mesh, std::string* error = nullptr);
};
}
