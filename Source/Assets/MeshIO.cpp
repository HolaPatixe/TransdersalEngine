#include "MeshIO.h"

#include <algorithm>
#include <array>
#include <cwctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <unordered_map>
#include <vector>

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <meshoptimizer.h>

namespace Transdersal::Assets {
namespace {
constexpr char kMagic[8] = {'T','D','R','S','M','E','S','H'};
constexpr std::uint32_t kVersionV1 = 1;
constexpr std::uint32_t kVersionV2 = 2;
constexpr std::uint32_t kVertexStrideV1 = sizeof(float) * 10;
constexpr std::uint32_t kVertexStrideV2 = sizeof(Vertex);
constexpr std::uint32_t kMaxVertices = 20'000'000;
constexpr std::uint32_t kMaxIndices = 60'000'000;

bool Fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

void Normalize(float normal[3]) {
    const float lengthSquared = normal[0]*normal[0] + normal[1]*normal[1] + normal[2]*normal[2];
    if (lengthSquared <= 1e-16f) { normal[0]=0.0f; normal[1]=1.0f; normal[2]=0.0f; return; }
    const float inverseLength = 1.0f / std::sqrt(lengthSquared);
    for (int axis=0;axis<3;++axis) normal[axis] *= inverseLength;
}

struct ObjKey {
    int position;
    int texcoord;
    int normal;
    bool operator==(const ObjKey& other) const noexcept {
        return position == other.position && texcoord == other.texcoord && normal == other.normal;
    }
};

struct ObjKeyHash {
    std::size_t operator()(const ObjKey& key) const noexcept {
        const std::size_t a = static_cast<std::size_t>(static_cast<std::uint32_t>(key.position));
        const std::size_t b = static_cast<std::size_t>(static_cast<std::uint32_t>(key.texcoord));
        const std::size_t c = static_cast<std::size_t>(static_cast<std::uint32_t>(key.normal));
        std::size_t h = a * 0x9e3779b185ebca87ull;
        h ^= b + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
        h ^= c + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
        return h;
    }
};

bool ResolveObjIndex(int index, std::size_t count, int& resolved) {
    if (index == 0) return false;
    const long long value = index > 0 ? static_cast<long long>(index) - 1 : static_cast<long long>(count) + index;
    if (value < 0 || value >= static_cast<long long>(count)) return false;
    resolved = static_cast<int>(value);
    return true;
}

bool ParseObjReference(const std::string& token, std::size_t positionCount, std::size_t texcoordCount,
    std::size_t normalCount, int& position, int& texcoord, int& normal) {
    const std::size_t firstSlash = token.find('/');
    const std::string positionText = token.substr(0, firstSlash);
    try {
        std::size_t consumed = 0;
        const int rawPosition = std::stoi(positionText, &consumed);
        if (consumed != positionText.size() || !ResolveObjIndex(rawPosition, positionCount, position)) return false;
        texcoord = -1;
        normal = -1;
        if (firstSlash == std::string::npos) return true;
        const std::size_t secondSlash = token.find('/', firstSlash + 1);
        const std::string texcoordText = secondSlash == std::string::npos
            ? token.substr(firstSlash + 1)
            : token.substr(firstSlash + 1, secondSlash - firstSlash - 1);
        if (!texcoordText.empty()) {
            const int rawTex = std::stoi(texcoordText, &consumed);
            if (consumed != texcoordText.size() || !ResolveObjIndex(rawTex, texcoordCount, texcoord)) return false;
        }
        if (secondSlash == std::string::npos || secondSlash + 1 >= token.size()) return true;
        const std::string normalText = token.substr(secondSlash + 1);
        const int rawNormal = std::stoi(normalText, &consumed);
        return consumed == normalText.size() && ResolveObjIndex(rawNormal, normalCount, normal);
    } catch (...) {
        return false;
    }
}

void AddObjVertex(const ObjKey& key, const std::vector<Vertex>& sourcePositions,
    const std::vector<std::array<float,2>>& sourceTexcoords,
    const std::vector<std::array<float,3>>& sourceNormals, MeshData& mesh,
    std::unordered_map<ObjKey, Index, ObjKeyHash>& lookup, std::vector<bool>& explicitNormals, Index& result) {
    const auto found = lookup.find(key);
    if (found != lookup.end()) { result = found->second; return; }
    Vertex vertex = sourcePositions[static_cast<std::size_t>(key.position)];
    if (key.texcoord >= 0) {
        const auto& uv = sourceTexcoords[static_cast<std::size_t>(key.texcoord)];
        vertex.uv[0] = uv[0];
        vertex.uv[1] = uv[1];
    }
    if (key.normal >= 0) {
        const auto& normal = sourceNormals[static_cast<std::size_t>(key.normal)];
        vertex.normal[0] = normal[0]; vertex.normal[1] = normal[1]; vertex.normal[2] = normal[2];
        Normalize(vertex.normal);
    } else {
        vertex.normal[0] = vertex.normal[1] = vertex.normal[2] = 0.0f;
    }
    result = static_cast<Index>(mesh.vertices.size());
    mesh.vertices.push_back(vertex);
    explicitNormals.push_back(key.normal >= 0);
    lookup.emplace(key, result);
}

void WriteU32(std::ostream& output, std::uint32_t value) {
    const char bytes[4] = {static_cast<char>(value), static_cast<char>(value >> 8u),
        static_cast<char>(value >> 16u), static_cast<char>(value >> 24u)};
    output.write(bytes, sizeof(bytes));
}

bool ReadU32(std::istream& input, std::uint32_t& value) {
    unsigned char bytes[4]{};
    if (!input.read(reinterpret_cast<char*>(bytes), sizeof(bytes))) return false;
    value = static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8u)
        | (static_cast<std::uint32_t>(bytes[2]) << 16u) | (static_cast<std::uint32_t>(bytes[3]) << 24u);
    return true;
}

std::uint32_t FloatBits(float value) {
    std::uint32_t bits{};
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

std::uint32_t HashBytes(const std::vector<unsigned char>& bytes) {
    std::uint32_t hash = 2166136261u;
    for (unsigned char byte : bytes) { hash ^= byte; hash *= 16777619u; }
    return hash;
}

void AppendU32(std::vector<unsigned char>& bytes, std::uint32_t value) {
    bytes.push_back(static_cast<unsigned char>(value));
    bytes.push_back(static_cast<unsigned char>(value >> 8u));
    bytes.push_back(static_cast<unsigned char>(value >> 16u));
    bytes.push_back(static_cast<unsigned char>(value >> 24u));
}

bool ReadPayloadU32(const std::vector<unsigned char>& bytes, std::size_t& offset, std::uint32_t& value) {
    if (offset + 4u > bytes.size()) return false;
    value = static_cast<std::uint32_t>(bytes[offset]) | (static_cast<std::uint32_t>(bytes[offset+1]) << 8u)
        | (static_cast<std::uint32_t>(bytes[offset+2]) << 16u) | (static_cast<std::uint32_t>(bytes[offset+3]) << 24u);
    offset += 4u;
    return true;
}

bool AppendAssimpNode(const aiScene& scene, const aiNode& node, const aiMatrix4x4& parentTransform,
    MeshData& output, std::string* error) {
    const aiMatrix4x4 transform = parentTransform * node.mTransformation;
    aiMatrix3x3 normalTransform(transform);
    const float transformDeterminant = normalTransform.Determinant();
    const bool mirrored = transformDeterminant < 0.0f;
    if (std::abs(transformDeterminant) > 1e-12f) normalTransform.Inverse().Transpose();

    for (unsigned int meshIndex = 0; meshIndex < node.mNumMeshes; ++meshIndex) {
        const unsigned int sceneMeshIndex = node.mMeshes[meshIndex];
        if (sceneMeshIndex >= scene.mNumMeshes || !scene.mMeshes[sceneMeshIndex])
            return Fail(error, "Imported scene contains an invalid mesh reference.");
        const aiMesh& source = *scene.mMeshes[sceneMeshIndex];
        if (source.mNumVertices == 0) continue;
        if (output.vertices.size() + source.mNumVertices > kMaxVertices)
            return Fail(error, "Imported mesh exceeds Transdersal vertex limits.");
        const Index base = static_cast<Index>(output.vertices.size());

        for (unsigned int i = 0; i < source.mNumVertices; ++i) {
            const aiVector3D position = transform * source.mVertices[i];
            Vertex vertex{};
            vertex.position[0] = position.x;
            vertex.position[1] = position.y;
            vertex.position[2] = position.z;
            vertex.color[0] = vertex.color[1] = vertex.color[2] = 1.0f;
            vertex.color[3] = 0.10f; // Transdersal reserves w for its material tag.

            if (source.HasNormals()) {
                aiVector3D normal = normalTransform * source.mNormals[i];
                if (normal.SquareLength() > 1e-12f) normal.Normalize();
                vertex.normal[0] = normal.x;
                vertex.normal[1] = normal.y;
                vertex.normal[2] = normal.z;
            }
            if (source.HasTextureCoords(0)) {
                vertex.uv[0] = source.mTextureCoords[0][i].x;
                vertex.uv[1] = source.mTextureCoords[0][i].y;
            }
            if (source.HasVertexColors(0)) {
                const aiColor4D& color = source.mColors[0][i];
                vertex.color[0] = color.r;
                vertex.color[1] = color.g;
                vertex.color[2] = color.b;
            }
            output.vertices.push_back(vertex);
        }

        for (unsigned int faceIndex = 0; faceIndex < source.mNumFaces; ++faceIndex) {
            const aiFace& face = source.mFaces[faceIndex];
            if (face.mNumIndices != 3) continue;
            for (unsigned int corner = 0; corner < 3; ++corner) {
                const unsigned int sourceCorner = mirrored && corner > 0 ? 3u - corner : corner;
                if (face.mIndices[sourceCorner] >= source.mNumVertices)
                    return Fail(error, "Imported mesh contains an out-of-range triangle index.");
                output.indices.push_back(base + face.mIndices[sourceCorner]);
                if (output.indices.size() > kMaxIndices)
                    return Fail(error, "Imported mesh exceeds Transdersal index limits.");
            }
        }
    }

    for (unsigned int child = 0; child < node.mNumChildren; ++child) {
        if (!node.mChildren[child] || !AppendAssimpNode(scene, *node.mChildren[child], transform, output, error))
            return false;
    }
    return true;
}

bool OptimizeImportedMesh(MeshData& mesh, std::string* error) {
    if (!mesh.HasValidIndices()) return Fail(error, "Imported scene contains no valid triangle geometry.");
    std::vector<Index> cacheOptimized(mesh.indices.size());
    meshopt_optimizeVertexCache(cacheOptimized.data(), mesh.indices.data(), mesh.indices.size(), mesh.vertices.size());

    std::vector<Index> overdrawOptimized(mesh.indices.size());
    meshopt_optimizeOverdraw(overdrawOptimized.data(), cacheOptimized.data(), cacheOptimized.size(),
        reinterpret_cast<const float*>(mesh.vertices.data()), mesh.vertices.size(), sizeof(Vertex), 1.05f);

    std::vector<Vertex> fetchOptimized(mesh.vertices.size());
    const std::size_t optimizedVertexCount = meshopt_optimizeVertexFetch(fetchOptimized.data(),
        overdrawOptimized.data(), overdrawOptimized.size(), mesh.vertices.data(), mesh.vertices.size(), sizeof(Vertex));
    fetchOptimized.resize(optimizedVertexCount);
    mesh.indices = std::move(overdrawOptimized);
    mesh.vertices = std::move(fetchOptimized);
    return mesh.HasValidIndices();
}
}

bool MeshIO::ReadObj(const std::filesystem::path& path, MeshData& mesh, std::string* error) {
    std::ifstream input(path);
    input.imbue(std::locale::classic());
    if (!input) return Fail(error, "Could not open OBJ: " + path.string());

    std::vector<Vertex> positions;
    std::vector<std::array<float,2>> texcoords;
    std::vector<std::array<float,3>> normals;
    MeshData parsed;
    std::unordered_map<ObjKey, Index, ObjKeyHash> lookup;
    std::vector<bool> explicitNormals;
    std::string line;
    std::size_t lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        std::string kind;
        row >> kind;
        if (kind.empty() || kind[0] == '#') continue;
        if (kind == "v") {
            Vertex vertex{};
            vertex.color[0] = vertex.color[1] = vertex.color[2] = 1.0f;
            vertex.color[3] = 0.10f;
            if (!(row >> vertex.position[0] >> vertex.position[1] >> vertex.position[2])
                || !std::isfinite(vertex.position[0]) || !std::isfinite(vertex.position[1]) || !std::isfinite(vertex.position[2]))
                return Fail(error, "Malformed vertex at line " + std::to_string(lineNumber));
            std::vector<float> extra;
            float value = 0.0f;
            while (row >> value) {
                if (!std::isfinite(value)) return Fail(error, "Non-finite vertex attribute at line " + std::to_string(lineNumber));
                extra.push_back(value);
            }
            if (extra.size() >= 3) {
                vertex.color[0]=extra[0]; vertex.color[1]=extra[1]; vertex.color[2]=extra[2];
                if (extra.size() >= 4) vertex.color[3]=extra[3];
            }
            positions.push_back(vertex);
        } else if (kind == "vt") {
            std::array<float,2> uv{};
            if (!(row >> uv[0] >> uv[1]) || !std::isfinite(uv[0]) || !std::isfinite(uv[1]))
                return Fail(error, "Malformed texture coordinate at line " + std::to_string(lineNumber));
            texcoords.push_back({uv[0], 1.0f - uv[1]});
        } else if (kind == "vn") {
            std::array<float,3> normal{};
            if (!(row >> normal[0] >> normal[1] >> normal[2])
                || !std::isfinite(normal[0]) || !std::isfinite(normal[1]) || !std::isfinite(normal[2]))
                return Fail(error, "Malformed normal at line " + std::to_string(lineNumber));
            float values[3]={normal[0],normal[1],normal[2]}; Normalize(values);
            normals.push_back({values[0],values[1],values[2]});
        } else if (kind == "f") {
            std::vector<Index> face;
            std::string reference;
            while (row >> reference) {
                if (!reference.empty() && reference[0] == '#') break;
                int positionIndex=-1, texcoordIndex=-1, normalIndex=-1;
                if (!ParseObjReference(reference,positions.size(),texcoords.size(),normals.size(),positionIndex,texcoordIndex,normalIndex))
                    return Fail(error, "Invalid face reference at line " + std::to_string(lineNumber));
                Index index=0;
                AddObjVertex({positionIndex,texcoordIndex,normalIndex},positions,texcoords,normals,parsed,lookup,explicitNormals,index);
                face.push_back(index);
            }
            if (face.size() < 3) return Fail(error, "Face has fewer than three vertices at line " + std::to_string(lineNumber));
            for (std::size_t i=1;i+1<face.size();++i) parsed.indices.insert(parsed.indices.end(),{face[0],face[i],face[i+1]});
        }
    }
    if (!input.eof() && input.fail()) return Fail(error, "Error while reading OBJ: " + path.string());
    if (!parsed.HasValidIndices()) return Fail(error, "OBJ contains no triangle faces: " + path.string());

