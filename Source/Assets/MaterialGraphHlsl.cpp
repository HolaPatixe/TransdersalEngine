#include "MaterialGraphHlsl.h"

#include <algorithm>
#include <cstring>
#include <cstdint>
#include <functional>
#include <locale>
#include <sstream>
#include <unordered_set>
#include <vector>
#include <xxhash.h>

namespace Transdersal::Assets {
namespace {

std::string FloatList(float v) {
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << v;
    if (os.str().find_first_of(".eE") == std::string::npos) os << ".0f";
    else os << "f";
    return os.str();
}

const char* HlslType(GraphPinType type) {
    switch (type) {
    case GraphPinType::Float: return "float";
    case GraphPinType::Float2:
    case GraphPinType::UV: return "float2";
    case GraphPinType::Float3: return "float3";
    case GraphPinType::Float4:
    case GraphPinType::Color4: return "float4";
    case GraphPinType::Boolean: return "bool";
    default: return "float";
    }
}

std::string SwizzleFor(GraphPinType type, const std::string& var, GraphPinType target) {
    auto comp = [&](int c) -> std::string {
        // Parenthesise the source expression so literals such as
        // "float3(0, 0, 0)" swizzle correctly.
        const std::string src = "(" + var + ")";
        switch (type) {
        case GraphPinType::Float: return var;
        case GraphPinType::Float2: return src + (c == 0 ? ".x" : ".y");
        case GraphPinType::Float3: return src + "." + std::string("xyz")[c];
        case GraphPinType::Float4:
        case GraphPinType::Color4: return src + "." + std::string("xyzw")[c];
        case GraphPinType::UV: return c == 0 ? src + ".x" : (c == 1 ? src + ".y" : "0.0f");
        default: return "0.0f";
        }
    };
    switch (target) {
    case GraphPinType::Float:
        return comp(0);
    case GraphPinType::Float2:
        return "float2(" + comp(0) + ", " + comp(1) + ")";
    case GraphPinType::Float3:
        return "float3(" + comp(0) + ", " + comp(1) + ", " + comp(2) + ")";
    case GraphPinType::Float4:
    case GraphPinType::Color4:
        return "float4(" + comp(0) + ", " + comp(1) + ", " + comp(2) + ", " + comp(3) + ")";
    default:
        return "0.0f";
    }
}

std::string DefaultExpr(const GraphPin& pin) {
    switch (pin.type) {
    case GraphPinType::Float: return FloatList(pin.defaultValue[0]);
    case GraphPinType::Float2:
        return "float2(" + FloatList(pin.defaultValue[0]) + ", " + FloatList(pin.defaultValue[1]) + ")";
    case GraphPinType::Float3:
        return "float3(" + FloatList(pin.defaultValue[0]) + ", " + FloatList(pin.defaultValue[1]) + ", " +
               FloatList(pin.defaultValue[2]) + ")";
    case GraphPinType::Float4:
    case GraphPinType::Color4:
        return "float4(" + FloatList(pin.defaultValue[0]) + ", " + FloatList(pin.defaultValue[1]) + ", " +
               FloatList(pin.defaultValue[2]) + ", " + FloatList(pin.defaultValue[3]) + ")";
    case GraphPinType::UV:
        return "input.uv";
    case GraphPinType::Boolean: return pin.defaultValue[0] != 0.0f ? "true" : "false";
    default:
        return "0.0f";
    }
}

// Frame-level declarations shared with shaders/Viewport.hlsl. The generated
// pixel shader is compiled on its own, so it must declare the frame constant
// buffer (b0), the shadow / AO resources (t3-t5) and the samplers it uses.
const char* kFrameDeclarations = R"HLSL(
struct GpuLight
{
    float4 positionType;     // xyz = position, w = type (0=Dir,1=Point,2=Spot,3=Rect)
    float4 directionRange;   // xyz = normalized forward dir, w = range
    float4 colorIntensity;   // rgb = color, w = intensity
    float4 spotParams;       // x = cosInner, y = cosOuter, z = rectW, w = rectH
    float4 shadowMeta;       // x = additional-map slice (-1 if none), y = lightIndex, z = primary CSM selector
};

cbuffer FrameConstants : register(b0)
{
    float4x4 viewProjection;
    float4x4 invViewProjection;
    float4x4 viewMatrix;
    float4x4 cascadeViewProjection[4];
    float4 cascadeSplits;
    float4 shadowConfig;
    float4 shadowBiasConfig;
    float4x4 localShadowVP[96];
    float4 cameraPosition;
    float4 fogColor;
    float4 environment;
    float4 sunDirection;
    float4 aoConfig;
    GpuLight lights[16];
};

Texture2DArray<float> ShadowCascadeArray : register(t3);
Texture2DArray<float> LocalShadowArray : register(t4);
Texture2D AoTex : register(t5);

SamplerState LinearWrap : register(s0);
SamplerState PointClamp : register(s1);
SamplerState LinearClamp : register(s2);
)HLSL";

const char* kLightingHelpers = R"HLSL(
static const float kPI = 3.14159265359f;

float DistributionGGX(float NdotH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float denom = (NdotH * NdotH) * (a2 - 1.0f) + 1.0f;
    return a2 / max(kPI * denom * denom, 0.0001f);
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = roughness + 1.0f;
    float k = (r * r) / 8.0f;
    return NdotV / max(NdotV * (1.0f - k) + k, 0.0001f);
}

float GeometrySmith(float NdotV, float NdotL, float roughness)
{
    return GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
}

float3 FresnelSchlick(float cosTheta, float3 F0)
{
    return F0 + (1.0f - F0) * pow(saturate(1.0f - cosTheta), 5.0f);
}

float SampleCascadeSlice(int slice, float3 worldPos, float3 worldN, float NdotL, out float outDepthDelta)
{
    outDepthDelta = 0.0f;
    float normalOffset = shadowConfig.y * (1.0f + slice * 0.65f) * saturate(1.0f - NdotL);
    float3 biasedPos = worldPos + worldN * normalOffset;
    float4 shadowPos = mul(float4(biasedPos, 1.0f), cascadeViewProjection[slice]);
    float3 proj = shadowPos.xyz / max(shadowPos.w, 0.0001f);
    float2 uv = float2(proj.x * 0.5f + 0.5f, -proj.y * 0.5f + 0.5f);
    if (uv.x <= 0.002f || uv.x >= 0.998f || uv.y <= 0.002f || uv.y >= 0.998f || proj.z <= 0.0f || proj.z >= 1.0f)
        return 1.0f;

    float bias = shadowBiasConfig.x + shadowBiasConfig.y * (1.0f - NdotL);
    float texel = max(shadowConfig.x, 1.0f / 4096.0f) * max(shadowConfig.z, 0.35f);
    float shadow = 0.0f;
    float centerDepth = ShadowCascadeArray.SampleLevel(PointClamp, float3(uv, (float)slice), 0.0f);
    outDepthDelta = proj.z - centerDepth;

    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            float d = ShadowCascadeArray.SampleLevel(PointClamp, float3(uv + float2(x, y) * texel, (float)slice), 0.0f);
            shadow += (proj.z - bias <= d) ? 1.0f : 0.0f;
        }
    }
    return shadow / 9.0f;
}

