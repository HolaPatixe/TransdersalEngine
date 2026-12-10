#include "MaterialGraph.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <unordered_set>

namespace Transdersal::Assets {
namespace {

struct InputPinKey {
    std::uint64_t nodeId = 0;
    std::uint64_t pinId = 0;
    bool operator==(const InputPinKey& other) const noexcept {
        return nodeId == other.nodeId && pinId == other.pinId;
    }
};

struct InputPinKeyHash {
    std::size_t operator()(const InputPinKey& key) const noexcept {
        std::size_t value = std::hash<std::uint64_t>{}(key.nodeId);
        value ^= std::hash<std::uint64_t>{}(key.pinId) + 0x9e3779b9u + (value << 6u) + (value >> 2u);
        return value;
    }
};

} // namespace

const std::vector<GraphNodeTypeDescriptor>& GetBuiltInNodeTypes() {
    static const std::vector<GraphNodeTypeDescriptor> types = [] {
        std::vector<GraphNodeTypeDescriptor> t;

        auto add = [&](GraphNodeTypeDescriptor d) { t.push_back(std::move(d)); };

        // ---- Output ----
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "MaterialOutput";
            d.label = "Material Output";
            d.inputPins = {
                {"Base Color", GraphPinType::Float3},
                {"Metallic", GraphPinType::Float},
                {"Roughness", GraphPinType::Float},
                {"Normal", GraphPinType::Float3},
                {"Emissive", GraphPinType::Float3},
                {"Opacity", GraphPinType::Float},
                {"Ambient Occlusion", GraphPinType::Float}
            };
            d.outputPins = {};
            add(d);
        }

        // ---- Constants / parameters ----
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "FloatConstant";
            d.label = "Scalar Constant";
            d.outputPins = {{"Value", GraphPinType::Float}};
            d.defaultParams[0] = 0.0f;
            d.defaultParamCount = 1;
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Float2Constant";
            d.label = "Vector2 Constant";
            d.outputPins = {{"Value", GraphPinType::Float2}};
            d.defaultParams[0] = 0.0f; d.defaultParams[1] = 0.0f;
            d.defaultParamCount = 2;
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Float3Constant";
            d.label = "Vector3 Constant";
            d.outputPins = {{"Value", GraphPinType::Float3}};
            d.defaultParams[0] = 0.5f; d.defaultParams[1] = 0.5f; d.defaultParams[2] = 0.5f;
            d.defaultParamCount = 3;
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Float4Constant";
            d.label = "Vector4 Constant";
            d.outputPins = {{"Value", GraphPinType::Float4}};
            d.defaultParams[0] = 0.5f; d.defaultParams[1] = 0.5f; d.defaultParams[2] = 0.5f; d.defaultParams[3] = 1.0f;
            d.defaultParamCount = 4;
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "ColorConstant";
            d.label = "Color Constant";
            d.outputPins = {{"Color", GraphPinType::Color4}};
            d.defaultParams[0] = 1.0f; d.defaultParams[1] = 1.0f; d.defaultParams[2] = 1.0f; d.defaultParams[3] = 1.0f;
            d.defaultParamCount = 4;
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "ScalarParameter";
            d.label = "Scalar Parameter";
            d.outputPins = {{"Value", GraphPinType::Float}};
            d.defaultParams[0] = 0.0f;
            d.defaultParamCount = 1;
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "VectorParameter";
            d.label = "Vector Parameter";
            d.outputPins = {{"Value", GraphPinType::Float3}};
            d.defaultParams[0] = 0.5f; d.defaultParams[1] = 0.5f; d.defaultParams[2] = 0.5f;
            d.defaultParamCount = 3;
            add(d);
        }