    std::vector<std::array<float,3>> accumulated(parsed.vertices.size(), {0.0f,0.0f,0.0f});
    for (std::size_t i=0;i<parsed.indices.size();i+=3) {
        const Index ia=parsed.indices[i],ib=parsed.indices[i+1],ic=parsed.indices[i+2];
        const Vertex& a=parsed.vertices[ia]; const Vertex& b=parsed.vertices[ib]; const Vertex& c=parsed.vertices[ic];
        const float ux=b.position[0]-a.position[0],uy=b.position[1]-a.position[1],uz=b.position[2]-a.position[2];
        const float vx=c.position[0]-a.position[0],vy=c.position[1]-a.position[1],vz=c.position[2]-a.position[2];
        const std::array<float,3> faceNormal={uy*vz-uz*vy,uz*vx-ux*vz,ux*vy-uy*vx};
        for (Index index : {ia,ib,ic}) {
            if (!explicitNormals[index]) {
                auto& sum=accumulated[index]; sum[0]+=faceNormal[0]; sum[1]+=faceNormal[1]; sum[2]+=faceNormal[2];
            }
        }
    }
    for (std::size_t i=0;i<parsed.vertices.size();++i) {
        if (!explicitNormals[i]) {
            parsed.vertices[i].normal[0]=accumulated[i][0];
            parsed.vertices[i].normal[1]=accumulated[i][1];
            parsed.vertices[i].normal[2]=accumulated[i][2];
            Normalize(parsed.vertices[i].normal);
        }
    }
    mesh=std::move(parsed);
    if (error) error->clear();
    return true;
}