int SelectCascade(float viewDepth, out float blendFactor)
{
    blendFactor = 0.0f;
    int maxC = clamp((int)(shadowConfig.w + 0.5f), 1, 4);
    float splits[4] = { cascadeSplits.x, cascadeSplits.y, cascadeSplits.z, cascadeSplits.w };
    int idx = maxC - 1;
    for (int i = 0; i < maxC; ++i)
    {
        if (viewDepth <= splits[i])
        {
            idx = i;
            break;
        }
    }
    if (idx < maxC - 1)
    {
        float prevSplit = idx == 0 ? 0.0f : splits[idx - 1];
        float curSplit = splits[idx];
        float band = max((curSplit - prevSplit) * 0.16f, 0.5f);
        blendFactor = saturate((viewDepth - (curSplit - band)) / band);
    }
    return idx;
}

float ComputeCascadedShadowFactor(float3 worldPos, float3 worldN, float viewDepth, float NdotL, out int outCascade, out float outDelta)
{
    outCascade = 0;
    outDelta = 0.0f;
    if (environment.z < 0.5f) return 1.0f;
    int maxC = clamp((int)(shadowConfig.w + 0.5f), 1, 4);
    if (viewDepth > cascadeSplits[maxC - 1])
    {
        outCascade = maxC - 1;
        return 1.0f;
    }
    float blend = 0.0f;
    outCascade = SelectCascade(viewDepth, blend);
    float d0 = 0.0f;
    float s0 = SampleCascadeSlice(outCascade, worldPos, worldN, NdotL, d0);
    outDelta = d0;
    if (blend > 0.01f && outCascade + 1 < maxC)
    {
        float d1 = 0.0f;
        float s1 = SampleCascadeSlice(outCascade + 1, worldPos, worldN, NdotL, d1);
        return lerp(s0, s1, blend);
    }
    return s0;
}

float ComputeLocalShadowFactor(int slice, float3 worldPos, float3 worldN, float NdotL)
{
    if (slice < 0 || slice >= (int)(shadowBiasConfig.w + 0.5f)) return 1.0f;
    float3 biasedPos = worldPos + worldN * (shadowConfig.y * 0.75f * saturate(1.0f - NdotL));
    float4 shadowPos = mul(float4(biasedPos, 1.0f), localShadowVP[slice]);
    if (shadowPos.w <= 0.001f) return 1.0f;
    float3 proj = shadowPos.xyz / shadowPos.w;
    float2 uv = float2(proj.x * 0.5f + 0.5f, -proj.y * 0.5f + 0.5f);
    if (uv.x <= 0.002f || uv.x >= 0.998f || uv.y <= 0.002f || uv.y >= 0.998f || proj.z <= 0.0f || proj.z >= 1.0f)
        return 1.0f;

    float bias = shadowBiasConfig.x * 0.85f + shadowBiasConfig.y * 0.5f * (1.0f - NdotL);
    float texel = max(shadowBiasConfig.z, 1.0f / 2048.0f);
    float shadow = 0.0f;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            float d = LocalShadowArray.SampleLevel(PointClamp, float3(uv + float2(x, y) * texel, (float)slice), 0.0f);
            shadow += (proj.z - bias <= d) ? 1.0f : 0.0f;
        }
    }
    return shadow / 9.0f;
}

float ComputePointShadowFactor(int baseSlice, float3 lightPosition, float3 worldPos, float3 worldN, float NdotL)
{
    float3 fromLight = worldPos - lightPosition;
    float3 absDir = abs(fromLight);
    int face;
    if (absDir.x >= absDir.y && absDir.x >= absDir.z)
        face = fromLight.x >= 0.0f ? 0 : 1;
    else if (absDir.y >= absDir.z)
        face = fromLight.y >= 0.0f ? 2 : 3;
    else
        face = fromLight.z >= 0.0f ? 4 : 5;
    return ComputeLocalShadowFactor(baseSlice + face, worldPos, worldN, NdotL);
}

struct SurfaceEvalResult
{
    float3 Albedo;
    float Metallic;
    float Roughness;
    float3 Normal;
    float3 Emissive;
    float Opacity;
    float AmbientOcclusion;
};
)HLSL";

struct NodePinKey {
    std::uint64_t nodeId = 0;
    std::uint64_t pinId = 0;
    bool operator==(const NodePinKey& other) const noexcept {
        return nodeId == other.nodeId && pinId == other.pinId;
    }
};

struct NodePinKeyHash {
    std::size_t operator()(const NodePinKey& key) const noexcept {
        std::size_t value = std::hash<std::uint64_t>{}(key.nodeId);
        value ^= std::hash<std::uint64_t>{}(key.pinId) + 0x9e3779b9u + (value << 6u) + (value >> 2u);
        return value;
    }
};

} // namespace

struct GenContext {
    const MaterialGraph& graph;
    std::string code;
    int varCounter = 0;
    std::unordered_set<std::uint64_t> emitted;
    std::unordered_set<std::uint64_t> inStack;
    std::unordered_map<NodePinKey, std::string, NodePinKeyHash> pinVar;
    std::unordered_map<NodePinKey, GraphPinType, NodePinKeyHash> pinType;
    std::unordered_map<std::uint64_t, int> nodeParamCb; // node id -> cbuffer index (parameter nodes)
    std::unordered_map<std::uint64_t, int> textureSlotByNode;
    std::vector<GraphTextureBinding> textureBindings;
    std::vector<GraphParameterBinding> parameterBindings;

