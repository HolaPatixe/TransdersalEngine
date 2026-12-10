#pragma once

#include "../Core/Types.h"
#include "MaterialGraph.h"
#include <cstdint>
#include <string>
#include <unordered_map>

namespace Transdersal {
struct MaterialData {
    std::string name = "DefaultMaterial";
    Vec4 baseColor{0.72f, 0.76f, 0.74f, 1.0f};
    float metallic = 0.05f;
    float roughness = 0.55f;
    float ambientOcclusion = 1.0f;
    Vec3 emissiveColor{0.0f, 0.0f, 0.0f};
    float emissiveIntensity = 0.0f;
    float opacity = 1.0f;
    bool twoSided = false;
    std::string shader = "StandardPBR";
    // Texture channels. An empty path means "channel unused" and the scalar
    // property stays in effect, so a missing texture never breaks rendering.
    std::string albedoTexture;
    std::string normalTexture;
    std::string roughnessTexture;
    std::string metallicTexture;
    std::string aoTexture;
    std::string emissiveTexture;
    // UV transform applied to every texture channel (defaults are neutral).
    Vec2 uvTiling{1.0f, 1.0f};
    Vec2 uvOffset{0.0f, 0.0f};

    // Graph-based material. When useGraph is true, the surface properties are
    // produced by MaterialGraph::graph and compiled to a pixel shader; the
    // planar fields above act as defaults / fallbacks.
    bool useGraph = false;
    Assets::MaterialGraph graph;
    // Editor-only preview mesh selection: Plane=0, Cube=1, Sphere=2, Cylinder=3.
    std::uint8_t previewPrimitive = 2;
    // A material instance references a parent .tmat and stores only parameter
    // overrides. The runtime resolves it without copying the parent's graph.
    bool isMaterialInstance = false;
    std::string parentMaterial;
    // Per-material overrides for exposed graph parameters (name -> value).
    std::unordered_map<std::string, Vec4> graphParameterValues;
    // Per-material overrides for graph TextureSample node texture paths (node id as string -> path).
    std::unordered_map<std::string, std::string> graphTextureValues;
    // Runtime/editor-only resolved material-instance state. Save serializes
    // only the override maps for an instance asset.
    std::unordered_map<std::string, Vec4> instanceParameterOverrides;
    std::unordered_map<std::string, std::string> instanceTextureOverrides;
    std::unordered_map<std::string, Vec4> inheritedGraphParameterValues;
    std::unordered_map<std::string, std::string> inheritedGraphTextureValues;
};
}
