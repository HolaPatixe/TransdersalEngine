#pragma once

#include "../Core/Types.h"
#include "../Core/ModuleApi.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Transdersal::Assets {

enum class GraphPinType : std::uint8_t {
    Invalid = 0,
    Float,      // scalar
    Float2,     // two components
    Float3,     // three components / color
    Float4,     // four components / color with alpha
    Color4,     // four components / color with alpha (color semantic)
    Texture2D,  // texture resource reference
    UV,         // texture coordinate (Float2 with UV semantic)
    Boolean,    // boolean value
    Sampler     // sampler-state reference
};

inline const char* GraphPinTypeName(GraphPinType type) noexcept {
    switch (type) {
    case GraphPinType::Float: return "Float";
    case GraphPinType::Float2: return "Float2";
    case GraphPinType::Float3: return "Float3";
    case GraphPinType::Float4: return "Float4";
    case GraphPinType::Color4: return "Color";
    case GraphPinType::Texture2D: return "Texture2D";
    case GraphPinType::UV: return "UV";
    case GraphPinType::Boolean: return "Boolean";
    case GraphPinType::Sampler: return "Sampler";
    default: return "Invalid";
    }
}

inline bool GraphPinIsCompatible(GraphPinType a, GraphPinType b) noexcept {
    if (a == b) return true;
    // UV carries Float2 data. Numeric pins can broadcast or truncate during HLSL generation.
    if ((a == GraphPinType::UV && b == GraphPinType::Float2) ||
        (a == GraphPinType::Float2 && b == GraphPinType::UV)) return true;
    const auto numeric = [](GraphPinType type) {
        return type == GraphPinType::Float || type == GraphPinType::Float2 ||
            type == GraphPinType::Float3 || type == GraphPinType::Float4 || type == GraphPinType::Color4;
    };
    if (numeric(a) && numeric(b)) return true;
    return false;
}

inline std::size_t GraphPinComponentCount(GraphPinType type) noexcept {
    switch (type) {
    case GraphPinType::Float: return 1;
    case GraphPinType::Boolean: return 1;
    case GraphPinType::Float2:
    case GraphPinType::UV: return 2;
    case GraphPinType::Float3: return 3;
    case GraphPinType::Float4:
    case GraphPinType::Color4: return 4;
    default: return 0;
    }
}

struct GraphPin {
    std::uint64_t id = 0;
    std::string name;
    GraphPinType type = GraphPinType::Invalid;
    bool isOutput = false;
    std::uint64_t nodeId = 0;
    float defaultValue[4]{0.0f, 0.0f, 0.0f, 0.0f};
    int defaultCount = 1;
    std::uint32_t rawTypeValue = 0; // Unknown future pin type id, retained for round-trip safety.
};

struct GraphLink {
    std::uint64_t id = 0;
    std::uint64_t outputNodeId = 0;
    std::uint64_t outputPinId = 0;
    std::uint64_t inputNodeId = 0;
    std::uint64_t inputPinId = 0;
};

struct GraphExposedParameter {
    std::uint64_t id = 0;
    std::string name;
    GraphPinType type = GraphPinType::Float;
    float defaultValue[4]{0.0f, 0.0f, 0.0f, 0.0f};
    int defaultCount = 1;
    std::string tooltip;
    std::uint32_t rawTypeValue = 0;
};

struct GraphNode {
    std::uint64_t id = 0;
    std::string type;      // registered node type name, e.g. "FloatConstant"
    std::string label;     // human readable label
    Vec2 position{0.0f, 0.0f};
    std::vector<GraphPin> inputs;
    std::vector<GraphPin> outputs;
    // Node-specific parameter storage (simple scalar/vector params).
    float params[4]{0.0f, 0.0f, 0.0f, 0.0f};
    int paramCount = 1;
    std::string stringParam; // e.g. texture path for TextureSample
    std::uint32_t version = 1;
    std::vector<std::string> preservedData; // Unknown node-specific records kept for forward-compatible round trips.
};