    explicit GenContext(const MaterialGraph& g) : graph(g) {}

    std::string NewVar() {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "v%d", varCounter++);
        return std::string(buf);
    }

    const GraphNode* FindNode(std::uint64_t id) {
        for (auto& n : graph.nodes) if (n.id == id) return &n;
        return nullptr;
    }

    std::string GetInputVar(const GraphNode& node, const GraphPin& pin) {
        for (const auto& link : graph.links) {
            if (link.inputNodeId != node.id || link.inputPinId != pin.id) continue;
            const NodePinKey source{link.outputNodeId, link.outputPinId};
            const auto value = pinVar.find(source);
            if (value != pinVar.end()) return value->second;
            break;
        }
        return DefaultExpr(pin);
    }

    GraphPinType GetInputType(const GraphNode& node, const GraphPin& pin) {
        for (const auto& link : graph.links) {
            if (link.inputNodeId != node.id || link.inputPinId != pin.id) continue;
            const auto type = pinType.find(NodePinKey{link.outputNodeId, link.outputPinId});
            if (type != pinType.end()) return type->second;
            break;
        }
        return pin.type;
    }

    bool IsInputConnected(const GraphNode& node, const GraphPin& pin) const {
        return std::any_of(graph.links.begin(), graph.links.end(), [&](const GraphLink& link) {
            return link.inputNodeId == node.id && link.inputPinId == pin.id;
        });
    }

    int AllocateTextureSlot(const std::string& path, std::uint64_t nodeId) {
        auto it = textureSlotByNode.find(nodeId);
        if (it != textureSlotByNode.end()) {
            textureBindings[static_cast<std::size_t>(it->second)].texturePath = path;
            return it->second;
        }
        int slot = static_cast<int>(textureBindings.size());
        textureSlotByNode[nodeId] = slot;
        GraphTextureBinding b;
        b.nodeId = nodeId;
        b.textureSlot = 6u + static_cast<std::uint32_t>(slot);
        b.samplerSlot = 3u + static_cast<std::uint32_t>(slot);
        b.texturePath = path;
        textureBindings.push_back(b);
        return slot;
    }

    int AllocateParamSlot(const GraphExposedParameter& p) {
        int index = static_cast<int>(parameterBindings.size());
        GraphParameterBinding b;
        b.parameterId = p.id;
        b.name = p.name;
        b.type = p.type;
        b.cbufferIndex = static_cast<std::uint32_t>(index);
        b.defaultCount = p.defaultCount;
        for (int i = 0; i < 4; ++i) b.defaultValue[i] = p.defaultValue[i];
        parameterBindings.push_back(b);
        return index;
    }

    void EmitNode(const GraphNode& node) {
        const GraphNodeTypeDescriptor* desc = FindNodeType(node.type);
        if (!desc) return;
        code += "    // Material Graph node " + std::to_string(node.id) + " : " + node.type + "\n";

        auto inputExpr = [&](const std::string& name) -> std::string {
            for (auto& p : node.inputs) if (p.name == name) return GetInputVar(node, p);
            return DefaultExpr(GraphPin{0, name, GraphPinType::Float, false, node.id});
        };
        auto inputType = [&](const std::string& name) -> GraphPinType {
            for (auto& p : node.inputs) if (p.name == name) return GetInputType(node, p);
            return GraphPinType::Float;
        };

        auto outVar = [&](const GraphPin& p) {
            std::string v = NewVar();
            const NodePinKey key{node.id, p.id};
            pinVar[key] = v;
            pinType[key] = p.type;
            return v;
        };

        if (node.type == "FloatConstant" && !node.outputs.empty()) {
            std::string v = outVar(node.outputs[0]);
            code += "    float " + v + " = " + FloatList(node.params[0]) + ";\n";
        } else if (node.type == "Float2Constant" && !node.outputs.empty()) {
            std::string v = outVar(node.outputs[0]);
            code += "    float2 " + v + " = float2(" + FloatList(node.params[0]) + ", " + FloatList(node.params[1]) + ");\n";
        } else if (node.type == "Float3Constant" && !node.outputs.empty()) {
            std::string v = outVar(node.outputs[0]);
            code += "    float3 " + v + " = float3(" + FloatList(node.params[0]) + ", " + FloatList(node.params[1]) + ", " + FloatList(node.params[2]) + ");\n";
        } else if (node.type == "Float4Constant" && !node.outputs.empty()) {
            std::string v = outVar(node.outputs[0]);
            code += "    float4 " + v + " = float4(" + FloatList(node.params[0]) + ", " + FloatList(node.params[1]) + ", " + FloatList(node.params[2]) + ", " + FloatList(node.params[3]) + ");\n";
        } else if (node.type == "ColorConstant" && !node.outputs.empty()) {
            std::string v = outVar(node.outputs[0]);
            code += "    float4 " + v + " = float4(" + FloatList(node.params[0]) + ", " + FloatList(node.params[1]) + ", " + FloatList(node.params[2]) + ", " + FloatList(node.params[3]) + ");\n";
        } else if (node.type == "ScalarParameter" && !node.outputs.empty()) {
            auto it = nodeParamCb.find(node.id);
            int cb = (it != nodeParamCb.end()) ? it->second : 0;
            std::string v = outVar(node.outputs[0]);
            code += "    float " + v + " = graphParam_" + std::to_string(cb) + ".x;\n";
        } else if (node.type == "VectorParameter" && !node.outputs.empty()) {
            auto it = nodeParamCb.find(node.id);
            int cb = (it != nodeParamCb.end()) ? it->second : 0;
            std::string v = outVar(node.outputs[0]);
            code += "    float3 " + v + " = graphParam_" + std::to_string(cb) + ".xyz;\n";
        } else if (node.type == "TextureParameter") {
            // Texture resources are consumed by Texture Sample and do not emit a value.
        } else if (node.type == "UVCoordinates" && !node.outputs.empty()) {
            std::string v = outVar(node.outputs[0]);
            code += "    float2 " + v + " = input.uv;\n";
        } else if (node.type == "TextureSample") {
            std::string uvVar = inputExpr("UV");
            GraphPinType uvType = inputType("UV");
            std::string uvExpr = SwizzleFor(uvType, uvVar, GraphPinType::Float2);
            std::string path = node.stringParam;
            std::uint64_t bindingNodeId = node.id;
            for (const auto& input : node.inputs) {
                if (input.name != "Texture") continue;
                for (const auto& link : graph.links) {
                    if (link.inputNodeId != node.id || link.inputPinId != input.id) continue;
                    const GraphNode* source = FindNode(link.outputNodeId);
                    if (source && source->type == "TextureParameter") {
                        path = source->stringParam;
                        bindingNodeId = source->id;
                    }
                    break;
                }
            }
            const int slot = AllocateTextureSlot(path, bindingNodeId);
            const std::string sample = NewVar();
            code += "    float4 " + sample + " = graphTex" + std::to_string(slot) +
                    ".Sample(graphSampler" + std::to_string(slot) + ", " + uvExpr + ");\n";
            for (const auto& pin : node.outputs) {
                const std::string v = outVar(pin);
                if (pin.name == "RGB" || pin.type == GraphPinType::Float3)
                    code += "    " + std::string(HlslType(pin.type)) + " " + v + " = " + sample + ".rgb;\n";
                else if (pin.name == "Alpha" || pin.type == GraphPinType::Float)
                    code += "    " + std::string(HlslType(pin.type)) + " " + v + " = " + sample + ".a;\n";
                else
                    code += "    " + std::string(HlslType(pin.type)) + " " + v + " = " + sample + ";\n";
            }
        } else if (node.type == "Reroute" && !node.outputs.empty()) {
            // Reroutes only move a cable: copy the input into the output alias.
            const GraphPin& rerouteOut = node.outputs[0];
            const std::string rerouteInput = inputExpr("In");
            const GraphPinType rerouteInputType = inputType("In");
            const std::string rerouteVar = outVar(rerouteOut);
            code += "    " + std::string(HlslType(rerouteOut.type)) + " " + rerouteVar + " = " +
                SwizzleFor(rerouteInputType, rerouteInput, rerouteOut.type) + ";\n";
        } else if (node.type == "Add" && !node.outputs.empty()) {
            std::string a = inputExpr("A"), b = inputExpr("B");
            GraphPinType ta = inputType("A"), tb = inputType("B");
            std::string v = outVar(node.outputs[0]);
            const auto outType = node.outputs[0].type;
            code += "    " + std::string(HlslType(outType)) + " " + v + " = " + SwizzleFor(ta, a, outType) + " + " +
                    SwizzleFor(tb, b, outType) + ";\n";
        } else if (node.type == "Subtract" && !node.outputs.empty()) {
            std::string a = inputExpr("A"), b = inputExpr("B");
            GraphPinType ta = inputType("A"), tb = inputType("B");
            std::string v = outVar(node.outputs[0]);
            const auto outType = node.outputs[0].type;
            code += "    " + std::string(HlslType(outType)) + " " + v + " = " + SwizzleFor(ta, a, outType) + " - " +
                    SwizzleFor(tb, b, outType) + ";\n";
        } else if (node.type == "Multiply" && !node.outputs.empty()) {
            std::string a = inputExpr("A"), b = inputExpr("B");
            GraphPinType ta = inputType("A"), tb = inputType("B");
            std::string v = outVar(node.outputs[0]);
            const auto outType = node.outputs[0].type;
            code += "    " + std::string(HlslType(outType)) + " " + v + " = " + SwizzleFor(ta, a, outType) + " * " +
                    SwizzleFor(tb, b, outType) + ";\n";
        } else if (node.type == "Divide" && !node.outputs.empty()) {
            std::string a = inputExpr("A"), b = inputExpr("B");
            GraphPinType ta = inputType("A"), tb = inputType("B");
            std::string v = outVar(node.outputs[0]);
            const auto outType = node.outputs[0].type;
            const std::string denominator = SwizzleFor(tb, b, outType);
            std::string safeDenominator;
            const std::size_t componentCount = GraphPinComponentCount(outType);
            if (componentCount <= 1) {
                safeDenominator = "((abs(" + denominator + ") < 0.0001f) ? (" + denominator + " < 0.0f ? -0.0001f : 0.0001f) : " + denominator + ")";
            } else {
                const char* swizzle = componentCount == 2 ? "xy" : componentCount == 3 ? "xyz" : "xyzw";
                safeDenominator = std::string(HlslType(outType)) + "(";
                for (std::size_t i = 0; i < componentCount; ++i) {
                    if (i) safeDenominator += ", ";
                    const std::string lane = denominator + "." + swizzle[i];
                    safeDenominator += "((abs(" + lane + ") < 0.0001f) ? (" + lane + " < 0.0f ? -0.0001f : 0.0001f) : " + lane + ")";
                }
                safeDenominator += ")";
            }
            code += "    " + std::string(HlslType(outType)) + " " + v + " = " + SwizzleFor(ta, a, outType) + " / " + safeDenominator + ";\n";
        } else if (node.type == "Minimum" && !node.outputs.empty()) {
            std::string a = inputExpr("A"), b = inputExpr("B");
            GraphPinType ta = inputType("A"), tb = inputType("B");
            std::string v = outVar(node.outputs[0]);
            const auto outType = node.outputs[0].type;
            code += "    " + std::string(HlslType(outType)) + " " + v + " = min(" + SwizzleFor(ta, a, outType) + ", " +
                    SwizzleFor(tb, b, outType) + ");\n";
        } else if (node.type == "Maximum" && !node.outputs.empty()) {
            std::string a = inputExpr("A"), b = inputExpr("B");
            GraphPinType ta = inputType("A"), tb = inputType("B");
            std::string v = outVar(node.outputs[0]);
            const auto outType = node.outputs[0].type;
            code += "    " + std::string(HlslType(outType)) + " " + v + " = max(" + SwizzleFor(ta, a, outType) + ", " +
                    SwizzleFor(tb, b, outType) + ");\n";
        } else if (node.type == "Power" && !node.outputs.empty()) {
            std::string a = inputExpr("Base"), b = inputExpr("Exponent");
            GraphPinType ta = inputType("Base"), tb = inputType("Exponent");
            std::string v = outVar(node.outputs[0]);
            const auto outType = node.outputs[0].type;
            code += "    " + std::string(HlslType(outType)) + " " + v + " = pow(" + SwizzleFor(ta, a, outType) + ", " +
                    SwizzleFor(tb, b, outType) + ");\n";
        } else if (node.type == "Clamp" && !node.outputs.empty()) {
            std::string a = inputExpr("Value"), b = inputExpr("Min"), c = inputExpr("Max");
            GraphPinType ta = inputType("Value"), tb = inputType("Min"), tc = inputType("Max");
            std::string v = outVar(node.outputs[0]);
            const auto outType = node.outputs[0].type;
            code += "    " + std::string(HlslType(outType)) + " " + v + " = clamp(" + SwizzleFor(ta, a, outType) + ", " +
                    SwizzleFor(tb, b, outType) + ", " + SwizzleFor(tc, c, outType) + ");\n";
        } else if (node.type == "Lerp" && !node.outputs.empty()) {
            std::string a = inputExpr("A"), b = inputExpr("B"), t = inputExpr("T");
            GraphPinType ta = inputType("A"), tb = inputType("B"), tt = inputType("T");
            std::string v = outVar(node.outputs[0]);
            const auto outType = node.outputs[0].type;
            code += "    " + std::string(HlslType(outType)) + " " + v + " = lerp(" + SwizzleFor(ta, a, outType) + ", " +
                    SwizzleFor(tb, b, outType) + ", " + SwizzleFor(tt, t, outType) + ");\n";
        } else if (node.type == "Append" && !node.outputs.empty()) {
            std::string a = inputExpr("A"), b = inputExpr("B");
            const auto v = outVar(node.outputs[0]);
            code += "    " + std::string(HlslType(node.outputs[0].type)) + " " + v + " = float4(" +
                SwizzleFor(inputType("A"), a, GraphPinType::Float2) + ", " +
                SwizzleFor(inputType("B"), b, GraphPinType::Float2) + ");\n";
        } else if (node.type == "Normalize" && !node.outputs.empty()) {
            std::string a = inputExpr("Vector");
            GraphPinType ta = inputType("Vector");
            std::string v = outVar(node.outputs[0]);
            code += "    float3 " + v + " = normalize(" + SwizzleFor(ta, a, GraphPinType::Float3) + ");\n";
        } else if (node.type == "DotProduct" && !node.outputs.empty()) {
            std::string a = inputExpr("A"), b = inputExpr("B");
            GraphPinType ta = inputType("A"), tb = inputType("B");
            std::string v = outVar(node.outputs[0]);
            code += "    float " + v + " = dot(" + SwizzleFor(ta, a, GraphPinType::Float3) + ", " +
                    SwizzleFor(tb, b, GraphPinType::Float3) + ");\n";
        } else if (node.type == "Combine3" && !node.outputs.empty()) {
            std::string a = inputExpr("X"), b = inputExpr("Y"), c = inputExpr("Z");
            GraphPinType ta = inputType("X"), tb = inputType("Y"), tc = inputType("Z");
            std::string v = outVar(node.outputs[0]);
            code += "    float3 " + v + " = float3(" + SwizzleFor(ta, a, GraphPinType::Float) + ", " +
                    SwizzleFor(tb, b, GraphPinType::Float) + ", " + SwizzleFor(tc, c, GraphPinType::Float) + ");\n";
        } else if (node.type == "MaterialOutput") {
            // no outputs; assigns result fields in caller
        }
    }

    void Visit(std::uint64_t nodeId) {
        if (emitted.count(nodeId)) return;
        if (inStack.count(nodeId)) return;
        inStack.insert(nodeId);
        const GraphNode* node = FindNode(nodeId);
        if (node) {
            for (auto& pin : node->inputs) {
                for (auto& link : graph.links) {
                    if (link.inputNodeId == nodeId && link.inputPinId == pin.id) {
                        Visit(link.outputNodeId);
                        break;
                    }
                }
            }
            EmitNode(*node);
        }
        inStack.erase(nodeId);
        emitted.insert(nodeId);
    }
};