bool MeshIO::ReadModel(const std::filesystem::path& path, MeshData& mesh, std::string* error) {
    std::wstring extension = path.extension().wstring();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](wchar_t value) {
        return static_cast<wchar_t>(std::towlower(value));
    });
    if (extension == L".obj") {
        if (!ReadObj(path, mesh, error)) return false;
        return OptimizeImportedMesh(mesh, error);
    }

    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(reinterpret_cast<const char*>(path.u8string().c_str()),
        aiProcess_Triangulate | aiProcess_JoinIdenticalVertices | aiProcess_GenSmoothNormals |
        aiProcess_ImproveCacheLocality | aiProcess_SortByPType | aiProcess_ValidateDataStructure |
        aiProcess_FlipUVs);
    if (!scene || !scene->mRootNode || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE)) {
        return Fail(error, std::string("Assimp could not import model: ") + importer.GetErrorString());
    }

    MeshData imported;
    const aiMatrix4x4 identity;
    if (!AppendAssimpNode(*scene, *scene->mRootNode, identity, imported, error)) return false;
    if (!OptimizeImportedMesh(imported, error)) return false;
    mesh = std::move(imported);
    if (error) error->clear();
    return true;
}

bool MeshIO::WriteObj(const std::filesystem::path& path, const MeshData& mesh, std::string* error) {
    if (!mesh.HasValidIndices()) return Fail(error, "Cannot export an empty or invalid triangle mesh.");
    std::ofstream output(path);
    output.imbue(std::locale::classic());
    if (!output) return Fail(error, "Could not create OBJ: " + path.string());
    output << "# Transdersal mesh export; vertex w stores Transdersal material tag\n" << std::fixed << std::setprecision(7);
    for (const Vertex& vertex : mesh.vertices)
        output << "v " << vertex.position[0] << ' ' << vertex.position[1] << ' ' << vertex.position[2] << ' '
               << vertex.color[0] << ' ' << vertex.color[1] << ' ' << vertex.color[2] << ' ' << vertex.color[3] << '\n';
    for (const Vertex& vertex : mesh.vertices)
        output << "vt " << vertex.uv[0] << ' ' << (1.0f - vertex.uv[1]) << '\n';
    for (const Vertex& vertex : mesh.vertices)
        output << "vn " << vertex.normal[0] << ' ' << vertex.normal[1] << ' ' << vertex.normal[2] << '\n';
    for (std::size_t i=0;i<mesh.indices.size();i+=3) {
        output << "f";
        for (int corner=0;corner<3;++corner) {
            const std::size_t index=static_cast<std::size_t>(mesh.indices[i+corner])+1u;
            output << ' ' << index << '/' << index << '/' << index;
        }
        output << '\n';
    }
    if (!output) return Fail(error, "Failed while writing OBJ: " + path.string());
    if (error) error->clear();
    return true;
}

