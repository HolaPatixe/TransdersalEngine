#include "MaterialIO.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <unordered_set>
#ifdef _WIN32
#include <windows.h>
#endif

namespace Transdersal::Assets {
namespace {
bool Fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}
bool Finite(float v) { return std::isfinite(v); }
std::string SanitizeSingleLine(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c != '\r' && c != '\n') out.push_back(c);
    }
    return out;
}
std::string FloatList(float v) {
    std::ostringstream os;
    os << v;
    return os.str();
}
bool ReadToken(std::istringstream& row, std::string& token) {
    return (row >> token) ? true : false;
}
bool ReadFloat(std::istringstream& row, float& out) {
    return (row >> out) ? true : false;
}
} // namespace

bool MaterialIO::Save(const std::filesystem::path& path, const MaterialData& material, std::string* error) {
    std::filesystem::path tempPath = path;
    tempPath += L".tmp";
    {
        std::ofstream output(tempPath, std::ios::trunc);
        output.imbue(std::locale::classic());
        if (!output) return Fail(error, "Could not create material file: " + path.string());
        output << std::setprecision(7)
            << "TRANSDERSAL_MATERIAL 6\n"
            << "name " << std::quoted(SanitizeSingleLine(material.name)) << '\n'
            << "base_color " << material.baseColor.x << ' ' << material.baseColor.y << ' '
            << material.baseColor.z << ' ' << material.baseColor.w << '\n'
            << "metallic " << (std::clamp)(material.metallic, 0.0f, 1.0f) << '\n'
            << "roughness " << (std::clamp)(material.roughness, 0.04f, 1.0f) << '\n'
            << "ambient_occlusion " << (std::clamp)(material.ambientOcclusion, 0.0f, 1.0f) << '\n'
            << "uv_tiling " << material.uvTiling.x << ' ' << material.uvTiling.y << '\n'
            << "uv_offset " << material.uvOffset.x << ' ' << material.uvOffset.y << '\n'
            << "emissive " << material.emissiveColor.x << ' ' << material.emissiveColor.y << ' '
            << material.emissiveColor.z << ' ' << (std::max)(0.0f, material.emissiveIntensity) << '\n'
            << "opacity " << (std::clamp)(material.opacity, 0.0f, 1.0f) << '\n'
            << "two_sided " << (material.twoSided ? 1 : 0) << '\n'
            << "shader " << std::quoted(material.shader.empty() ? std::string("StandardPBR") : SanitizeSingleLine(material.shader)) << '\n'
            << "albedo_texture " << std::quoted(SanitizeSingleLine(material.albedoTexture)) << '\n'
            << "normal_texture " << std::quoted(SanitizeSingleLine(material.normalTexture)) << '\n'
            << "roughness_texture " << std::quoted(SanitizeSingleLine(material.roughnessTexture)) << '\n'
            << "metallic_texture " << std::quoted(SanitizeSingleLine(material.metallicTexture)) << '\n'
            << "ao_texture " << std::quoted(SanitizeSingleLine(material.aoTexture)) << '\n'
            << "emissive_texture " << std::quoted(SanitizeSingleLine(material.emissiveTexture)) << '\n'
            << "use_graph " << (material.useGraph ? 1 : 0) << '\n'
            << "material_instance " << (material.isMaterialInstance ? 1 : 0) << '\n'
            << "parent_material " << std::quoted(SanitizeSingleLine(material.parentMaterial)) << '\n'
            << "preview_primitive " << (std::min)(2, static_cast<int>(material.previewPrimitive)) << '\n';

        if (material.useGraph && !material.isMaterialInstance) {
            output << "graph_begin\n";
            output << "graph_meta " << material.graph.version << " "
                << std::quoted(SanitizeSingleLine(material.graph.generator)) << '\n';
            for (const auto& record : material.graph.preservedData)
                output << "graph_extra " << std::quoted(SanitizeSingleLine(record)) << '\n';
            for (const auto& node : material.graph.nodes) {
                output << "node " << node.id << " " << node.version << " "
                    << std::quoted(SanitizeSingleLine(node.type)) << " "
                    << std::quoted(SanitizeSingleLine(node.label)) << " "
                    << FloatList(node.position.x) << " " << FloatList(node.position.y) << " "
                    << FloatList(node.params[0]) << " " << FloatList(node.params[1]) << " "
                    << FloatList(node.params[2]) << " " << FloatList(node.params[3]) << " "
                    << node.paramCount << " "
                    << std::quoted(SanitizeSingleLine(node.stringParam)) << '\n';
                for (const auto& pin : node.inputs) {
                    output << "pin_in " << pin.id << " "
                        << std::quoted(SanitizeSingleLine(pin.name)) << " "
                        << (pin.rawTypeValue ? pin.rawTypeValue : static_cast<std::uint32_t>(pin.type)) << " 0 "
                        << FloatList(pin.defaultValue[0]) << " " << FloatList(pin.defaultValue[1]) << " "
                        << FloatList(pin.defaultValue[2]) << " " << FloatList(pin.defaultValue[3]) << " "
                        << pin.defaultCount << '\n';
                }
                for (const auto& pin : node.outputs) {
                    output << "pin_out " << pin.id << " "
                        << std::quoted(SanitizeSingleLine(pin.name)) << " "
                        << (pin.rawTypeValue ? pin.rawTypeValue : static_cast<std::uint32_t>(pin.type)) << " 1 "
                        << FloatList(pin.defaultValue[0]) << " " << FloatList(pin.defaultValue[1]) << " "
                        << FloatList(pin.defaultValue[2]) << " " << FloatList(pin.defaultValue[3]) << " "
                        << pin.defaultCount << '\n';
                }
                for (const auto& record : node.preservedData)
                    output << "node_extra " << std::quoted(SanitizeSingleLine(record)) << '\n';
            }
            for (const auto& link : material.graph.links) {
                output << "link " << link.id << " " << link.outputNodeId << " " << link.outputPinId << " "
                    << link.inputNodeId << " " << link.inputPinId << '\n';
            }
            for (const auto& p : material.graph.exposedParameters) {
                output << "param " << p.id << " "
                    << std::quoted(SanitizeSingleLine(p.name)) << " "
                    << (p.rawTypeValue ? p.rawTypeValue : static_cast<std::uint32_t>(p.type)) << " "
                    << FloatList(p.defaultValue[0]) << " " << FloatList(p.defaultValue[1]) << " "
                    << FloatList(p.defaultValue[2]) << " " << FloatList(p.defaultValue[3]) << " "
                    << p.defaultCount << '\n';
            }
            output << "graph_end\n";
        }

        const auto& parameterValues = material.isMaterialInstance ? material.instanceParameterOverrides : material.graphParameterValues;
        const auto& textureValues = material.isMaterialInstance ? material.instanceTextureOverrides : material.graphTextureValues;
        for (const auto& kv : parameterValues) {
            output << "gparam " << std::quoted(SanitizeSingleLine(kv.first)) << " "
                << FloatList(kv.second.x) << " " << FloatList(kv.second.y) << " "
                << FloatList(kv.second.z) << " " << FloatList(kv.second.w) << '\n';
        }
        for (const auto& kv : textureValues) {
            output << "gtex " << std::quoted(SanitizeSingleLine(kv.first)) << " "
                << std::quoted(SanitizeSingleLine(kv.second)) << '\n';
        }

        output.flush();
        if (!output) {
            std::error_code ignored;
            std::filesystem::remove(tempPath, ignored);
            return Fail(error, "Failed writing material file: " + path.string());
        }
    }
#ifdef _WIN32
    if (!MoveFileExW(tempPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD code = GetLastError();
        std::error_code ignored;
        std::filesystem::remove(tempPath, ignored);
        return Fail(error, "Could not atomically replace material file (Windows error " + std::to_string(code) + "): " + path.string());
    }
#else
    std::error_code ec;
    std::filesystem::rename(tempPath, path, ec);
    if (ec) {
        std::error_code ignored;
        std::filesystem::remove(tempPath, ignored);
        return Fail(error, "Could not atomically replace material file: " + path.string());
    }
#endif
    if (error) error->clear();
    return true;
}

bool MaterialIO::Load(const std::filesystem::path& path, MaterialData& material, std::string* error) {
    std::ifstream input(path);
    input.imbue(std::locale::classic());
    if (!input) return Fail(error, "Could not open material file: " + path.string());
    std::string line;
    if (!std::getline(input, line))
        return Fail(error, "Empty material file.");
    std::istringstream header(line);
    header.imbue(std::locale::classic());
    std::string magic;
    std::uint32_t version = 1;
    header >> magic;
    if (magic != "TRANSDERSAL_MATERIAL")
        return Fail(error, "Invalid .tmat header.");
    // Version history: 1 = planar material, 2 = adds the Material Graph block,
    // 3 = adds PBR texture channels / UV transform, 4 = graph and node versions,
    // generator id and future pin preservation, 5 = material instances,
    // 6 = material preview geometry.
    if (header >> version && version > 6)
        return Fail(error, "Unsupported .tmat version " + std::to_string(version) + ".");

    MaterialData loaded;
    std::size_t lineNum = 1;
    bool inGraphBlock = false;
    while (std::getline(input, line)) {
        ++lineNum;
        if (line.empty()) continue;
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        std::string key;
        row >> key;
        if (key == "name") {
            if (!(row >> std::quoted(loaded.name))) return Fail(error, "Invalid material name at line " + std::to_string(lineNum));
        } else if (key == "base_color") {
            if (!(row >> loaded.baseColor.x >> loaded.baseColor.y >> loaded.baseColor.z >> loaded.baseColor.w)
                || !Finite(loaded.baseColor.x) || !Finite(loaded.baseColor.y) || !Finite(loaded.baseColor.z) || !Finite(loaded.baseColor.w))
                return Fail(error, "Invalid base_color at line " + std::to_string(lineNum));
        } else if (key == "metallic") {
            if (!(row >> loaded.metallic) || !Finite(loaded.metallic)) return Fail(error, "Invalid metallic at line " + std::to_string(lineNum));
            loaded.metallic = (std::clamp)(loaded.metallic, 0.0f, 1.0f);
        } else if (key == "roughness") {
            if (!(row >> loaded.roughness) || !Finite(loaded.roughness)) return Fail(error, "Invalid roughness at line " + std::to_string(lineNum));
            loaded.roughness = (std::clamp)(loaded.roughness, 0.04f, 1.0f);
        } else if (key == "ambient_occlusion") {
            if (!(row >> loaded.ambientOcclusion) || !Finite(loaded.ambientOcclusion))
                return Fail(error, "Invalid ambient_occlusion at line " + std::to_string(lineNum));
            loaded.ambientOcclusion = (std::clamp)(loaded.ambientOcclusion, 0.0f, 1.0f);
        } else if (key == "uv_tiling") {
            if (!(row >> loaded.uvTiling.x >> loaded.uvTiling.y)
                || !Finite(loaded.uvTiling.x) || !Finite(loaded.uvTiling.y))
                return Fail(error, "Invalid uv_tiling at line " + std::to_string(lineNum));
        } else if (key == "uv_offset") {
            if (!(row >> loaded.uvOffset.x >> loaded.uvOffset.y)
                || !Finite(loaded.uvOffset.x) || !Finite(loaded.uvOffset.y))
                return Fail(error, "Invalid uv_offset at line " + std::to_string(lineNum));
        } else if (key == "emissive") {
            if (!(row >> loaded.emissiveColor.x >> loaded.emissiveColor.y >> loaded.emissiveColor.z >> loaded.emissiveIntensity)
                || !Finite(loaded.emissiveColor.x) || !Finite(loaded.emissiveColor.y) || !Finite(loaded.emissiveColor.z) || !Finite(loaded.emissiveIntensity))
                return Fail(error, "Invalid emissive at line " + std::to_string(lineNum));
        } else if (key == "opacity") {
            if (!(row >> loaded.opacity) || !Finite(loaded.opacity)) return Fail(error, "Invalid opacity at line " + std::to_string(lineNum));
            loaded.opacity = (std::clamp)(loaded.opacity, 0.0f, 1.0f);
        } else if (key == "two_sided") {
            int flag = 0;
            if (!(row >> flag)) return Fail(error, "Invalid two_sided at line " + std::to_string(lineNum));
            loaded.twoSided = flag != 0;
        } else if (key == "shader") {
            if (!(row >> std::quoted(loaded.shader))) return Fail(error, "Invalid shader at line " + std::to_string(lineNum));
        } else if (key == "albedo_texture") {
            if (!(row >> std::quoted(loaded.albedoTexture))) return Fail(error, "Invalid albedo_texture at line " + std::to_string(lineNum));
        } else if (key == "normal_texture") {
            if (!(row >> std::quoted(loaded.normalTexture))) return Fail(error, "Invalid normal_texture at line " + std::to_string(lineNum));
        } else if (key == "roughness_texture") {
            if (!(row >> std::quoted(loaded.roughnessTexture))) return Fail(error, "Invalid roughness_texture at line " + std::to_string(lineNum));
        } else if (key == "metallic_texture") {
            if (!(row >> std::quoted(loaded.metallicTexture))) return Fail(error, "Invalid metallic_texture at line " + std::to_string(lineNum));
        } else if (key == "ao_texture") {
            if (!(row >> std::quoted(loaded.aoTexture))) return Fail(error, "Invalid ao_texture at line " + std::to_string(lineNum));
        } else if (key == "emissive_texture") {
            if (!(row >> std::quoted(loaded.emissiveTexture))) return Fail(error, "Invalid emissive_texture at line " + std::to_string(lineNum));
        } else if (key == "use_graph") {
            int flag = 0;
            if (!(row >> flag)) return Fail(error, "Invalid use_graph at line " + std::to_string(lineNum));
            loaded.useGraph = flag != 0;
        } else if (key == "material_instance") {
            int flag = 0;
            if (!(row >> flag)) return Fail(error, "Invalid material_instance at line " + std::to_string(lineNum));
            loaded.isMaterialInstance = flag != 0;
        } else if (key == "parent_material") {
            if (!(row >> std::quoted(loaded.parentMaterial))) return Fail(error, "Invalid parent_material at line " + std::to_string(lineNum));
            loaded.parentMaterial = SanitizeSingleLine(loaded.parentMaterial);
        } else if (key == "preview_primitive") {
            int primitive = 2;
            if (!(row >> primitive) || primitive < 0 || primitive > 2)
                return Fail(error, "Invalid preview_primitive at line " + std::to_string(lineNum));
            loaded.previewPrimitive = static_cast<std::uint8_t>(primitive);
        } else if (key == "graph_begin") {
            inGraphBlock = true;
        } else if (key == "graph_end") {
            inGraphBlock = false;
        } else if (inGraphBlock) {
            if (key == "graph_meta") {
                std::string generator;
                if (!(row >> loaded.graph.version >> std::quoted(generator)))
                    return Fail(error, "Invalid graph metadata at line " + std::to_string(lineNum));
                loaded.graph.generator = SanitizeSingleLine(generator);
            } else if (key == "graph_extra") {
                std::string record;
                if (!(row >> std::quoted(record))) return Fail(error, "Invalid graph extension record at line " + std::to_string(lineNum));
                loaded.graph.preservedData.push_back(std::move(record));
            } else if (key == "node_extra") {
                std::string record;
                if (loaded.graph.nodes.empty() || !(row >> std::quoted(record)))
                    return Fail(error, "Invalid node extension record at line " + std::to_string(lineNum));
                loaded.graph.nodes.back().preservedData.push_back(std::move(record));
            } else if (key == "node") {
                GraphNode node;
                std::string type, label;
                if (version >= 4) {
                    if (!(row >> node.id >> node.version >> std::quoted(type) >> std::quoted(label)
                        >> node.position.x >> node.position.y
                        >> node.params[0] >> node.params[1] >> node.params[2] >> node.params[3]
                        >> node.paramCount >> std::quoted(node.stringParam)))
                        return Fail(error, "Invalid node at line " + std::to_string(lineNum));
                } else if (!(row >> node.id >> std::quoted(type) >> std::quoted(label)
                >> node.position.x >> node.position.y
                >> node.params[0] >> node.params[1] >> node.params[2] >> node.params[3]
                >> node.paramCount >> std::quoted(node.stringParam))) {
                    return Fail(error, "Invalid node at line " + std::to_string(lineNum));
                }
                std::string trailing;
                std::getline(row, trailing);
                const auto extra = trailing.find_first_not_of(" \t\r");
                if (extra != std::string::npos) node.preservedData.push_back("node_tail " + trailing.substr(extra));
                if (!Finite(node.position.x) || !Finite(node.position.y)
                    || !Finite(node.params[0]) || !Finite(node.params[1])
                    || !Finite(node.params[2]) || !Finite(node.params[3]))
                    return Fail(error, "Invalid node values at line " + std::to_string(lineNum));
                node.type = SanitizeSingleLine(type);
                node.label = SanitizeSingleLine(label);
                node.stringParam = SanitizeSingleLine(node.stringParam);
                if (node.paramCount < 0) node.paramCount = 0;
                if (node.paramCount > 4) node.paramCount = 4;
                loaded.graph.nodes.push_back(std::move(node));
            } else if (key == "pin_in" || key == "pin_out") {
                if (loaded.graph.nodes.empty()) return Fail(error, "Pin declared before any node at line " + std::to_string(lineNum));
                GraphNode& node = loaded.graph.nodes.back();
                GraphPin pin;
                pin.nodeId = node.id;
                pin.isOutput = (key == "pin_out");
                std::uint64_t pinId = 0;
                std::string name;
                int typeInt = 0, isOutput = 0, defaultCount = 1;
                if (!(row >> pinId >> std::quoted(name) >> typeInt >> isOutput
                    >> pin.defaultValue[0] >> pin.defaultValue[1] >> pin.defaultValue[2] >> pin.defaultValue[3]
                    >> defaultCount))
                    return Fail(error, "Invalid pin at line " + std::to_string(lineNum));
                if (!Finite(pin.defaultValue[0]) || !Finite(pin.defaultValue[1]) ||
                    !Finite(pin.defaultValue[2]) || !Finite(pin.defaultValue[3]))
                    return Fail(error, "Invalid pin default value at line " + std::to_string(lineNum));
                pin.id = pinId;
                pin.name = SanitizeSingleLine(name);
                if (typeInt >= static_cast<int>(GraphPinType::Float) && typeInt <= static_cast<int>(GraphPinType::Sampler))
                    pin.type = static_cast<GraphPinType>(typeInt);
                else {
                    pin.type = GraphPinType::Invalid;
                    pin.rawTypeValue = static_cast<std::uint32_t>(typeInt);
                }
                pin.defaultCount = defaultCount > 0 ? defaultCount : 1;
                std::string trailing;
                std::getline(row, trailing);
                const auto extra = trailing.find_first_not_of(" \t\r");
                if (extra != std::string::npos) node.preservedData.push_back("pin_tail " + trailing.substr(extra));
                if (pin.isOutput) node.outputs.push_back(std::move(pin));
                else node.inputs.push_back(std::move(pin));
            } else if (key == "link") {
                GraphLink link;
                if (!(row >> link.id >> link.outputNodeId >> link.outputPinId >> link.inputNodeId >> link.inputPinId))
                    return Fail(error, "Invalid link at line " + std::to_string(lineNum));
                loaded.graph.links.push_back(link);
            } else if (key == "param") {
                GraphExposedParameter p;
                std::string name;
                int typeInt = 0, defaultCount = 1;
                // Files written by this build start with the parameter id; accept
                // older files that wrote only the quoted name.
                const std::streampos afterKey = row.tellg();
                std::uint64_t paramId = 0;
                bool hasId = false;
                if (row >> paramId) {
                    hasId = static_cast<bool>(row >> std::quoted(name));
                }
                if (!hasId) {
                    name.clear();
                    paramId = 0;
                    row.clear();
                    if (afterKey != std::streampos(-1)) row.seekg(afterKey);
                    if (!(row >> std::quoted(name))) return Fail(error, "Invalid exposed parameter at line " + std::to_string(lineNum));
                }
                p.id = paramId;
                if (!(row >> typeInt
                    >> p.defaultValue[0] >> p.defaultValue[1] >> p.defaultValue[2] >> p.defaultValue[3]
                    >> defaultCount))
                    return Fail(error, "Invalid exposed parameter at line " + std::to_string(lineNum));
                if (!Finite(p.defaultValue[0]) || !Finite(p.defaultValue[1]) ||
                    !Finite(p.defaultValue[2]) || !Finite(p.defaultValue[3]))
                    return Fail(error, "Invalid exposed parameter default at line " + std::to_string(lineNum));
                p.name = SanitizeSingleLine(name);
                if (typeInt >= static_cast<int>(GraphPinType::Float) && typeInt <= static_cast<int>(GraphPinType::Sampler))
                    p.type = static_cast<GraphPinType>(typeInt);
                else {
                    p.type = GraphPinType::Invalid;
                    p.rawTypeValue = static_cast<std::uint32_t>(typeInt);
                }
                p.defaultCount = defaultCount > 0 ? defaultCount : 1;
                loaded.graph.exposedParameters.push_back(std::move(p));
            } else {
                if (!loaded.graph.nodes.empty()) loaded.graph.nodes.back().preservedData.push_back(line);
                else loaded.graph.preservedData.push_back(line);
            }
        } else if (key == "gparam") {
            std::string name;
            Vec4 v{0.0f, 0.0f, 0.0f, 0.0f};
            if (!(row >> std::quoted(name) >> v.x >> v.y >> v.z >> v.w))
                return Fail(error, "Invalid graph parameter value at line " + std::to_string(lineNum));
            loaded.graphParameterValues[SanitizeSingleLine(name)] = v;
        } else if (key == "gtex") {
            std::string nodeId, path;
            if (!(row >> std::quoted(nodeId) >> std::quoted(path)))
                return Fail(error, "Invalid graph texture value at line " + std::to_string(lineNum));
            loaded.graphTextureValues[SanitizeSingleLine(nodeId)] = SanitizeSingleLine(path);
        }
    }

    // Assign pin ids sequentially when missing (backward compat for hand-edited files).
    std::uint64_t nextPin = 1;
    for (auto& node : loaded.graph.nodes) {
        for (auto& pin : node.inputs) if (pin.id == 0) pin.id = nextPin++;
        for (auto& pin : node.outputs) if (pin.id == 0) pin.id = nextPin++;
    }
    // Assign link ids when missing.
    std::uint64_t nextLink = 1;
    for (auto& link : loaded.graph.links) if (link.id == 0) link.id = nextLink++;

    material = std::move(loaded);
    if (error) error->clear();
    return true;
}

namespace {
bool LoadMaterialResolved(const std::filesystem::path& root, const std::filesystem::path& relativePath,
    MaterialData& material, std::string* error, std::unordered_set<std::string>& visiting) {
    const std::string key = std::string(reinterpret_cast<const char*>(relativePath.lexically_normal().generic_u8string().c_str()));
    if (!visiting.insert(key).second) return Fail(error, "Material instance cycle detected at '" + key + "'.");

    MaterialData raw;
    if (!MaterialIO::Load(root / relativePath, raw, error)) {
        visiting.erase(key);
        return false;
    }
    if (!raw.isMaterialInstance) {
        material = std::move(raw);
        visiting.erase(key);
        return true;
    }
    if (raw.parentMaterial.empty()) {
        visiting.erase(key);
        return Fail(error, "Material instance has no parent material reference.");
    }

    MaterialData resolvedParent;
    if (!LoadMaterialResolved(root, std::filesystem::u8path(raw.parentMaterial), resolvedParent, error, visiting)) {
        visiting.erase(key);
        return false;
    }
    MaterialData resolved = std::move(resolvedParent);
    resolved.name = raw.name;
    resolved.isMaterialInstance = true;
    resolved.parentMaterial = raw.parentMaterial;
    resolved.previewPrimitive = raw.previewPrimitive;
    resolved.inheritedGraphParameterValues = resolved.graphParameterValues;
    resolved.inheritedGraphTextureValues = resolved.graphTextureValues;
    resolved.instanceParameterOverrides = raw.graphParameterValues;
    resolved.instanceTextureOverrides = raw.graphTextureValues;
    for (const auto& value : raw.graphParameterValues) resolved.graphParameterValues[value.first] = value.second;
    for (const auto& value : raw.graphTextureValues) resolved.graphTextureValues[value.first] = value.second;
    material = std::move(resolved);
    visiting.erase(key);
    return true;
}
} // namespace

bool MaterialIO::LoadResolved(const std::filesystem::path& projectRoot, const std::filesystem::path& relativePath,
    MaterialData& material, std::string* error) {
    std::unordered_set<std::string> visiting;
    return LoadMaterialResolved(projectRoot, relativePath, material, error, visiting);
}

} // namespace Transdersal::Assets