GeneratedMaterialShader GenerateMaterialShaderHlsl(const MaterialGraph& graph) {
    GeneratedMaterialShader result;
    result.graphHash = HashGraphForShader(graph);

    const GraphValidationResult validation = ValidateGraph(graph);
    if (!validation.valid) {
        result.error = validation.errors.empty() ? "Material graph is invalid." : validation.errors.front().message;
        return result;
    }

    GenContext ctx(graph);

    // Allocate only parameters that feed Material Output. Texture parameters
    // are resource references and do not occupy the numeric parameter buffer.
    const auto exposed = CollectExposedParameters(graph);
    const auto dependencies = GetMaterialOutputDependencies(graph);
    std::unordered_set<std::uint64_t> textureKeys;
    for (const auto nodeId : dependencies) {
        const GraphNode* node = ctx.FindNode(nodeId);
        if (!node || node->type != "TextureSample") continue;
        std::uint64_t key = node->id;
        for (const auto& input : node->inputs) {
            if (input.name != "Texture") continue;
            for (const auto& link : graph.links) {
                if (link.inputNodeId != node->id || link.inputPinId != input.id) continue;
                const GraphNode* source = ctx.FindNode(link.outputNodeId);
                if (source && source->type == "TextureParameter") key = source->id;
                break;
            }
        }
        textureKeys.insert(key);
    }
    if (textureKeys.size() > 13) {
        result.error = "This DirectX 11 graph exceeds the 13 material sampler slots available to the renderer.";
        return result;
    }
    for (const auto nodeId : dependencies) {
        const GraphNode* node = ctx.FindNode(nodeId);
        if (!node || (node->type != "ScalarParameter" && node->type != "VectorParameter")) continue;
        const auto it = std::find_if(exposed.begin(), exposed.end(), [nodeId](const GraphExposedParameter& p) {
            return p.id == nodeId;
        });
        if (it != exposed.end()) {
            const int cb = ctx.AllocateParamSlot(*it);
            ctx.nodeParamCb[nodeId] = cb;
        }
    }

    std::uint64_t outputNode = FindMaterialOutputNode(graph);
    ctx.Visit(outputNode);

    std::ostringstream os;
    os << kFrameDeclarations;
    os << kLightingHelpers;

    // Texture declarations (t6+, s3+).
    for (auto& b : ctx.textureBindings) {
        os << "Texture2D graphTex" << (b.textureSlot - 6) << " : register(t" << b.textureSlot << ");\n";
        os << "SamplerState graphSampler" << (b.samplerSlot - 3) << " : register(s" << b.samplerSlot << ");\n";
    }
    if (!ctx.textureBindings.empty()) os << "\n";

    // Graph parameter cbuffer (b3).
    os << "cbuffer GraphMaterialParams : register(b3)\n";
    os << "{\n";
    for (auto& b : ctx.parameterBindings) {
        os << "    float4 graphParam_" << b.cbufferIndex << ";\n";
    }
    if (ctx.parameterBindings.empty()) os << "    float4 graphParam_0;\n";
    os << "};\n\n";

    os << "struct MeshPixelInput\n";
    os << "{\n";
    os << "    float4 position : SV_POSITION;\n";
    os << "    float3 worldPos : TEXCOORD0;\n";
    os << "    float3 worldNormal : TEXCOORD1;\n";
    os << "    float4 vertexColor : COLOR;\n";
    os << "    float2 uv : TEXCOORD2;\n";
    os << "    float viewDepth : TEXCOORD3;\n";
    os << "};\n\n";

    os << "SurfaceEvalResult EvaluateMaterial(MeshPixelInput input)\n";
    os << "{\n";
    os << ctx.code;
    os << "    SurfaceEvalResult result;\n";
    os << "    result.Albedo = float3(0.8f, 0.8f, 0.8f);\n";
    os << "    result.Metallic = 0.0f;\n";
    os << "    result.Roughness = 0.5f;\n";
    os << "    result.Normal = normalize(input.worldNormal);\n";
    os << "    result.Emissive = float3(0.0f, 0.0f, 0.0f);\n";
    os << "    result.Opacity = 1.0f;\n";
    os << "    result.AmbientOcclusion = 1.0f;\n";

    const GraphNode* output = ctx.FindNode(outputNode);
    if (output) {
        auto fieldFor = [&](const std::string& pinName, GraphPinType target, const std::string& field) {
            for (auto& p : output->inputs) {
                if (p.name == pinName) {
                    if (pinName == "Normal" && !ctx.IsInputConnected(*output, p)) return;
                    std::string expr = ctx.GetInputVar(*output, p);
                    GraphPinType t = ctx.GetInputType(*output, p);
                    os << "    result." << field << " = " << SwizzleFor(t, expr, target) << ";\n";
                }
            }
        };
        fieldFor("Base Color", GraphPinType::Float3, "Albedo");
        fieldFor("Metallic", GraphPinType::Float, "Metallic");
        fieldFor("Roughness", GraphPinType::Float, "Roughness");
        fieldFor("Normal", GraphPinType::Float3, "Normal");
        fieldFor("Emissive", GraphPinType::Float3, "Emissive");
        fieldFor("Opacity", GraphPinType::Float, "Opacity");
        fieldFor("Ambient Occlusion", GraphPinType::Float, "AmbientOcclusion");
    }

    os << "    return result;\n";
    os << "}\n\n";

    // Main pixel shader mirroring MeshPS lighting with graph surface eval.
    os << "float4 GraphMeshPS(MeshPixelInput input) : SV_TARGET\n";
    os << "{\n";
    os << "    int viewMode = (int)(sunDirection.w + 0.5f);\n";
    os << "    bool isSelected = false;\n";
    os << "    SurfaceEvalResult s = EvaluateMaterial(input);\n";
    os << "    float3 albedo = s.Albedo;\n";
    os << "    float metallic = saturate(s.Metallic);\n";
    os << "    float roughness = clamp(s.Roughness, 0.04f, 1.0f);\n";
    os << "    float3 N = normalize(s.Normal);\n";
    os << "    float3 emissive = s.Emissive;\n";
    os << "    float alpha = s.Opacity;\n";
    os << "\n";
    os << "    if (viewMode == 1)\n";
    os << "    {\n";
    os << "        float3 unlitCol = albedo + emissive;\n";
    os << "        return float4(unlitCol, alpha);\n";
    os << "    }\n";
    os << "    if (viewMode == 6)\n";
    os << "    {\n";
    os << "        float d = saturate(1.0f - exp(-input.viewDepth * 0.025f));\n";
    os << "        return float4(d, d, d, 1.0f);\n";
    os << "    }\n";
    os << "\n";
    os << "    float2 screenUV = input.position.xy * aoConfig.zw;\n";
    os << "    float aoFactor = s.AmbientOcclusion;\n";
    os << "    if (aoConfig.x > 0.5f)\n";
    os << "    {\n";
    os << "        aoFactor = s.AmbientOcclusion * saturate(AoTex.SampleLevel(LinearClamp, screenUV, 0).r);\n";
    os << "    }\n";
    os << "\n";
    os << "    if (viewMode == 8 || viewMode == 9 || viewMode == 10)\n";
    os << "    {\n";
    os << "        return float4(aoFactor, aoFactor, aoFactor, 1.0f);\n";
    os << "    }\n";
    os << "\n";
    os << "    float3 V = normalize(cameraPosition.xyz - input.worldPos);\n";
    os << "    float NdotV = max(dot(N, V), 0.001f);\n";
    os << "    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);\n";
    os << "\n";
    os << "    if (viewMode == 3)\n";
    os << "    {\n";
    os << "        float3 keyDir = normalize(float3(0.5f, 0.75f, 0.45f));\n";
    os << "        float3 fillDir = normalize(float3(-0.6f, 0.25f, -0.5f));\n";
    os << "        float3 dirs[2] = { keyDir, fillDir };\n";
    os << "        float3 cols[2] = { float3(2.4f, 2.35f, 2.25f), float3(0.55f, 0.68f, 0.82f) };\n";
    os << "        float3 studioLo = float3(0, 0, 0);\n";
    os << "        for (int s2 = 0; s2 < 2; ++s2)\n";
    os << "        {\n";
    os << "            float ndl = max(dot(N, dirs[s2]), 0.0f);\n";
    os << "            if (ndl <= 0.0f) continue;\n";
    os << "            float3 H = normalize(V + dirs[s2]);\n";
    os << "            float NDF = DistributionGGX(max(dot(N, H), 0.0f), roughness);\n";
    os << "            float G = GeometrySmith(NdotV, ndl, roughness);\n";
    os << "            float3 F = FresnelSchlick(max(dot(H, V), 0.0f), F0);\n";
    os << "            float3 kD = (1.0f - F) * (1.0f - metallic);\n";
    os << "            studioLo += (kD * albedo / kPI + (NDF * G * F) / (4.0f * NdotV * ndl + 0.0001f)) * cols[s2] * ndl;\n";
    os << "        }\n";
    os << "        float3 studioAmb = float3(0.14f, 0.16f, 0.18f) * albedo * (1.0f - metallic * 0.4f);\n";
    os << "        return float4(studioAmb + studioLo + emissive, alpha);\n";
    os << "    }\n";
    os << "\n";
    os << "    float3 Lo = float3(0.0f, 0.0f, 0.0f);\n";
    os << "    int count = clamp((int)(environment.w + 0.5f), 0, 16);\n";
    os << "    [loop]\n";
    os << "    for (int i = 0; i < count; ++i)\n";
    os << "    {\n";
    os << "        GpuLight light = lights[i];\n";
    os << "        int type = (int)(light.positionType.w + 0.5f);\n";
    os << "        float3 L = float3(0, 1, 0);\n";
    os << "        float attenuation = 1.0f;\n";
    os << "        float shadow = 1.0f;\n";
    os << "        if (type == 0)\n";
    os << "        {\n";
    os << "            L = normalize(-light.directionRange.xyz);\n";
    os << "            float rawNdotL = max(dot(N, L), 0.0f);\n";
    os << "            if (light.shadowMeta.z > 0.5f)\n";
    os << "            {\n";
    os << "                int dc = 0;\n";
    os << "                float dd = 0.0f;\n";
    os << "                shadow = ComputeCascadedShadowFactor(input.worldPos, N, input.viewDepth, rawNdotL, dc, dd);\n";
    os << "            }\n";
    os << "            else if (light.shadowMeta.x >= 0.0f)\n";
    os << "            {\n";
    os << "                shadow = ComputeLocalShadowFactor((int)round(light.shadowMeta.x), input.worldPos, N, rawNdotL);\n";
    os << "            }\n";
    os << "        }\n";
    os << "        else if (type == 1)\n";
    os << "        {\n";
    os << "            float3 toLight = light.positionType.xyz - input.worldPos;\n";
    os << "            float dist = length(toLight);\n";
    os << "            float range = max(light.directionRange.w, 0.01f);\n";
    os << "            if (dist > range) continue;\n";
    os << "            L = toLight / max(dist, 0.0001f);\n";
    os << "            float ratio = saturate(1.0f - pow(dist / range, 4.0f));\n";
    os << "            attenuation = (ratio * ratio) / (1.0f + dist * dist * 0.35f);\n";
    os << "            int baseSlice = (int)round(light.shadowMeta.x);\n";
    os << "            if (baseSlice >= 0)\n";
    os << "            {\n";
    os << "                shadow = ComputePointShadowFactor(baseSlice, light.positionType.xyz, input.worldPos, N, max(dot(N, L), 0.0f));\n";
    os << "            }\n";
    os << "        }\n";
    os << "        else if (type == 2)\n";
    os << "        {\n";
    os << "            float3 toLight = light.positionType.xyz - input.worldPos;\n";
    os << "            float dist = length(toLight);\n";
    os << "            float range = max(light.directionRange.w, 0.01f);\n";
    os << "            if (dist > range) continue;\n";
    os << "            L = toLight / max(dist, 0.0001f);\n";
    os << "            float theta = dot(L, normalize(-light.directionRange.xyz));\n";
    os << "            float epsilon = max(light.spotParams.x - light.spotParams.y, 0.001f);\n";
    os << "            float cone = saturate((theta - light.spotParams.y) / epsilon);\n";
    os << "            float ratio = saturate(1.0f - pow(dist / range, 4.0f));\n";
    os << "            attenuation = cone * (ratio * ratio) / (1.0f + dist * dist * 0.35f);\n";
    os << "            int spotSlice = (int)round(light.shadowMeta.x);\n";
    os << "            if (spotSlice >= 0)\n";
    os << "            {\n";
    os << "                shadow = ComputeLocalShadowFactor(spotSlice, input.worldPos, N, max(dot(N, L), 0.0f));\n";
    os << "            }\n";
    os << "        }\n";
    os << "        else\n";
    os << "        {\n";
    os << "            float3 rectFwd = normalize(light.directionRange.xyz);\n";
    os << "            float3 refUp = abs(rectFwd.y) < 0.99f ? float3(0, 1, 0) : float3(1, 0, 0);\n";
    os << "            float3 rectRight = normalize(cross(refUp, rectFwd));\n";
    os << "            float3 rectUp = cross(rectFwd, rectRight);\n";
    os << "            float3 rel = input.worldPos - light.positionType.xyz;\n";
    os << "            float halfW = max(light.spotParams.z, 0.05f) * 0.5f;\n";
    os << "            float halfH = max(light.spotParams.w, 0.05f) * 0.5f;\n";
    os << "            float clampedX = clamp(dot(rel, rectRight), -halfW, halfW);\n";
    os << "            float clampedY = clamp(dot(rel, rectUp), -halfH, halfH);\n";
    os << "            float3 closestOnRect = light.positionType.xyz + rectRight * clampedX + rectUp * clampedY;\n";
    os << "            float3 toLight2 = closestOnRect - input.worldPos;\n";
    os << "            float dist2 = length(toLight2);\n";
    os << "            float range2 = max(light.directionRange.w, 0.01f);\n";
    os << "            if (dist2 > range2) continue;\n";
    os << "            L = toLight2 / max(dist2, 0.0001f);\n";
    os << "            float facing = saturate(dot(-L, rectFwd));\n";
    os << "            float areaScale = clamp(sqrt(max(light.spotParams.z * light.spotParams.w, 0.05f)), 0.35f, 3.0f);\n";
    os << "            float ratio2 = saturate(1.0f - pow(dist2 / range2, 4.0f));\n";
    os << "            attenuation = facing * areaScale * (ratio2 * ratio2) / (1.0f + dist2 * dist2 * 0.35f);\n";
    os << "            int rectSlice = (int)round(light.shadowMeta.x);\n";
    os << "            if (rectSlice >= 0)\n";
    os << "            {\n";
    os << "                shadow = ComputeLocalShadowFactor(rectSlice, input.worldPos, N, max(dot(N, L), 0.0f));\n";
    os << "            }\n";
    os << "        }\n";
    os << "        float NdotL = max(dot(N, L), 0.0f);\n";
    os << "        if (NdotL <= 0.0f) continue;\n";
    os << "        float3 H = normalize(V + L);\n";
    os << "        float NDF = DistributionGGX(max(dot(N, H), 0.0f), roughness);\n";
    os << "        float G = GeometrySmith(NdotV, NdotL, roughness);\n";
    os << "        float3 F = FresnelSchlick(max(dot(H, V), 0.0f), F0);\n";
    os << "        float3 kS = F;\n";
    os << "        float3 kD = (1.0f - kS) * (1.0f - metallic);\n";
    os << "        float3 numerator = NDF * G * F;\n";
    os << "        float denominator = 4.0f * NdotV * NdotL + 0.0001f;\n";
    os << "        float3 specular = numerator / denominator;\n";
    os << "        float3 radiance = light.colorIntensity.rgb * light.colorIntensity.w * attenuation * shadow;\n";
    os << "        Lo += (kD * albedo / kPI + specular) * radiance * NdotL;\n";
    os << "    }\n";
    os << "\n";
    os << "    if (viewMode == 4) return float4(1.0f, 1.0f, 1.0f, 1.0f);\n";
    os << "    if (viewMode == 5)\n";
    os << "    {\n";
    os << "        float3 cColors[4] = {\n";
    os << "            float3(0.20f, 0.85f, 0.35f),\n";
    os << "            float3(0.95f, 0.85f, 0.20f),\n";
    os << "            float3(0.95f, 0.45f, 0.15f),\n";
    os << "            float3(0.90f, 0.18f, 0.25f)\n";
    os << "        };\n";
    os << "        float3 tintC = cColors[0];\n";
    os << "        float shade = 0.95f;\n";
    os << "        return float4(lerp(albedo * 0.35f, tintC, 0.55f) * shade, 1.0f);\n";
    os << "    }\n";
    os << "    if (viewMode == 7) return float4(0.0f, 0.25f, 0.0f, 1.0f);\n";
    os << "\n";
    os << "    float hemi = N.y * 0.5f + 0.5f;\n";
    os << "    float3 skyAmbient = environment.y > 0.5f ? float3(0.14f, 0.19f, 0.23f) : float3(0.08f, 0.10f, 0.11f);\n";
    os << "    float3 groundAmbient = float3(0.05f, 0.06f, 0.06f);\n";
    os << "    float3 ambient = lerp(groundAmbient, skyAmbient, hemi) * albedo * (1.0f - metallic * 0.45f) * aoFactor;\n";
    os << "\n";
    os << "    float3 color = ambient + Lo + emissive;\n";
    os << "    if (environment.x > 0.5f)\n";
    os << "    {\n";
    os << "        float dist = length(input.worldPos - cameraPosition.xyz);\n";
    os << "        float fogFactor = saturate(1.0f - exp(-fogColor.w * dist));\n";
    os << "        color = lerp(color, fogColor.rgb, fogFactor);\n";
    os << "    }\n";
    os << "    if (isSelected) color = lerp(color, float3(0.24f, 0.84f, 0.64f), 0.16f);\n";
    os << "    return float4(color, alpha);\n";
    os << "}\n";

    result.hlsl = os.str();
    result.textureBindings = std::move(ctx.textureBindings);
    result.parameterBindings = std::move(ctx.parameterBindings);
    return result;
}