bool MeshIO::WriteTMesh(const std::filesystem::path& path, const MeshData& mesh, std::string* error) {
    if (!mesh.HasValidIndices()) return Fail(error, "Cannot save an empty or invalid triangle mesh.");
    if (mesh.vertices.size()>kMaxVertices || mesh.indices.size()>kMaxIndices)
        return Fail(error, "Mesh exceeds Transdersal mesh format limits.");
    std::vector<unsigned char> payload;
    payload.reserve(mesh.vertices.size()*kVertexStrideV2+mesh.indices.size()*sizeof(Index));
    for (const Vertex& vertex : mesh.vertices) {
        for (float value : vertex.position) AppendU32(payload,FloatBits(value));
        for (float value : vertex.normal) AppendU32(payload,FloatBits(value));
        for (float value : vertex.color) AppendU32(payload,FloatBits(value));
        for (float value : vertex.uv) AppendU32(payload,FloatBits(value));
    }
    for (Index index : mesh.indices) AppendU32(payload,index);
    std::filesystem::path tempPath = path;
    tempPath += L".tmp";
    {
        std::ofstream output(tempPath, std::ios::binary | std::ios::trunc);
        if (!output) return Fail(error, "Could not create Transdersal mesh: " + path.string());
        output.write(kMagic, sizeof(kMagic));
        WriteU32(output, kVersionV2);
        WriteU32(output, static_cast<std::uint32_t>(mesh.vertices.size()));
        WriteU32(output, static_cast<std::uint32_t>(mesh.indices.size()));
        WriteU32(output, kVertexStrideV2);
        WriteU32(output, HashBytes(payload));
        output.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
        output.flush();
        if (!output) {
            std::error_code ignored;
            std::filesystem::remove(tempPath, ignored);
            return Fail(error, "Failed while writing Transdersal mesh: " + path.string());
        }
    }
    std::error_code ec;
    std::filesystem::rename(tempPath, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(tempPath, path, ec);
        if (ec) {
            std::error_code ignored;
            std::filesystem::remove(tempPath, ignored);
            return Fail(error, "Failed to finalize Transdersal mesh: " + path.string());
        }
    }
    if (error) error->clear();
    return true;
}

