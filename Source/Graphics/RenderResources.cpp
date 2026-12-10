#include "RenderResources.h"
#include "../Assets/MaterialIO.h"
#include "../Assets/MeshBuilder.h"
#include "../Assets/MeshIO.h"
#include "../Assets/TextureIO.h"
#include "../Core/Log.h"

#include <chrono>
#include <exception>
#include <future>
#include <utility>

namespace Transdersal::Graphics {
namespace {
MaterialShaderCompileResult CompileMaterialHlsl(std::string source, UINT flags) {
    MaterialShaderCompileResult result;
    ID3DBlob* bytecode = nullptr;
    ID3DBlob* diagnostics = nullptr;
    const HRESULT hr = D3DCompile(source.c_str(), source.size(), "material", nullptr, nullptr,
        "GraphMeshPS", "ps_4_0", flags, 0, &bytecode, &diagnostics);
    if (FAILED(hr)) {
        result.error = diagnostics
            ? static_cast<const char*>(diagnostics->GetBufferPointer())
            : "D3DCompile failed for material graph shader.";
    } else if (bytecode) {
        const auto* begin = static_cast<const std::uint8_t*>(bytecode->GetBufferPointer());
        result.bytecode.assign(begin, begin + bytecode->GetBufferSize());
    } else {
        result.error = "D3DCompile returned no bytecode for the material graph shader.";
    }
    if (diagnostics) diagnostics->Release();
    if (bytecode) bytecode->Release();
    return result;
}
} // namespace

void GpuMesh::Release() {
    if (vertexBuffer) { vertexBuffer->Release(); vertexBuffer = nullptr; }
    if (indexBuffer) { indexBuffer->Release(); indexBuffer = nullptr; }
    indexCount = 0;
    cpuMesh = MeshData{};
}

RenderResourceCache::~RenderResourceCache() {
    Shutdown();
}

void RenderResourceCache::Initialize(ID3D11Device* device) {
    Shutdown();
    device_ = device;
    if (device_) {
        whiteTexture_ = CreateSolidTexture(255, 255, 255, 255);
        flatNormalTexture_ = CreateSolidTexture(128, 128, 255, 255);
        D3D11_SAMPLER_DESC sDesc{};
        sDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        sDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        sDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sDesc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        sDesc.MinLOD = 0;
        sDesc.MaxLOD = D3D11_FLOAT32_MAX;
        device->CreateSamplerState(&sDesc, &linearWrapSampler_);
    }
}

void RenderResourceCache::Shutdown() {
    for (int i = 0; i < 3; ++i) {
        primitives_[i].Release();
        primitivesLoaded_[i] = false;
    }
    InvalidateAll();
    if (whiteTexture_) { whiteTexture_->Release(); whiteTexture_ = nullptr; }
    if (flatNormalTexture_) { flatNormalTexture_->Release(); flatNormalTexture_ = nullptr; }
    for (auto& kv : materialShaders_) kv.second.Release();
    materialShaders_.clear();
    if (graphParamsCB_) { graphParamsCB_->Release(); graphParamsCB_ = nullptr; }
    if (linearWrapSampler_) { linearWrapSampler_->Release(); linearWrapSampler_ = nullptr; }
    device_ = nullptr;
}

void RenderResourceCache::SetProjectRoot(const std::filesystem::path& rootPath) {
    if (projectRoot_ != rootPath) {
        projectRoot_ = rootPath;
        InvalidateAll();
    }
}

void RenderResourceCache::InvalidateAll() {
    for (auto& kv : meshAssets_) kv.second.Release();
    meshAssets_.clear();
    materials_.clear();
    for (auto& kv : materialShaders_) kv.second.Release();
    materialShaders_.clear();
    for (auto& kv : textures_) {
        if (kv.second) kv.second->Release();
    }
    textures_.clear();
    textureSizes_.clear();
    textureMemoryBytes_ = 0;
}

std::uint32_t RenderResourceCache::CachedMeshCount() const noexcept {
    std::uint32_t count = 0;
    for (const auto& kv : meshAssets_) {
        if (kv.second.indexCount > 0) ++count;
    }
    for (bool loaded : primitivesLoaded_) {
        if (loaded) ++count;
    }
    return count;
}

std::uint32_t RenderResourceCache::CachedTextureCount() const noexcept {
    std::uint32_t count = 0;
    for (const auto& kv : textures_) {
        if (kv.second != nullptr) ++count;
    }
    return count;
}

ID3D11ShaderResourceView* RenderResourceCache::CreateSolidTexture(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    if (!device_) return nullptr;
    const std::uint8_t pixel[4] = {r, g, b, a};
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = 1;
    desc.Height = 1;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{pixel, 4, 0};
    ID3D11Texture2D* tex = nullptr;
    if (FAILED(device_->CreateTexture2D(&desc, &init, &tex))) return nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    device_->CreateShaderResourceView(tex, nullptr, &srv);
    tex->Release();
    return srv;
}

bool RenderResourceCache::UploadMesh(const MeshData& data, GpuMesh& outMesh) {
    if (!device_ || !data.HasValidIndices()) return false;
    D3D11_BUFFER_DESC vDesc{};
    vDesc.ByteWidth = static_cast<UINT>(data.vertices.size() * sizeof(Vertex));
    vDesc.Usage = D3D11_USAGE_IMMUTABLE;
    vDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vInit{data.vertices.data(), 0, 0};
    if (FAILED(device_->CreateBuffer(&vDesc, &vInit, &outMesh.vertexBuffer))) return false;

    D3D11_BUFFER_DESC iDesc{};
    iDesc.ByteWidth = static_cast<UINT>(data.indices.size() * sizeof(Index));
    iDesc.Usage = D3D11_USAGE_IMMUTABLE;
    iDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iInit{data.indices.data(), 0, 0};
    if (FAILED(device_->CreateBuffer(&iDesc, &iInit, &outMesh.indexBuffer))) {
        outMesh.Release();
        return false;
    }

    outMesh.indexCount = static_cast<UINT>(data.indices.size());
    outMesh.cpuMesh = data;
    outMesh.bounds = data.ComputeBounds();
    return true;
}

const GpuMesh* RenderResourceCache::GetPrimitive(Gameplay::PrimitiveType primitive) {
    const int idx = static_cast<int>(primitive);
    if (idx < 0 || idx > 3) return nullptr;
    if (!primitivesLoaded_[idx]) {
        constexpr float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        MeshData data;
        if (primitive == Gameplay::PrimitiveType::Plane) data = MeshBuilder::Plane(0.5f, white);
        else if (primitive == Gameplay::PrimitiveType::Sphere) data = MeshBuilder::UvSphere(0.0f, 0.0f, 0.0f, 0.5f, 24, 16, white);
        else if (primitive == Gameplay::PrimitiveType::Cylinder) data = MeshBuilder::Cylinder(0.0f, 0.0f, 0.0f, 0.45f, 0.9f, 28, white);
        else data = MeshBuilder::Box(0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, white);
        primitivesLoaded_[idx] = UploadMesh(data, primitives_[idx]);
    }
    return primitivesLoaded_[idx] ? &primitives_[idx] : nullptr;
}

const GpuMesh* RenderResourceCache::GetMeshAsset(const std::string& relativePath, Gameplay::PrimitiveType fallback) {
    if (relativePath.empty() || projectRoot_.empty()) return GetPrimitive(fallback);
    if (auto it = meshAssets_.find(relativePath); it != meshAssets_.end()) {
        if (it->second.indexCount > 0) return &it->second;
    }
    GpuMesh gpu;
    MeshData loaded;
    std::string error;
    const auto fullPath = projectRoot_ / std::filesystem::u8path(relativePath);
    if (Assets::MeshIO::ReadTMesh(fullPath, loaded, &error) && UploadMesh(loaded, gpu)) {
        auto [it, _] = meshAssets_.insert_or_assign(relativePath, std::move(gpu));
        return &it->second;
    }
    if (meshAssets_.find(relativePath) == meshAssets_.end()) {
        Core::Log::Warning("Graphics", "Failed loading mesh asset '" + relativePath + "': " + error);
        meshAssets_.emplace(relativePath, GpuMesh{});
    }
    return GetPrimitive(fallback);
}

const MaterialData* RenderResourceCache::GetMaterial(const std::string& relativePath) {
    if (relativePath.empty() || projectRoot_.empty()) return nullptr;
    if (auto it = materials_.find(relativePath); it != materials_.end()) {
        return &it->second;
    }
    MaterialData mat;
    std::string error;
    if (Assets::MaterialIO::LoadResolved(projectRoot_, std::filesystem::u8path(relativePath), mat, &error)) {
        auto [inserted, _] = materials_.emplace(relativePath, std::move(mat));
        return &inserted->second;
    }
    Core::Log::Warning("Graphics", "Failed loading material '" + relativePath + "': " + error);
    return nullptr;
}

ID3D11ShaderResourceView* RenderResourceCache::GetTexture(const std::string& relativePath) {
    if (relativePath.empty() || projectRoot_.empty() || !device_) return nullptr;
    if (auto it = textures_.find(relativePath); it != textures_.end()) {
        if (it->second != nullptr) return it->second;
    }
    TextureImage img;
    std::string error;
    const auto fullPath = projectRoot_ / std::filesystem::u8path(relativePath);
    if (!Assets::TextureIO::LoadImageFile(fullPath, img, &error)) {
        if (textures_.find(relativePath) == textures_.end()) {
            Core::Log::Warning("Graphics", "Failed loading texture '" + relativePath + "': " + error);
            textures_.emplace(relativePath, nullptr);
        }
        return nullptr;
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = img.width;
    desc.Height = img.height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{img.rgba.data(), img.width * 4u, 0};
    ID3D11Texture2D* tex = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    if (SUCCEEDED(device_->CreateTexture2D(&desc, &init, &tex))) {
        device_->CreateShaderResourceView(tex, nullptr, &srv);
        tex->Release();
    }
    if (srv) {
        const std::uint64_t bytes = static_cast<std::uint64_t>(img.width) * static_cast<std::uint64_t>(img.height) * 4ull;
        const std::uint64_t prev = textureSizes_[relativePath];
        textureMemoryBytes_ = (textureMemoryBytes_ >= prev ? textureMemoryBytes_ - prev : 0) + bytes;
        textureSizes_[relativePath] = bytes;
    }
    textures_[relativePath] = srv;
    return srv;
}

void RenderResourceCache::SetMaterialOverride(const std::string& relativePath, const MaterialData& material) {
    if (relativePath.empty()) return;
    materialOverridePath_ = relativePath;
    materials_[relativePath] = material;
}

void RenderResourceCache::ClearMaterialOverride(const std::string& relativePath) {
    const std::string path = relativePath.empty() ? materialOverridePath_ : relativePath;
    if (path.empty()) return;
    materials_.erase(path);
    // The override is transient editor data. The shader cache belongs to the
    // asset/runtime path and must retain its last known-good shader while the
    // editor clears or closes an unsaved override.
    if (materialOverridePath_ == path) materialOverridePath_.clear();
}

void RenderResourceCache::InvalidateMaterialShader(const std::string& relativePath) {
    if (relativePath.empty()) return;
    auto it = materialShaders_.find(relativePath);
    if (it != materialShaders_.end()) {
        it->second.Release();
        materialShaders_.erase(it);
    }
}

bool RenderResourceCache::EnsureGraphParamsCB() {
    if (!device_) return false;
    // Recreate lazily; the buffer is small and rebound per draw, so a single
    // shared constant buffer (b3) is sufficient for graph material parameters.
    if (!graphParamsCB_) {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = 64; // 4 floats, grow as needed
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(device_->CreateBuffer(&desc, nullptr, &graphParamsCB_))) return false;
    }
    return true;
}

ID3D11PixelShader* RenderResourceCache::GetOrCreateMaterialShader(const std::string& relativePath,
    const MaterialData& material, std::string* error, bool* pending) {
    if (error) error->clear();
    if (pending) *pending = false;
    if (relativePath.empty() || !device_) return nullptr;
    const std::uint64_t graphHash = Assets::HashGraphForShader(material.graph);
    auto it = materialShaders_.find(relativePath);
    Assets::GeneratedMaterialShader generated = Assets::GenerateMaterialShaderHlsl(material.graph);
    if (generated.hlsl.empty()) {
        const std::string message = generated.error.empty()
            ? "Material graph shader generation returned empty source." : generated.error;
        if (it == materialShaders_.end()) it = materialShaders_.emplace(relativePath, MaterialShaderRef{}).first;
        it->second.failedGraphHash = graphHash;
        it->second.compileError = message;
        if (error) *error = message;
        return it->second.pixelShader;
    }

    // Parameter defaults and texture paths are runtime data. Refresh bindings
    // without recompiling when the generated program structure is unchanged.
    if (it != materialShaders_.end() && it->second.graphHash == graphHash) {
        it->second.textureBindings = std::move(generated.textureBindings);
        it->second.parameterBindings = std::move(generated.parameterBindings);
        it->second.failedGraphHash = 0;
        it->second.compileError.clear();
        if (it->second.pendingCompile.valid() && it->second.pendingGraphHash != graphHash &&
            it->second.pendingCompile.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try {
                (void)it->second.pendingCompile.get();
            } catch (...) {
                // The completed task is stale; discard it and keep the shader
                // and bindings that match the requested graph.
            }
            it->second.pendingGraphHash = 0;
            it->second.pendingTextureBindings.clear();
            it->second.pendingParameterBindings.clear();
        }
        return it->second.pixelShader;
    }

    if (it != materialShaders_.end()) {
        auto& ref = it->second;
        if (ref.failedGraphHash == graphHash) {
            if (error) *error = ref.compileError;
            return ref.pixelShader;
        }

        if (ref.pendingCompile.valid()) {
            const auto state = ref.pendingCompile.wait_for(std::chrono::seconds(0));
            if (state != std::future_status::ready) {
                if (pending) *pending = true;
                if (error) *error = "Material graph shader compilation is running in the background.";
                return ref.pixelShader;
            }
            const std::uint64_t completedHash = ref.pendingGraphHash;
            MaterialShaderCompileResult completed;
            std::string taskError;
            try {
                completed = ref.pendingCompile.get();
            } catch (const std::exception& exception) {
                taskError = std::string("Background HLSL compilation threw an exception: ") + exception.what();
            } catch (...) {
                taskError = "Background HLSL compilation threw an unknown exception.";
            }
            ref.pendingGraphHash = 0;
            if (!taskError.empty()) {
                ref.pendingTextureBindings.clear();
                ref.pendingParameterBindings.clear();
                if (completedHash == graphHash) {
                    ref.failedGraphHash = graphHash;
                    ref.compileError = taskError;
                    if (error) *error = taskError;
                    return ref.pixelShader;
                }
            }
            if (completedHash == graphHash) {
                if (!completed.error.empty() || completed.bytecode.empty()) {
                    const std::string message = completed.error.empty()
                        ? "D3DCompile returned no bytecode for the material graph shader." : completed.error;
                    ref.pendingTextureBindings.clear();
                    ref.pendingParameterBindings.clear();
                    ref.failedGraphHash = graphHash;
                    ref.compileError = message;
                    if (error) *error = message;
                    return ref.pixelShader;
                }

                ID3D11PixelShader* shader = nullptr;
                const HRESULT hr = device_->CreatePixelShader(completed.bytecode.data(), completed.bytecode.size(), nullptr, &shader);
                if (FAILED(hr)) {
                    const std::string message = "Failed creating pixel shader from compiled material graph.";
                    ref.pendingTextureBindings.clear();
                    ref.pendingParameterBindings.clear();
                    ref.failedGraphHash = graphHash;
                    ref.compileError = message;
                    if (error) *error = message;
                    return ref.pixelShader;
                }
                if (ref.pixelShader) ref.pixelShader->Release();
                ref.pixelShader = shader;
                ref.graphHash = graphHash;
                ref.failedGraphHash = 0;
                ref.compileError.clear();
                ref.textureBindings = std::move(ref.pendingTextureBindings);
                ref.parameterBindings = std::move(ref.pendingParameterBindings);
                return ref.pixelShader;
            }
            // A newer graph replaced the one being compiled. Discard the stale
            // result and start only the latest requested shader below.
            ref.pendingTextureBindings.clear();
            ref.pendingParameterBindings.clear();
        }
    }

    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
    flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif
    if (it == materialShaders_.end()) it = materialShaders_.emplace(relativePath, MaterialShaderRef{}).first;
    MaterialShaderRef& ref = it->second;
    ref.pendingGraphHash = graphHash;
    ref.pendingTextureBindings = std::move(generated.textureBindings);
    ref.pendingParameterBindings = std::move(generated.parameterBindings);
    try {
        ref.pendingCompile = std::async(std::launch::async, CompileMaterialHlsl, std::move(generated.hlsl), flags);
    } catch (const std::exception& exception) {
        ref.pendingGraphHash = 0;
        ref.pendingTextureBindings.clear();
        ref.pendingParameterBindings.clear();
        ref.failedGraphHash = graphHash;
        ref.compileError = std::string("Could not start background HLSL compilation: ") + exception.what();
        if (error) *error = ref.compileError;
        return ref.pixelShader;
    } catch (...) {
        ref.pendingGraphHash = 0;
        ref.pendingTextureBindings.clear();
        ref.pendingParameterBindings.clear();
        ref.failedGraphHash = graphHash;
        ref.compileError = "Could not start background HLSL compilation due to an unknown exception.";
        if (error) *error = ref.compileError;
        return ref.pixelShader;
    }
    if (pending) *pending = true;
    if (error) *error = "Material graph shader compilation is running in the background.";
    return ref.pixelShader;
}

void RenderResourceCache::BindMaterialShader(ID3D11DeviceContext* context, const std::string& relativePath, ID3D11PixelShader* pixelShader, const MaterialData& material) {
    if (!context || !pixelShader || !device_) return;
    if (!EnsureGraphParamsCB()) return;

    context->PSSetShader(pixelShader, nullptr, 0);

    const MaterialShaderRef* ref = nullptr;
    if (!relativePath.empty()) {
        auto it = materialShaders_.find(relativePath);
        if (it != materialShaders_.end()) ref = &it->second;
    }
    if (!ref) return;

    // Bind graph parameter constant buffer (b3).
    const std::uint32_t paramCount = static_cast<std::uint32_t>(ref->parameterBindings.size());
    const std::uint32_t cbBytes = (std::max)(std::uint32_t(16), paramCount * 16u);
    if (graphParamsCB_) {
        D3D11_BUFFER_DESC desc{};
        graphParamsCB_->GetDesc(&desc);
        if (desc.ByteWidth < cbBytes) {
            graphParamsCB_->Release();
            graphParamsCB_ = nullptr;
            if (!EnsureGraphParamsCB()) return;
        }
    }
    if (!graphParamsCB_) return;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(graphParamsCB_, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        float* dst = static_cast<float*>(mapped.pData);
        std::uint32_t written = 0;
        for (const auto& pb : ref->parameterBindings) {
            Vec4 v{pb.defaultValue[0], pb.defaultValue[1], pb.defaultValue[2], pb.defaultValue[3]};
            auto ov = material.graphParameterValues.find(std::to_string(pb.parameterId));
            if (ov == material.graphParameterValues.end()) ov = material.graphParameterValues.find(pb.name);
            if (ov != material.graphParameterValues.end()) v = ov->second;
            const std::uint32_t offset = pb.cbufferIndex * 4u;
            if (offset + 4u <= cbBytes / 4u) {
                dst[offset + 0] = v.x;
                dst[offset + 1] = v.y;
                dst[offset + 2] = v.z;
                dst[offset + 3] = v.w;
                written = (std::max)(written, offset + 4u);
            }
        }
        context->Unmap(graphParamsCB_, 0);
        context->PSSetConstantBuffers(3, 1, &graphParamsCB_);
    }

    // Bind graph textures to their slots (t6+, s3+).
    ID3D11ShaderResourceView* white = WhiteTexture();
    for (const auto& b : ref->textureBindings) {
        std::string path = b.texturePath;
        auto ov = material.graphTextureValues.find(std::to_string(b.nodeId));
        if (ov != material.graphTextureValues.end() && !ov->second.empty()) path = ov->second;
        ID3D11ShaderResourceView* srv = GetTexture(path.empty() ? std::string() : path);
        if (!srv) srv = white;
        context->PSSetShaderResources(b.textureSlot, 1, &srv);
        context->PSSetSamplers(b.samplerSlot, 1, &linearWrapSampler_);
    }
}

} // namespace Transdersal::Graphics
