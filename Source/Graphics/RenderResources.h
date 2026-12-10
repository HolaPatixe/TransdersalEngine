#pragma once

#include "../Assets/Material.h"
#include "../Assets/MaterialGraphHlsl.h"
#include "../Assets/Mesh.h"
#include "../Core/ModuleApi.h"
#include "../Gameplay/Scene.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstdint>
#include <filesystem>
#include <future>
#include <string>
#include <unordered_map>
#include <vector>

namespace Transdersal::Graphics {

struct MaterialShaderCompileResult {
    std::vector<std::uint8_t> bytecode;
    std::string error;
};

// Compiled material shader reference for graph-based materials.
struct MaterialShaderRef {
    ID3D11PixelShader* pixelShader = nullptr;
    std::uint64_t graphHash = 0;
    std::uint64_t failedGraphHash = 0;
    std::uint64_t pendingGraphHash = 0;
    std::future<MaterialShaderCompileResult> pendingCompile;
    std::string compileError;
    std::vector<Assets::GraphTextureBinding> textureBindings;
    std::vector<Assets::GraphParameterBinding> parameterBindings;
    std::vector<Assets::GraphTextureBinding> pendingTextureBindings;
    std::vector<Assets::GraphParameterBinding> pendingParameterBindings;

    void Release() {
        if (pixelShader) { pixelShader->Release(); pixelShader = nullptr; }
    }
};

struct GpuMesh {
    ID3D11Buffer* vertexBuffer = nullptr;
    ID3D11Buffer* indexBuffer = nullptr;
    UINT indexCount = 0;
    MeshData cpuMesh;
    Bounds3 bounds{};

    void Release();
};

class TD_GRAPHICS_API RenderResourceCache {
public:
    RenderResourceCache() = default;
    // Owns Direct3D resources: copying it would double-release GPU objects.
    RenderResourceCache(const RenderResourceCache&) = delete;
    RenderResourceCache& operator=(const RenderResourceCache&) = delete;
    ~RenderResourceCache();

    void Initialize(ID3D11Device* device);
    void Shutdown();
    void SetProjectRoot(const std::filesystem::path& rootPath);
    void InvalidateAll();
    void InvalidateMaterialShader(const std::string& relativePath);
    // Live material override: lets the editor show unsaved material edits in
    // the viewport without writing the .tmat first. Clearing a path drops its
    // cached material data but retains the last known-good compiled shader.
    void SetMaterialOverride(const std::string& relativePath, const MaterialData& material);
    void ClearMaterialOverride(const std::string& relativePath = {});

    const GpuMesh* GetPrimitive(Gameplay::PrimitiveType primitive);
    const GpuMesh* GetMeshAsset(const std::string& relativePath, Gameplay::PrimitiveType fallback);
    const MaterialData* GetMaterial(const std::string& relativePath);
    ID3D11ShaderResourceView* GetTexture(const std::string& relativePath);

    // Graph-material shader compilation / caching.
    ID3D11PixelShader* GetOrCreateMaterialShader(const std::string& relativePath, const MaterialData& material,
        std::string* error, bool* pending = nullptr);
    void BindMaterialShader(ID3D11DeviceContext* context, const std::string& relativePath, ID3D11PixelShader* pixelShader, const MaterialData& material);

    ID3D11ShaderResourceView* WhiteTexture() const noexcept { return whiteTexture_; }
    ID3D11ShaderResourceView* FlatNormalTexture() const noexcept { return flatNormalTexture_; }

    std::uint32_t CachedMeshCount() const noexcept;
    std::uint32_t CachedMaterialCount() const noexcept { return static_cast<std::uint32_t>(materials_.size()); }
    std::uint32_t CachedTextureCount() const noexcept;
    std::uint64_t TextureMemoryBytes() const noexcept { return textureMemoryBytes_; }

private:
    bool UploadMesh(const MeshData& data, GpuMesh& outMesh);
    ID3D11ShaderResourceView* CreateSolidTexture(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a);
    bool EnsureGraphParamsCB();

    ID3D11Device* device_ = nullptr;
    std::filesystem::path projectRoot_;
    GpuMesh primitives_[4]{};
    bool primitivesLoaded_[3]{};
    std::unordered_map<std::string, GpuMesh> meshAssets_;
    std::unordered_map<std::string, MaterialData> materials_;
    std::string materialOverridePath_;
    std::unordered_map<std::string, MaterialShaderRef> materialShaders_;
    std::unordered_map<std::string, ID3D11ShaderResourceView*> textures_;
    std::unordered_map<std::string, std::uint64_t> textureSizes_;
    std::uint64_t textureMemoryBytes_ = 0;
    ID3D11ShaderResourceView* whiteTexture_ = nullptr;
    ID3D11ShaderResourceView* flatNormalTexture_ = nullptr;
    ID3D11Buffer* graphParamsCB_ = nullptr;
    ID3D11SamplerState* linearWrapSampler_ = nullptr;
};
}