bool MeshIO::ReadTMesh(const std::filesystem::path& path, MeshData& mesh, std::string* error) {
    std::ifstream input(path,std::ios::binary);
    if (!input) return Fail(error,"Could not open Transdersal mesh: "+path.string());
    char magic[sizeof(kMagic)]{};
    std::uint32_t version=0,vertexCount=0,indexCount=0,stride=0,checksum=0;
    if (!input.read(magic,sizeof(magic)) || std::memcmp(magic,kMagic,sizeof(kMagic))!=0)
        return Fail(error,"Not a Transdersal mesh file.");
    if (!ReadU32(input,version)||!ReadU32(input,vertexCount)||!ReadU32(input,indexCount)||!ReadU32(input,stride)||!ReadU32(input,checksum))
        return Fail(error,"Truncated Transdersal mesh header.");
    if (version!=kVersionV1 && version!=kVersionV2)
        return Fail(error,"Unsupported Transdersal mesh version: "+std::to_string(version));
    const std::uint32_t expectedStride = version == kVersionV1 ? kVertexStrideV1 : kVertexStrideV2;
    if (stride!=expectedStride||vertexCount==0||vertexCount>kMaxVertices||indexCount==0||indexCount>kMaxIndices||indexCount%3u!=0u)
        return Fail(error,"Invalid counts or vertex layout in Transdersal mesh header.");
    const std::uint64_t payloadSize=static_cast<std::uint64_t>(vertexCount)*stride+static_cast<std::uint64_t>(indexCount)*sizeof(Index);
    if (payloadSize>static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) return Fail(error,"Transdersal mesh payload is too large.");
    std::vector<unsigned char> payload(static_cast<std::size_t>(payloadSize));
    if (!input.read(reinterpret_cast<char*>(payload.data()),static_cast<std::streamsize>(payload.size())))
        return Fail(error,"Truncated Transdersal mesh payload.");
    if (input.peek()!=std::char_traits<char>::eof()) return Fail(error,"Unexpected data after Transdersal mesh payload.");
    if (HashBytes(payload)!=checksum) return Fail(error,"Transdersal mesh checksum mismatch.");
    MeshData parsed;
    parsed.vertices.resize(vertexCount); parsed.indices.resize(indexCount);
    std::size_t offset=0;
    for (Vertex& vertex : parsed.vertices) {
        for (float& value : vertex.position) {
            std::uint32_t bits=0; ReadPayloadU32(payload,offset,bits); std::memcpy(&value,&bits,sizeof(value));
            if (!std::isfinite(value)) return Fail(error, "Transdersal mesh contains non-finite vertex position.");
        }
        for (float& value : vertex.normal) {
            std::uint32_t bits=0; ReadPayloadU32(payload,offset,bits); std::memcpy(&value,&bits,sizeof(value));
            if (!std::isfinite(value)) return Fail(error, "Transdersal mesh contains non-finite vertex normal.");
        }
        for (float& value : vertex.color) {
            std::uint32_t bits=0; ReadPayloadU32(payload,offset,bits); std::memcpy(&value,&bits,sizeof(value));
            if (!std::isfinite(value)) return Fail(error, "Transdersal mesh contains non-finite vertex color.");
        }
        if (version == kVersionV2) {
            for (float& value : vertex.uv) {
                std::uint32_t bits=0; ReadPayloadU32(payload,offset,bits); std::memcpy(&value,&bits,sizeof(value));
                if (!std::isfinite(value)) return Fail(error, "Transdersal mesh contains non-finite vertex UV.");
            }
        } else {
            vertex.uv[0] = vertex.uv[1] = 0.0f;
        }
    }
    for (Index& index : parsed.indices) ReadPayloadU32(payload,offset,index);
    if (!parsed.HasValidIndices()) return Fail(error,"Transdersal mesh contains invalid triangle indices.");
    mesh=std::move(parsed);
    if (error) error->clear();
    return true;
}
}
