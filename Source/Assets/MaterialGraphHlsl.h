#pragma once

#include "../Assets/MaterialGraph.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace Transdersal::Assets {

// Describes a texture slot assigned to a graph TextureSample node.
struct GraphTextureBinding {
    std::uint64_t nodeId = 0;
    std::uint32_t textureSlot = 0;   // register t6 + textureSlot
    std::uint32_t samplerSlot = 0;   // register s3 + samplerSlot
    std::string texturePath;
};

// Describes an exposed scalar/vector parameter bound to the graph cbuffer.
struct GraphParameterBinding {
    std::uint64_t parameterId = 0;
    std::string name;
    GraphPinType type = GraphPinType::Float;
    std::uint32_t cbufferIndex = 0;  // index into float4 array in b3
    float defaultValue[4]{0.0f, 0.0f, 0.0f, 0.0f};
    int defaultCount = 1;
};

// Result of HLSL generation.
struct GeneratedMaterialShader {
    std::string hlsl;                  // complete pixel shader source
    std::string error;                 // validation / generation diagnostic
    std::vector<GraphTextureBinding> textureBindings; // deterministic slot assignment
    std::vector<GraphParameterBinding> parameterBindings;
    std::uint64_t graphHash = 0;       // hash of graph state affecting generated code
};

// Generates a complete DirectX 11 pixel shader source implementing the PBR
// lighting model (mirroring Viewport.hlsl MeshPS) whose surface properties are
// evaluated by the supplied material graph. Returns empty hlsl on failure.
TD_ASSETS_API GeneratedMaterialShader GenerateMaterialShaderHlsl(const MaterialGraph& graph);

// Hash of the graph content that affects generated shader code, for cache keying.
TD_ASSETS_API std::uint64_t HashGraphForShader(const MaterialGraph& graph);

} // namespace Transdersal::Assets