        // ---- Texture / coordinates ----
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "TextureSample";
            d.label = "Texture Sample";
            d.inputPins = {{"Texture", GraphPinType::Texture2D}, {"UV", GraphPinType::UV}};
            d.outputPins = {{"RGBA", GraphPinType::Float4}, {"RGB", GraphPinType::Float3}, {"Alpha", GraphPinType::Float}};
            d.hasStringParam = true; // texture path
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "TextureParameter";
            d.label = "Texture Parameter";
            d.outputPins = {{"Texture", GraphPinType::Texture2D}};
            d.hasStringParam = true;
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "UVCoordinates";
            d.label = "Texture Coordinates";
            d.outputPins = {{"UV", GraphPinType::UV}};
            add(d);
        }

        // ---- Math ----
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Add";
            d.label = "Add";
            d.inputPins = {{"A", GraphPinType::Float4}, {"B", GraphPinType::Float4}};
            d.outputPins = {{"Result", GraphPinType::Float4}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Subtract";
            d.label = "Subtract";
            d.inputPins = {{"A", GraphPinType::Float4}, {"B", GraphPinType::Float4}};
            d.outputPins = {{"Result", GraphPinType::Float4}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Multiply";
            d.label = "Multiply";
            d.inputPins = {{"A", GraphPinType::Float4}, {"B", GraphPinType::Float4}};
            d.outputPins = {{"Result", GraphPinType::Float4}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Divide";
            d.label = "Divide";
            d.inputPins = {{"A", GraphPinType::Float4}, {"B", GraphPinType::Float4}};
            d.outputPins = {{"Result", GraphPinType::Float4}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Minimum";
            d.label = "Minimum";
            d.inputPins = {{"A", GraphPinType::Float4}, {"B", GraphPinType::Float4}};
            d.outputPins = {{"Result", GraphPinType::Float4}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Maximum";
            d.label = "Maximum";
            d.inputPins = {{"A", GraphPinType::Float4}, {"B", GraphPinType::Float4}};
            d.outputPins = {{"Result", GraphPinType::Float4}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Power";
            d.label = "Power";
            d.inputPins = {{"Base", GraphPinType::Float4}, {"Exponent", GraphPinType::Float4}};
            d.outputPins = {{"Result", GraphPinType::Float4}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Clamp";
            d.label = "Clamp";
            d.inputPins = {{"Value", GraphPinType::Float4}, {"Min", GraphPinType::Float4}, {"Max", GraphPinType::Float4}};
            d.outputPins = {{"Result", GraphPinType::Float4}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Lerp";
            d.label = "Lerp";
            d.inputPins = {{"A", GraphPinType::Float4}, {"B", GraphPinType::Float4}, {"T", GraphPinType::Float}};
            d.outputPins = {{"Result", GraphPinType::Float4}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Append";
            d.label = "Append";
            d.inputPins = {{"A", GraphPinType::Float2}, {"B", GraphPinType::Float2}};
            d.outputPins = {{"Result", GraphPinType::Float4}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Normalize";
            d.label = "Normalize";
            d.inputPins = {{"Vector", GraphPinType::Float3}};
            d.outputPins = {{"Result", GraphPinType::Float3}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "DotProduct";
            d.label = "Dot Product";
            d.inputPins = {{"A", GraphPinType::Float3}, {"B", GraphPinType::Float3}};
            d.outputPins = {{"Result", GraphPinType::Float}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Combine3";
            d.label = "Combine Float3";
            d.inputPins = {{"X", GraphPinType::Float}, {"Y", GraphPinType::Float}, {"Z", GraphPinType::Float}};
            d.outputPins = {{"Result", GraphPinType::Float3}};
            add(d);
        }

        // ---- Organisation ----
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Reroute";
            d.label = "Reroute";
            d.inputPins = {{"In", GraphPinType::Float3}};
            d.outputPins = {{"Out", GraphPinType::Float3}};
            add(d);
        }
        {
            GraphNodeTypeDescriptor d;
            d.typeName = "Comment";
            d.label = "Comment";
            // Comments carry no pins and never contribute shader code.
            add(d);
        }

        return t;
    }();
    return types;
}

const GraphNodeTypeDescriptor* FindNodeType(const std::string& typeName) {
    const auto& types = GetBuiltInNodeTypes();
    for (const auto& d : types) {
        if (d.typeName == typeName) return &d;
    }
    return nullptr;
}

std::uint64_t AllocateNodeId(const MaterialGraph& graph) {
    std::uint64_t maxId = 1;
    for (const auto& node : graph.nodes) {
        if (node.id >= maxId) maxId = node.id + 1;
    }
    for (const auto& link : graph.links) {
        if (link.outputNodeId >= maxId) maxId = link.outputNodeId + 1;
        if (link.inputNodeId >= maxId) maxId = link.inputNodeId + 1;
    }
    return maxId;
}

GraphNode CreateGraphNode(const GraphNodeTypeDescriptor& descriptor,
    const MaterialGraph& graph, const Vec2& position) {
    GraphNode node;
    node.id = AllocateNodeId(graph);
    node.type = descriptor.typeName;
    node.label = descriptor.label;
    node.position = {position.x, position.y};
    node.version = descriptor.version;
    node.paramCount = (std::max)(1, (std::min)(descriptor.defaultParamCount, 4));
    for (int i = 0; i < 4; ++i) node.params[i] = descriptor.defaultParams[i];

    std::uint64_t nextPinId = AllocatePinId(node);
    auto addPins = [&](const std::vector<std::pair<std::string, GraphPinType>>& specs, bool isOutput) {
        for (const auto& spec : specs) {
            GraphPin pin;
            pin.id = nextPinId++;
            pin.name = spec.first;
            pin.type = spec.second;
            pin.isOutput = isOutput;
            pin.nodeId = node.id;
            pin.defaultCount = static_cast<int>((std::max)(std::size_t{1},
                GraphPinComponentCount(pin.type)));
            if (!isOutput && descriptor.typeName == "MaterialOutput") {
                if (pin.name == "Base Color") {
                    pin.defaultValue[0] = 0.8f; pin.defaultValue[1] = 0.8f; pin.defaultValue[2] = 0.8f;
                } else if (pin.name == "Roughness") {
                    pin.defaultValue[0] = 0.5f;
                } else if (pin.name == "Opacity" || pin.name == "Ambient Occlusion") {
                    pin.defaultValue[0] = 1.0f;
                }
            }
            (isOutput ? node.outputs : node.inputs).push_back(std::move(pin));
        }
    };
    addPins(descriptor.inputPins, false);
    addPins(descriptor.outputPins, true);
    return node;
}

std::uint64_t AllocatePinId(const GraphNode& node) {
    std::uint64_t maxId = 1;
    for (const auto& p : node.inputs) if (p.id >= maxId) maxId = p.id + 1;
    for (const auto& p : node.outputs) if (p.id >= maxId) maxId = p.id + 1;
    return maxId;
}

std::uint64_t AllocateLinkId(const MaterialGraph& graph) {
    std::uint64_t maxId = 1;
    for (const auto& link : graph.links) if (link.id >= maxId) maxId = link.id + 1;
    return maxId;
}

std::vector<std::uint64_t> GetMaterialOutputDependencies(const MaterialGraph& graph) {
    std::vector<std::uint64_t> order;
    const std::uint64_t outputId = FindMaterialOutputNode(graph);
    if (outputId == 0) return order;

    std::unordered_set<std::uint64_t> visited;
    std::unordered_set<std::uint64_t> active;
    std::function<void(std::uint64_t)> visit = [&](std::uint64_t id) {
        if (visited.count(id) || active.count(id)) return;
        const auto node = std::find_if(graph.nodes.begin(), graph.nodes.end(), [id](const GraphNode& n) { return n.id == id; });
        if (node == graph.nodes.end()) return;
        active.insert(id);
        for (const auto& input : node->inputs) {
            const auto link = std::find_if(graph.links.begin(), graph.links.end(), [&](const GraphLink& l) {
                return l.inputNodeId == id && l.inputPinId == input.id;
            });
            if (link != graph.links.end()) visit(link->outputNodeId);
        }
        active.erase(id);
        visited.insert(id);
        order.push_back(id);
    };
    visit(outputId);
    return order;
}

bool WouldCreateDependencyCycle(const MaterialGraph& graph, std::uint64_t outputNodeId,
    std::uint64_t inputNodeId, std::uint64_t inputPinToReplace) {
    if (outputNodeId == 0 || inputNodeId == 0 || outputNodeId == inputNodeId) return true;

    std::vector<std::uint64_t> pending{inputNodeId};
    std::unordered_set<std::uint64_t> visited;
    while (!pending.empty()) {
        const std::uint64_t current = pending.back();
        pending.pop_back();
        if (current == outputNodeId) return true;
        if (!visited.insert(current).second) continue;
        for (const auto& link : graph.links) {
            if (inputPinToReplace != 0 && link.inputNodeId == inputNodeId &&
                link.inputPinId == inputPinToReplace) continue;
            if (link.outputNodeId == current) pending.push_back(link.inputNodeId);
        }
    }
    return false;
}

bool ConnectGraphPins(MaterialGraph& graph, std::uint64_t outputNodeId, std::uint64_t outputPinId,
    std::uint64_t inputNodeId, std::uint64_t inputPinId, std::string* error, bool* changed) {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };
    if (error) error->clear();
    if (changed) *changed = false;

    const auto outputNode = std::find_if(graph.nodes.begin(), graph.nodes.end(), [&](const GraphNode& node) {
        return node.id == outputNodeId;
    });
    if (outputNode == graph.nodes.end()) return fail("Output node does not exist.");
    const auto inputNode = std::find_if(graph.nodes.begin(), graph.nodes.end(), [&](const GraphNode& node) {
        return node.id == inputNodeId;
    });
    if (inputNode == graph.nodes.end()) return fail("Input node does not exist.");

    const auto outputPin = std::find_if(outputNode->outputs.begin(), outputNode->outputs.end(), [&](const GraphPin& pin) {
        return pin.id == outputPinId;
    });
    if (outputPin == outputNode->outputs.end() || !outputPin->isOutput || outputPin->nodeId != outputNodeId)
        return fail("Output pin does not exist on the output node.");
    const auto inputPin = std::find_if(inputNode->inputs.begin(), inputNode->inputs.end(), [&](const GraphPin& pin) {
        return pin.id == inputPinId;
    });
    if (inputPin == inputNode->inputs.end() || inputPin->isOutput || inputPin->nodeId != inputNodeId)
        return fail("Input pin does not exist on the input node.");
    if (!GraphPinIsCompatible(outputPin->type, inputPin->type))
        return fail("Pin types are incompatible.");

    const auto existing = std::find_if(graph.links.begin(), graph.links.end(), [&](const GraphLink& link) {
        return link.inputNodeId == inputNodeId && link.inputPinId == inputPinId;
    });
    if (existing != graph.links.end() && existing->outputNodeId == outputNodeId &&
        existing->outputPinId == outputPinId) {
        return true;
    }
    if (WouldCreateDependencyCycle(graph, outputNodeId, inputNodeId, inputPinId))
        return fail("Connection would create a dependency cycle.");

    graph.links.erase(std::remove_if(graph.links.begin(), graph.links.end(), [&](const GraphLink& link) {
        return link.inputNodeId == inputNodeId && link.inputPinId == inputPinId;
    }), graph.links.end());
    graph.links.push_back({AllocateLinkId(graph), outputNodeId, outputPinId, inputNodeId, inputPinId});
    if (changed) *changed = true;
    return true;
}

bool RemoveGraphNode(MaterialGraph& graph, std::uint64_t nodeId) {
    const auto node = std::find_if(graph.nodes.begin(), graph.nodes.end(), [&](const GraphNode& item) {
        return item.id == nodeId;
    });
    if (node == graph.nodes.end()) return false;
    graph.nodes.erase(node);
    graph.links.erase(std::remove_if(graph.links.begin(), graph.links.end(), [&](const GraphLink& link) {
        return link.outputNodeId == nodeId || link.inputNodeId == nodeId;
    }), graph.links.end());
    return true;
}

bool RemoveGraphLink(MaterialGraph& graph, std::uint64_t linkId) {
    const auto link = std::find_if(graph.links.begin(), graph.links.end(), [&](const GraphLink& item) {
        return item.id == linkId;
    });
    if (link == graph.links.end()) return false;
    graph.links.erase(link);
    return true;
}

GraphValidationResult ValidateGraph(const MaterialGraph& graph) {
    GraphValidationResult result;
    result.valid = true;
    if (graph.version == 0 || graph.version > 1) {
        result.valid = false;
        result.errors.push_back({0, 0, "Unsupported material graph format version " + std::to_string(graph.version) + "."});
    }

    const auto dependencyOrder = GetMaterialOutputDependencies(graph);
    const std::unordered_set<std::uint64_t> reachable(dependencyOrder.begin(), dependencyOrder.end());
    auto error = [&](std::uint64_t nodeId, std::uint64_t pinId, std::string message) {
        result.valid = false;
        result.errors.push_back({nodeId, pinId, std::move(message)});
    };
    auto warning = [&](std::uint64_t nodeId, std::uint64_t pinId, std::string message) {
        result.warnings.push_back({nodeId, pinId, std::move(message)});
    };
    if (!graph.generator.empty() && graph.generator != "Transdersal Material Graph 1")
        warning(0, 0, "Material was authored with generator '" + graph.generator + "'; compatibility will be attempted.");

    std::unordered_set<std::uint64_t> nodeIds;
    std::unordered_map<std::string, std::uint64_t> parameterNames;
    for (const auto& node : graph.nodes) {
        if (node.id == 0) error(0, 0, "Node has invalid id 0.");
        if (!nodeIds.insert(node.id).second) error(node.id, 0, "Duplicate node id.");
        if (node.paramCount < 0 || node.paramCount > 4)
            error(node.id, 0, "Node parameter count must be between 0 and 4.");
        for (int i = 0; i < node.paramCount && i < 4; ++i) {
            if (!std::isfinite(node.params[i])) error(node.id, 0, "Node parameter contains a non-finite value.");
        }

        const GraphNodeTypeDescriptor* descriptor = FindNodeType(node.type);
        if (!descriptor) {
            const std::string message = "Unknown node type '" + node.type + "'. Its stored data is preserved.";
            if (reachable.count(node.id)) error(node.id, 0, message);
            else warning(node.id, 0, message);
        } else if (node.version == 0 || node.version > descriptor->version) {
            const std::string message = "Node '" + node.type + "' uses unsupported version " + std::to_string(node.version) + ".";
            if (reachable.count(node.id)) error(node.id, 0, message);
            else warning(node.id, 0, message);
        }
        if (node.type == "ScalarParameter" || node.type == "VectorParameter" || node.type == "TextureParameter") {
            const std::string parameterName = node.label.empty() ? node.type : node.label;
            const auto inserted = parameterNames.emplace(parameterName, node.id);
            if (!inserted.second && inserted.first->second != node.id)
                error(node.id, 0, "Exposed parameter names must be unique; '" + parameterName + "' is used more than once.");
        }

        std::unordered_set<std::uint64_t> pinIds;
        std::unordered_set<std::string> inputPinNames;
        std::unordered_set<std::string> outputPinNames;
        auto validatePins = [&](const std::vector<GraphPin>& pins, bool outputs) {
            auto& pinNames = outputs ? outputPinNames : inputPinNames;
            for (const auto& pin : pins) {
                if (pin.id == 0) error(node.id, 0, "Node contains a pin with invalid id 0.");
                if (!pinIds.insert(pin.id).second) error(node.id, pin.id, "Pin id is duplicated within its node.");
                if (!pinNames.insert(pin.name).second) error(node.id, pin.id, "Pin name is duplicated within its node direction.");
                if (pin.nodeId != node.id) error(node.id, pin.id, "Pin owner id does not match its node.");
                if (pin.isOutput != outputs) error(node.id, pin.id, "Pin direction does not match its node collection.");
                if (pin.type == GraphPinType::Invalid && (descriptor || reachable.count(node.id)))
                    error(node.id, pin.id, "Pin has an unsupported data type.");
                if (pin.defaultCount < 1 || pin.defaultCount > 4)
                    error(node.id, pin.id, "Pin default component count must be between 1 and 4.");
                for (float value : pin.defaultValue) {
                    if (!std::isfinite(value)) error(node.id, pin.id, "Pin default contains a non-finite value.");
                }
                if (descriptor && (node.version == 0 || node.version <= descriptor->version)) {
                    const auto& declared = outputs ? descriptor->outputPins : descriptor->inputPins;
                    const auto expected = std::find_if(declared.begin(), declared.end(), [&](const auto& spec) {
                        return spec.first == pin.name;
                    });
                    if (expected != declared.end() && expected->second != pin.type)
                        error(node.id, pin.id, "Pin '" + pin.name + "' does not match the registered node type.");
                    else if (expected == declared.end())
                        warning(node.id, pin.id, "Pin '" + pin.name + "' is not declared by the registered node type and will be preserved.");
                }
            }
        };
        validatePins(node.inputs, false);
        validatePins(node.outputs, true);
    }

    std::unordered_set<std::uint64_t> linkIds;
    std::unordered_map<InputPinKey, int, InputPinKeyHash> inputLinkCount;
    for (const auto& link : graph.links) {
        if (link.id == 0) error(0, 0, "Link has invalid id 0.");
        if (!linkIds.insert(link.id).second) error(0, 0, "Duplicate link id.");

        const auto outNode = std::find_if(graph.nodes.begin(), graph.nodes.end(), [&](const GraphNode& n) { return n.id == link.outputNodeId; });
        const auto inNode = std::find_if(graph.nodes.begin(), graph.nodes.end(), [&](const GraphNode& n) { return n.id == link.inputNodeId; });
        if (outNode == graph.nodes.end()) {
            error(link.outputNodeId, link.outputPinId, "Link references a missing output node.");
            continue;
        }
        if (inNode == graph.nodes.end()) {
            error(link.inputNodeId, link.inputPinId, "Link references a missing input node.");
            continue;
        }

        const auto outPin = std::find_if(outNode->outputs.begin(), outNode->outputs.end(), [&](const GraphPin& p) { return p.id == link.outputPinId; });
        const auto inPin = std::find_if(inNode->inputs.begin(), inNode->inputs.end(), [&](const GraphPin& p) { return p.id == link.inputPinId; });
        if (outPin == outNode->outputs.end()) error(link.outputNodeId, link.outputPinId, "Output pin does not exist on its node.");
        if (inPin == inNode->inputs.end()) error(link.inputNodeId, link.inputPinId, "Input pin does not exist on its node.");
        if (outPin != outNode->outputs.end() && inPin != inNode->inputs.end() &&
            !GraphPinIsCompatible(outPin->type, inPin->type)) {
            error(link.outputNodeId, link.outputPinId,
                std::string("Type mismatch: '") + GraphPinTypeName(outPin->type) + "' cannot connect to '" +
                GraphPinTypeName(inPin->type) + "'.");
        }
        ++inputLinkCount[{link.inputNodeId, link.inputPinId}];
    }
    for (const auto& kv : inputLinkCount) {
        if (kv.second > 1) error(kv.first.nodeId, kv.first.pinId, "Input pin has multiple incoming links.");
    }

    // Reject cycles in every component, including currently disconnected work in progress.
    std::unordered_map<std::uint64_t, std::vector<std::uint64_t>> adjacency;
    for (const auto& link : graph.links) adjacency[link.outputNodeId].push_back(link.inputNodeId);
    std::unordered_map<std::uint64_t, int> color;
    std::function<bool(std::uint64_t)> visit = [&](std::uint64_t id) {
        color[id] = 1;
        const auto found = adjacency.find(id);
        const std::vector<std::uint64_t> neighbors = found == adjacency.end()
            ? std::vector<std::uint64_t>{} : found->second;
        for (std::uint64_t next : neighbors) {
            if (color[next] == 1) return true;
            if (color[next] == 0 && visit(next)) return true;
        }
        color[id] = 2;
        return false;
    };
    for (const auto& node : graph.nodes) {
        if (color[node.id] == 0 && visit(node.id)) {
            error(node.id, 0, "Graph contains a dependency cycle.");
            break;
        }
    }

    int outputCount = 0;
    for (const auto& node : graph.nodes) if (node.type == "MaterialOutput") ++outputCount;
    if (outputCount == 0) error(0, 0, "Graph has no Material Output node.");
    else if (outputCount > 1) error(0, 0, "Graph must contain exactly one Material Output node.");

    return result;
}

std::uint64_t FindMaterialOutputNode(const MaterialGraph& graph) {
    std::uint64_t found = 0;
    int count = 0;
    for (const auto& node : graph.nodes) {
        if (node.type == "MaterialOutput") {
            found = node.id;
            ++count;
        }
    }
    return count == 1 ? found : 0;
}

std::vector<GraphExposedParameter> CollectExposedParameters(const MaterialGraph& graph) {
    std::vector<GraphExposedParameter> result;
    for (const auto& node : graph.nodes) {
        if (node.type == "ScalarParameter" || node.type == "VectorParameter" || node.type == "TextureParameter") {
            GraphExposedParameter p;
            p.id = node.id;
            p.name = node.label.empty() ? node.type : node.label;
            p.type = node.type == "ScalarParameter" ? GraphPinType::Float
                : node.type == "VectorParameter" ? GraphPinType::Float3 : GraphPinType::Texture2D;
            p.defaultCount = node.paramCount > 0 ? node.paramCount : 1;
            for (int i = 0; i < p.defaultCount && i < 4; ++i) p.defaultValue[i] = node.params[i];
            if (node.type == "TextureParameter") p.tooltip = node.stringParam;
            result.push_back(p);
        }
    }
    std::sort(result.begin(), result.end(), [](const GraphExposedParameter& a, const GraphExposedParameter& b) {
        return a.id < b.id;
    });
    return result;
}

} // namespace Transdersal::Assets