struct MaterialGraph {
    std::uint32_t version = 1;
    std::vector<GraphNode> nodes;
    std::vector<GraphLink> links;
    std::vector<GraphExposedParameter> exposedParameters;
    std::string generator = "Transdersal Material Graph 1";
    std::vector<std::string> preservedData; // Unknown graph-level records kept for forward-compatible round trips.
};

struct GraphValidationError {
    std::uint64_t nodeId = 0;
    std::uint64_t pinId = 0;
    std::string message;
};

struct GraphValidationResult {
    bool valid = false;
    std::vector<GraphValidationError> errors;
    std::vector<GraphValidationError> warnings;
};

// Registered description of a built-in node type.
struct GraphNodeTypeDescriptor {
    std::string typeName;
    std::string label;
    std::vector<std::pair<std::string, GraphPinType>> inputPins;
    std::vector<std::pair<std::string, GraphPinType>> outputPins;
    float defaultParams[4]{0.0f, 0.0f, 0.0f, 0.0f};
    int defaultParamCount = 1;
    bool hasStringParam = false;
    std::uint32_t version = 1;
};

// Returns the registry of built-in node types.
TD_ASSETS_API const std::vector<GraphNodeTypeDescriptor>& GetBuiltInNodeTypes();

// Looks up a node type descriptor by name. Returns nullptr when not found.
TD_ASSETS_API const GraphNodeTypeDescriptor* FindNodeType(const std::string& typeName);

// Generates a unique node id within the graph.
TD_ASSETS_API std::uint64_t AllocateNodeId(const MaterialGraph& graph);

// Generates a unique pin id for a node.
TD_ASSETS_API std::uint64_t AllocatePinId(const GraphNode& node);

// Builds a node instance from a registered type with fresh ids and its declared pins.
TD_ASSETS_API GraphNode CreateGraphNode(const GraphNodeTypeDescriptor& descriptor,
    const MaterialGraph& graph, const Vec2& position);

// Generates a unique link id within the graph.
TD_ASSETS_API std::uint64_t AllocateLinkId(const MaterialGraph& graph);

// Validates the graph structure and connections.
TD_ASSETS_API GraphValidationResult ValidateGraph(const MaterialGraph& graph);
// Dependency-first node order for the single Material Output. Unused nodes are omitted.
TD_ASSETS_API std::vector<std::uint64_t> GetMaterialOutputDependencies(const MaterialGraph& graph);
// Tests whether adding outputNode -> inputNode would create a dependency cycle.
// A nonzero inputPinToReplace is excluded from the existing graph first.
TD_ASSETS_API bool WouldCreateDependencyCycle(const MaterialGraph& graph,
    std::uint64_t outputNodeId, std::uint64_t inputNodeId, std::uint64_t inputPinToReplace = 0);
// Connects an output pin to an input pin, replacing the input's existing link.
// The graph is left untouched when endpoints are invalid, incompatible, or cyclic.
TD_ASSETS_API bool ConnectGraphPins(MaterialGraph& graph, std::uint64_t outputNodeId,
    std::uint64_t outputPinId, std::uint64_t inputNodeId, std::uint64_t inputPinId,
    std::string* error = nullptr, bool* changed = nullptr);
// Removes a node and every link that references it.
TD_ASSETS_API bool RemoveGraphNode(MaterialGraph& graph, std::uint64_t nodeId);
// Removes the link with the requested stable id.
TD_ASSETS_API bool RemoveGraphLink(MaterialGraph& graph, std::uint64_t linkId);

// Returns the id of the Material Output node, or 0 when none / ambiguous.
TD_ASSETS_API std::uint64_t FindMaterialOutputNode(const MaterialGraph& graph);

// Returns exposed parameters derived from Scalar/Vector Parameter nodes.
TD_ASSETS_API std::vector<GraphExposedParameter> CollectExposedParameters(const MaterialGraph& graph);

} // namespace Transdersal::Assets