std::uint64_t HashGraphForShader(const MaterialGraph& graph) {
    std::string bytes;
    auto addU64 = [&](std::uint64_t value) {
        for (unsigned shift = 0; shift < 64; shift += 8)
            bytes.push_back(static_cast<char>((value >> shift) & 0xffu));
    };
    auto addFloat = [&](float value) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        addU64(bits);
    };
    auto addString = [&](const std::string& value) {
        addU64(value.size());
        bytes.append(value);
    };

    addU64(graph.version);
    addString(graph.generator);
    const auto dependencyOrder = GetMaterialOutputDependencies(graph);
    std::unordered_set<std::uint64_t> reachable(dependencyOrder.begin(), dependencyOrder.end());
    for (const auto id : dependencyOrder) {
        const auto nodeIt = std::find_if(graph.nodes.begin(), graph.nodes.end(), [id](const GraphNode& node) { return node.id == id; });
        if (nodeIt == graph.nodes.end()) continue;
        const auto& node = *nodeIt;
        addU64(node.id);
        addU64(node.version);
        addString(node.type);
        const bool parameterNode = node.type == "ScalarParameter" || node.type == "VectorParameter" || node.type == "TextureParameter";
        const bool textureNode = node.type == "TextureSample" || node.type == "TextureParameter";
        if (!parameterNode) {
            for (float value : node.params) addFloat(value);
            addU64(static_cast<std::uint64_t>(node.paramCount));
        }
        addU64(node.inputs.size());
        for (auto& p : node.inputs) {
            addU64(p.id);
            addString(p.name);
            addU64(static_cast<std::uint64_t>(p.type));
            const bool linked = std::any_of(graph.links.begin(), graph.links.end(), [&](const GraphLink& link) {
                return link.inputNodeId == node.id && link.inputPinId == p.id;
            });
            if (!linked) for (float value : p.defaultValue) addFloat(value);
        }
        addU64(node.outputs.size());
        for (auto& p : node.outputs) {
            addU64(p.id);
            addString(p.name);
            addU64(static_cast<std::uint64_t>(p.type));
        }
        if (!textureNode && node.type != "ScalarParameter" && node.type != "VectorParameter") addString(node.stringParam);
    }
    std::vector<GraphLink> reachableLinks;
    for (const auto& link : graph.links) {
        if (reachable.count(link.outputNodeId) && reachable.count(link.inputNodeId)) reachableLinks.push_back(link);
    }
    std::sort(reachableLinks.begin(), reachableLinks.end(), [](const GraphLink& a, const GraphLink& b) {
        if (a.inputNodeId != b.inputNodeId) return a.inputNodeId < b.inputNodeId;
        if (a.inputPinId != b.inputPinId) return a.inputPinId < b.inputPinId;
        if (a.outputNodeId != b.outputNodeId) return a.outputNodeId < b.outputNodeId;
        return a.outputPinId < b.outputPinId;
    });
    addU64(reachableLinks.size());
    for (auto& link : reachableLinks) {
        addU64(link.outputNodeId);
        addU64(link.outputPinId);
        addU64(link.inputNodeId);
        addU64(link.inputPinId);
    }
    return XXH64(bytes.data(), bytes.size(), 0x5452414e53444552ull);
}

} // namespace Transdersal::Assets
