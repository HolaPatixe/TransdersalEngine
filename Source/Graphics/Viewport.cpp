#include "Viewport.h"
#include "RenderResources.h"
#include "../Core/Log.h"
#include "../Core/Math.h"
#include "../Gameplay/RuntimeSimulation.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <dxgi.h>
#include <windowsx.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <limits>
#include <random>
#include <vector>

using namespace DirectX;

namespace Transdersal::Graphics {
namespace {
constexpr wchar_t kViewportClass[] = L"TransdersalD3DViewport";
constexpr int kMaxLights = 16;
constexpr int kMaxCascades = 4;
constexpr int kMaxLocalShadowMatrices = kMaxLights * 6;
constexpr int kBloomMips = 5;
constexpr int kLumMips = 4;
constexpr int kQueryFrames = 3;

struct LineVertex {
    float position[3];
    float color[4];
};

struct GpuLight {
    XMFLOAT4 positionType;
    XMFLOAT4 directionRange;
    XMFLOAT4 colorIntensity;
    XMFLOAT4 spotParams;
    XMFLOAT4 shadowMeta;
};

struct FrameConstants {
    XMFLOAT4X4 viewProjection;
    XMFLOAT4X4 invViewProjection;
    XMFLOAT4X4 viewMatrix;
    XMFLOAT4X4 cascadeViewProjection[kMaxCascades];
    XMFLOAT4 cascadeSplits;
    XMFLOAT4 shadowConfig;
    XMFLOAT4 shadowBiasConfig;
    XMFLOAT4X4 localShadowVP[kMaxLocalShadowMatrices];
    XMFLOAT4 cameraPosition;
    XMFLOAT4 fogColor;
    XMFLOAT4 environment;
    XMFLOAT4 sunDirection;
    XMFLOAT4 aoConfig;
    GpuLight lights[kMaxLights];
};

struct ObjectConstants {
    XMFLOAT4X4 world;
    XMFLOAT4X4 worldInvTranspose;
    XMFLOAT4 baseColor;
    XMFLOAT4 materialParams;
    XMFLOAT4 emissiveColor;   // w = flag bits (see Viewport.hlsl)
    XMFLOAT4 materialExtra;   // xy = UV tiling, zw = UV offset
    XMFLOAT4 materialSurface; // x = material ambient occlusion
};

struct ShadowPassConstants {
    XMFLOAT4X4 activeShadowViewProjection;
};

struct SsaoFrameConstants {
    XMFLOAT4X4 viewMatrix;
    XMFLOAT4X4 projectionMatrix;
    XMFLOAT4X4 invProjectionMatrix;
    XMFLOAT4 ssaoParams;
    XMFLOAT4 ssaoRejectParams;
    XMFLOAT4 blurDir;
    XMFLOAT4 kernelSamples[32];
};

struct SsaoObjectConstants {
    XMFLOAT4X4 world;
    XMFLOAT4X4 worldInvTranspose;
    XMFLOAT4X4 viewProjection;
};

struct PostConstants {
    XMFLOAT4 bloomParams;
    XMFLOAT4 texelParams;
    XMFLOAT4 exposureParams;
    XMFLOAT4 gradingParams;
    XMFLOAT4 colorBalance;
    XMFLOAT4 vignetteParams;
    XMFLOAT4 vignetteExtra;
    XMFLOAT4 vignetteColor;
};

static_assert(sizeof(FrameConstants) % 16 == 0, "FrameConstants must be 16-byte aligned.");
static_assert(sizeof(ObjectConstants) % 16 == 0, "ObjectConstants must be 16-byte aligned.");
static_assert(sizeof(ShadowPassConstants) % 16 == 0, "ShadowPassConstants must be 16-byte aligned.");
static_assert(sizeof(SsaoFrameConstants) % 16 == 0, "SsaoFrameConstants must be 16-byte aligned.");
static_assert(sizeof(SsaoObjectConstants) % 16 == 0, "SsaoObjectConstants must be 16-byte aligned.");
static_assert(sizeof(PostConstants) % 16 == 0, "PostConstants must be 16-byte aligned.");

template <typename T>
void SafeRelease(T*& ptr) {
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

std::filesystem::path ShaderFilePath(const wchar_t* relFile) {
    const std::filesystem::path relative = std::filesystem::path(L"shaders") / relFile;
    std::error_code ignored;
    wchar_t executable[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (length && length < MAX_PATH) {
        const auto binaryFolder = std::filesystem::path(executable).parent_path();
        const auto fromRoot = binaryFolder.parent_path() / relative;
        if (std::filesystem::exists(fromRoot, ignored)) return fromRoot;
    }
    if (std::filesystem::exists(relative, ignored)) return std::filesystem::absolute(relative, ignored);
    return relative;
}

std::string NarrowAscii(const wchar_t* wide) {
    if (!wide) return {};
    const int len = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) return {};
    std::string out(static_cast<std::size_t>(len - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), len, nullptr, nullptr);
    return out;
}

XMMATRIX ToXM(const Math::Mat4& m) noexcept {
    return XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4*>(&m.m[0][0]));
}

Vec3 ToVec3(FXMVECTOR v) noexcept {
    XMFLOAT3 f{};
    XMStoreFloat3(&f, v);
    return {f.x, f.y, f.z};
}

XMVECTOR ToXMV(const Vec3& v, float w = 0.0f) noexcept {
    return XMVectorSet(v.x, v.y, v.z, w);
}

std::vector<LineVertex> MakeGrid() {
    std::vector<LineVertex> vertices;
    constexpr float minor[] = {0.17f, 0.21f, 0.23f, 1.0f};
    constexpr float major[] = {0.26f, 0.32f, 0.34f, 1.0f};
    constexpr float xAxis[] = {0.82f, 0.24f, 0.20f, 1.0f};
    constexpr float zAxis[] = {0.22f, 0.52f, 0.90f, 1.0f};
    constexpr float yAxis[] = {0.26f, 0.78f, 0.42f, 1.0f};
    constexpr int extent = 30;
    for (int line = -extent; line <= extent; ++line) {
        if (line == 0) continue;
        const float* c = (line % 5 == 0) ? major : minor;
        vertices.push_back({{static_cast<float>(line), 0.0f, -static_cast<float>(extent)}, {c[0], c[1], c[2], c[3]}});
        vertices.push_back({{static_cast<float>(line), 0.0f,  static_cast<float>(extent)}, {c[0], c[1], c[2], c[3]}});
        vertices.push_back({{-static_cast<float>(extent), 0.0f, static_cast<float>(line)}, {c[0], c[1], c[2], c[3]}});
        vertices.push_back({{ static_cast<float>(extent), 0.0f, static_cast<float>(line)}, {c[0], c[1], c[2], c[3]}});
    }
    vertices.push_back({{-static_cast<float>(extent), 0.004f, 0.0f}, {xAxis[0], xAxis[1], xAxis[2], xAxis[3]}});
    vertices.push_back({{ static_cast<float>(extent), 0.004f, 0.0f}, {xAxis[0], xAxis[1], xAxis[2], xAxis[3]}});
    vertices.push_back({{0.0f, 0.004f, -static_cast<float>(extent)}, {zAxis[0], zAxis[1], zAxis[2], zAxis[3]}});
    vertices.push_back({{0.0f, 0.004f,  static_cast<float>(extent)}, {zAxis[0], zAxis[1], zAxis[2], zAxis[3]}});
    vertices.push_back({{0.0f, 0.0f, 0.0f}, {yAxis[0], yAxis[1], yAxis[2], yAxis[3]}});
    vertices.push_back({{0.0f, 3.0f, 0.0f}, {yAxis[0], yAxis[1], yAxis[2], yAxis[3]}});
    return vertices;
}

void AppendLine(std::vector<LineVertex>& out, const Vec3& a, const Vec3& b, const float color[4]) {
    out.push_back({{a.x, a.y, a.z}, {color[0], color[1], color[2], color[3]}});
    out.push_back({{b.x, b.y, b.z}, {color[0], color[1], color[2], color[3]}});
}

void AppendWireBox(std::vector<LineVertex>& out, const Math::Mat4& world, const Vec3& center, const Vec3& halfExtents, const float color[4]) {
    const Vec3 c[8] = {
        world.TransformPoint({center.x - halfExtents.x, center.y - halfExtents.y, center.z - halfExtents.z}),
        world.TransformPoint({center.x + halfExtents.x, center.y - halfExtents.y, center.z - halfExtents.z}),
        world.TransformPoint({center.x + halfExtents.x, center.y + halfExtents.y, center.z - halfExtents.z}),
        world.TransformPoint({center.x - halfExtents.x, center.y + halfExtents.y, center.z - halfExtents.z}),
        world.TransformPoint({center.x - halfExtents.x, center.y - halfExtents.y, center.z + halfExtents.z}),
        world.TransformPoint({center.x + halfExtents.x, center.y - halfExtents.y, center.z + halfExtents.z}),
        world.TransformPoint({center.x + halfExtents.x, center.y + halfExtents.y, center.z + halfExtents.z}),
        world.TransformPoint({center.x - halfExtents.x, center.y + halfExtents.y, center.z + halfExtents.z})
    };
    const int edges[12][2] = {
        {0,1},{1,2},{2,3},{3,0},
        {4,5},{5,6},{6,7},{7,4},
        {0,4},{1,5},{2,6},{3,7}
    };
    for (const auto& e : edges) AppendLine(out, c[e[0]], c[e[1]], color);
}

void AppendFrustumFromVP(std::vector<LineVertex>& out, const XMMATRIX& vp, const float color[4]) {
    const XMMATRIX inv = XMMatrixInverse(nullptr, vp);
    Vec3 corners[8]{};
    int idx = 0;
    for (int z = 0; z <= 1; ++z) {
        const float ndcZ = z == 0 ? 0.0f : 1.0f;
        for (int y = 0; y <= 1; ++y) {
            const float ndcY = y == 0 ? -1.0f : 1.0f;
            for (int x = 0; x <= 1; ++x) {
                const float ndcX = x == 0 ? -1.0f : 1.0f;
                const XMVECTOR p = XMVector3TransformCoord(XMVectorSet(ndcX, ndcY, ndcZ, 1.0f), inv);
                corners[idx++] = ToVec3(p);
            }
        }
    }
    const int edges[12][2] = {
        {0,1},{1,3},{3,2},{2,0},
        {4,5},{5,7},{7,6},{6,4},
        {0,4},{1,5},{2,6},{3,7}
    };
    for (const auto& e : edges) AppendLine(out, corners[e[0]], corners[e[1]], color);
}

void AppendCircle(std::vector<LineVertex>& out, const Vec3& center, const Vec3& uAxis, const Vec3& vAxis, float radius, int segments, const float color[4]) {
    for (int i = 0; i < segments; ++i) {
        const float a0 = (2.0f * Math::kPi * i) / segments;
        const float a1 = (2.0f * Math::kPi * (i + 1)) / segments;
        const Vec3 p0 = Math::Add(center, Math::Add(Math::Scale(uAxis, std::cos(a0) * radius), Math::Scale(vAxis, std::sin(a0) * radius)));
        const Vec3 p1 = Math::Add(center, Math::Add(Math::Scale(uAxis, std::cos(a1) * radius), Math::Scale(vAxis, std::sin(a1) * radius)));
        AppendLine(out, p0, p1, color);
    }
}

struct FrustumPlanes {
    XMFLOAT4 planes[6]{};
};

FrustumPlanes ExtractFrustumPlanes(const XMMATRIX& vp) noexcept {
    XMFLOAT4X4 m{};
    XMStoreFloat4x4(&m, vp);
    FrustumPlanes f{};
    f.planes[0] = {m._14 + m._11, m._24 + m._21, m._34 + m._31, m._44 + m._41};
    f.planes[1] = {m._14 - m._11, m._24 - m._21, m._34 - m._31, m._44 - m._41};
    f.planes[2] = {m._14 + m._12, m._24 + m._22, m._34 + m._32, m._44 + m._42};
    f.planes[3] = {m._14 - m._12, m._24 - m._22, m._34 - m._32, m._44 - m._42};
    f.planes[4] = {m._13,         m._23,         m._33,         m._43};
    f.planes[5] = {m._14 - m._13, m._24 - m._23, m._34 - m._33, m._44 - m._43};
    for (auto& p : f.planes) {
        const float len = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
        if (len > 1e-6f) {
            p.x /= len; p.y /= len; p.z /= len; p.w /= len;
        }
    }
    return f;
}

bool IsBoundsInFrustum(const FrustumPlanes& frustum, const Bounds3& b) noexcept {
    for (const auto& p : frustum.planes) {
        const float px = p.x >= 0.0f ? b.maximum.x : b.minimum.x;
        const float py = p.y >= 0.0f ? b.maximum.y : b.minimum.y;
        const float pz = p.z >= 0.0f ? b.maximum.z : b.minimum.z;
        if (p.x * px + p.y * py + p.z * pz + p.w < 0.0f) return false;
    }
    return true;
}

float SnapValue(float value, float step) noexcept {
    if (step <= 1e-5f) return value;
    return std::round(value / step) * step;
}

float DistancePointToSegment2D(float px, float py, float ax, float ay, float bx, float by, float& outT) noexcept {
    const float dx = bx - ax, dy = by - ay;
    const float lenSq = dx * dx + dy * dy;
    if (lenSq < 1e-4f) {
        outT = 0.0f;
        return std::sqrt((px - ax) * (px - ax) + (py - ay) * (py - ay));
    }
    outT = (std::clamp)(((px - ax) * dx + (py - ay) * dy) / lenSq, 0.0f, 1.0f);
    const float cx = ax + outT * dx, cy = ay + outT * dy;
    return std::sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy));
}

struct RenderTarget2D {
    ID3D11Texture2D* tex = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    int width = 0;
    int height = 0;
    std::uint64_t bytes = 0;

    void Release() {
        SafeRelease(srv);
        SafeRelease(rtv);
        SafeRelease(tex);
        width = height = 0;
        bytes = 0;
    }

    bool Create(ID3D11Device* dev, int w, int h, DXGI_FORMAT fmt, std::uint32_t bpp) {
        Release();
        width = (std::max)(1, w);
        height = (std::max)(1, h);
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = static_cast<UINT>(width);
        desc.Height = static_cast<UINT>(height);
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = fmt;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(dev->CreateTexture2D(&desc, nullptr, &tex))) return false;
        if (FAILED(dev->CreateRenderTargetView(tex, nullptr, &rtv))) { Release(); return false; }
        if (FAILED(dev->CreateShaderResourceView(tex, nullptr, &srv))) { Release(); return false; }
        bytes = static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) * bpp;
        return true;
    }
};

struct ShadowArrayTarget {
    ID3D11Texture2D* tex = nullptr;
    std::vector<ID3D11DepthStencilView*> dsv;
    ID3D11ShaderResourceView* srv = nullptr;
    UINT resolution = 0;
    UINT slices = 0;
    std::uint64_t bytes = 0;

    void Release() {
        SafeRelease(srv);
        for (auto*& view : dsv) SafeRelease(view);
        dsv.clear();
        SafeRelease(tex);
        resolution = 0;
        slices = 0;
        bytes = 0;
    }

    bool Create(ID3D11Device* dev, UINT res, UINT arraySize) {
        Release();
        if (res == 0 || arraySize == 0) return true;
        resolution = res;
        slices = arraySize;
        dsv.resize(slices, nullptr);

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = resolution;
        desc.Height = resolution;
        desc.MipLevels = 1;
        desc.ArraySize = slices;
        desc.Format = DXGI_FORMAT_R32_TYPELESS;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(dev->CreateTexture2D(&desc, nullptr, &tex))) { Release(); return false; }

        for (UINT i = 0; i < slices; ++i) {
            D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
            dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
            dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
            dsvDesc.Texture2DArray.MipSlice = 0;
            dsvDesc.Texture2DArray.FirstArraySlice = i;
            dsvDesc.Texture2DArray.ArraySize = 1;
            if (FAILED(dev->CreateDepthStencilView(tex, &dsvDesc, &dsv[i]))) { Release(); return false; }
        }

        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = DXGI_FORMAT_R32_FLOAT;
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
        srvDesc.Texture2DArray.MostDetailedMip = 0;
        srvDesc.Texture2DArray.MipLevels = 1;
        srvDesc.Texture2DArray.FirstArraySlice = 0;
        srvDesc.Texture2DArray.ArraySize = slices;
        if (FAILED(dev->CreateShaderResourceView(tex, &srvDesc, &srv))) { Release(); return false; }

        bytes = static_cast<std::uint64_t>(resolution) * resolution * slices * 4ull;
        return true;
    }
};

struct FrameTimerQueries {
    ID3D11Query* disjoint = nullptr;
    ID3D11Query* frameStart = nullptr;
    ID3D11Query* shadowEnd = nullptr;
    ID3D11Query* aoEnd = nullptr;
    ID3D11Query* sceneEnd = nullptr;
    ID3D11Query* bloomEnd = nullptr;
    ID3D11Query* postEnd = nullptr;
    bool issued = false;

    void Release() {
        SafeRelease(disjoint);
        SafeRelease(frameStart);
        SafeRelease(shadowEnd);
        SafeRelease(aoEnd);
        SafeRelease(sceneEnd);
        SafeRelease(bloomEnd);
        SafeRelease(postEnd);
        issued = false;
    }

    bool Create(ID3D11Device* dev) {
        Release();
        D3D11_QUERY_DESC dq{};
        dq.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
        D3D11_QUERY_DESC tq{};
        tq.Query = D3D11_QUERY_TIMESTAMP;
        if (FAILED(dev->CreateQuery(&dq, &disjoint))) return false;
        if (FAILED(dev->CreateQuery(&tq, &frameStart)) ||
            FAILED(dev->CreateQuery(&tq, &shadowEnd)) ||
            FAILED(dev->CreateQuery(&tq, &aoEnd)) ||
            FAILED(dev->CreateQuery(&tq, &sceneEnd)) ||
            FAILED(dev->CreateQuery(&tq, &bloomEnd)) ||
            FAILED(dev->CreateQuery(&tq, &postEnd))) {
            Release();
            return false;
        }
        return true;
    }
};
} // namespace

struct Viewport::Impl {
    HWND window = nullptr;
    HWND notifyHost = nullptr;
    bool embeddedMode = false;
    bool showBuiltinGizmo = true;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* swapChain = nullptr;
    ID3D11Texture2D* embeddedTexture = nullptr;
    ID3D11ShaderResourceView* embeddedSRV = nullptr;
    ID3D11RenderTargetView* backBufferRTV = nullptr;

    RenderTarget2D hdrTarget;
    RenderTarget2D normalTarget;
    ID3D11Texture2D* depthTexture = nullptr;
    ID3D11DepthStencilView* depthView = nullptr;
    ID3D11ShaderResourceView* depthSRV = nullptr;

    RenderTarget2D ssaoRawTarget;
    RenderTarget2D ssaoBlurTargets[2];
    RenderTarget2D bloomMips[kBloomMips];
    RenderTarget2D postPingTarget;
    RenderTarget2D lumMips[kLumMips];
    ID3D11Texture2D* lumStaging = nullptr;

    ShadowArrayTarget shadowCascades;
    ShadowArrayTarget localShadows;

    ID3D11Texture2D* noiseTexture = nullptr;
    ID3D11ShaderResourceView* noiseSRV = nullptr;

    ID3D11VertexShader* meshVS = nullptr;
    ID3D11PixelShader* meshPS = nullptr;
    ID3D11VertexShader* shadowVS = nullptr;
    ID3D11VertexShader* skyVS = nullptr;
    ID3D11PixelShader* skyPS = nullptr;
    ID3D11VertexShader* lineVS = nullptr;
    ID3D11PixelShader* linePS = nullptr;

    ID3D11VertexShader* prepassVS = nullptr;
    ID3D11PixelShader* prepassPS = nullptr;
    ID3D11VertexShader* ssaoVS = nullptr;
    ID3D11PixelShader* ssaoPS = nullptr;
    ID3D11PixelShader* ssaoBlurPS = nullptr;

    ID3D11VertexShader* postVS = nullptr;
    ID3D11PixelShader* brightPassPS = nullptr;
    ID3D11PixelShader* downsamplePS = nullptr;
    ID3D11PixelShader* upsampleBlurPS = nullptr;
    ID3D11PixelShader* luminancePS = nullptr;
    ID3D11PixelShader* lumDownsamplePS = nullptr;
    ID3D11PixelShader* postCompositePS = nullptr;
    ID3D11PixelShader* sharpenOutputPS = nullptr;

    ID3D11InputLayout* meshInputLayout = nullptr;
    ID3D11InputLayout* lineInputLayout = nullptr;

    ID3D11Buffer* gridVertexBuffer = nullptr;
    UINT gridVertexCount = 0;
    ID3D11Buffer* dynamicLineBuffer = nullptr;
    UINT dynamicLineCapacity = 0;

    ID3D11Buffer* frameConstantBuffer = nullptr;
    ID3D11Buffer* objectConstantBuffer = nullptr;
    ID3D11Buffer* shadowPassConstantBuffer = nullptr;
    ID3D11Buffer* ssaoFrameConstantBuffer = nullptr;
    ID3D11Buffer* ssaoObjectConstantBuffer = nullptr;
    ID3D11Buffer* postConstantBuffer = nullptr;

    ID3D11SamplerState* linearWrapSampler = nullptr;
    ID3D11SamplerState* pointClampSampler = nullptr;
    ID3D11SamplerState* linearClampSampler = nullptr;
    ID3D11SamplerState* pointWrapSampler = nullptr;

    ID3D11RasterizerState* rasterCullBack = nullptr;
    ID3D11RasterizerState* rasterCullNone = nullptr;
    ID3D11RasterizerState* rasterWireframe = nullptr;
    ID3D11RasterizerState* shadowRasterizer = nullptr;

    ID3D11DepthStencilState* defaultDepthState = nullptr;
    ID3D11DepthStencilState* lessEqualNoWriteDepthState = nullptr;
    ID3D11DepthStencilState* alphaDepthState = nullptr;
    ID3D11DepthStencilState* skyDepthState = nullptr;
    ID3D11DepthStencilState* overlayDepthState = nullptr;
    ID3D11BlendState* alphaBlendState = nullptr;

    FrameTimerQueries timerQueries[kQueryFrames];
    std::uint64_t frameIndex = 0;

    RenderResourceCache resources;

    int width = 1, height = 1;
    int renderWidth = 1, renderHeight = 1;
    float currentRenderScale = 1.0f;
    bool currentAoHalfRes = true;
    float currentBloomScale = 0.5f;
    int currentShadowRes = 2048;
    int currentCascades = 3;
    int currentLocalShadowSlices = 0;

    float yaw = -2.43f, pitch = -0.22f;
    XMFLOAT3 cameraPosition{7.0f, 3.0f, 8.0f};
    XMFLOAT4X4 lastView{}, lastProjection{}, lastInvViewProj{};
    float adaptedExposure = 1.0f;
    XMFLOAT4 ssaoKernel[32]{};

    Gameplay::Scene* scene = nullptr;
    EntityId selectedEntity = 0;
    EntityId cameraPreviewEntity = 0;

    GizmoMode gizmoMode = GizmoMode::Translate;
    GizmoSpace gizmoSpace = GizmoSpace::World;
    ViewportRenderOptions options{};
    ViewportStats stats{};
    GraphicsDiagnostics diagnostics{};

    std::chrono::steady_clock::time_point lastFrame{};
    std::chrono::steady_clock::time_point startTime{};
    std::chrono::steady_clock::time_point lastNavigationUpdate{};
    float fpsSmoothed = 60.0f;
    float lastDeltaSeconds = 0.016f;

    bool flying = false;
    bool cursorHidden = false;
    bool rawMouseEnabled = false;
    int hoveredHandle = -1;
    bool draggingGizmo = false;
    int activeHandle = -1;
    Vec3 gizmoOrigin{};
    Vec3 gizmoAxes[3]{{1,0,0},{0,1,0},{0,0,1}};
    Vec3 dragPlaneNormal{0,1,0};
    Vec3 dragStartHit{};
    float dragStartAngle = 0.0f;
    Gameplay::TransformComponent dragStartTransform{};

    std::vector<XMMATRIX> lastCascadeVPs;
    std::vector<XMMATRIX> lastLocalShadowVPs;

    void ReleaseSizeTargets() {
        SafeRelease(backBufferRTV);
        SafeRelease(embeddedSRV);
        SafeRelease(embeddedTexture);
        hdrTarget.Release();
        normalTarget.Release();
        SafeRelease(depthSRV);
        SafeRelease(depthView);
        SafeRelease(depthTexture);
        ssaoRawTarget.Release();
        ssaoBlurTargets[0].Release();
        ssaoBlurTargets[1].Release();
        for (auto& m : bloomMips) m.Release();
        postPingTarget.Release();
        for (auto& l : lumMips) l.Release();
        SafeRelease(lumStaging);
    }

    void Shutdown() {
        if (context) context->ClearState();
        resources.Shutdown();
        ReleaseSizeTargets();
        shadowCascades.Release();
        localShadows.Release();
        SafeRelease(noiseSRV);
        SafeRelease(noiseTexture);

        for (auto& q : timerQueries) q.Release();

        SafeRelease(meshVS);
        SafeRelease(meshPS);
        SafeRelease(shadowVS);
        SafeRelease(skyVS);
        SafeRelease(skyPS);
        SafeRelease(lineVS);
        SafeRelease(linePS);
        SafeRelease(prepassVS);
        SafeRelease(prepassPS);
        SafeRelease(ssaoVS);
        SafeRelease(ssaoPS);
        SafeRelease(ssaoBlurPS);
        SafeRelease(postVS);
        SafeRelease(brightPassPS);
        SafeRelease(downsamplePS);
        SafeRelease(upsampleBlurPS);
        SafeRelease(luminancePS);
        SafeRelease(lumDownsamplePS);
        SafeRelease(postCompositePS);
        SafeRelease(sharpenOutputPS);

        SafeRelease(meshInputLayout);
        SafeRelease(lineInputLayout);
        SafeRelease(gridVertexBuffer);
        SafeRelease(dynamicLineBuffer);
        SafeRelease(frameConstantBuffer);
        SafeRelease(objectConstantBuffer);
        SafeRelease(shadowPassConstantBuffer);
        SafeRelease(ssaoFrameConstantBuffer);
        SafeRelease(ssaoObjectConstantBuffer);
        SafeRelease(postConstantBuffer);

        SafeRelease(linearWrapSampler);
        SafeRelease(pointClampSampler);
        SafeRelease(linearClampSampler);
        SafeRelease(pointWrapSampler);
        SafeRelease(rasterCullBack);
        SafeRelease(rasterCullNone);
        SafeRelease(rasterWireframe);
        SafeRelease(shadowRasterizer);
        SafeRelease(defaultDepthState);
        SafeRelease(lessEqualNoWriteDepthState);
        SafeRelease(alphaDepthState);
        SafeRelease(skyDepthState);
        SafeRelease(overlayDepthState);
        SafeRelease(alphaBlendState);

        SafeRelease(swapChain);
        SafeRelease(context);
        SafeRelease(device);
        stats.gpuReady = false;
    }

    void UpdateTargetMemoryDiagnostics() {
        std::uint64_t total = static_cast<std::uint64_t>(width) * height * 4ull * 2ull; // backbuffers
        total += hdrTarget.bytes + normalTarget.bytes + postPingTarget.bytes;
        total += static_cast<std::uint64_t>(renderWidth) * renderHeight * 4ull; // depth D24S8
        total += ssaoRawTarget.bytes + ssaoBlurTargets[0].bytes + ssaoBlurTargets[1].bytes;
        for (const auto& m : bloomMips) total += m.bytes;
        for (const auto& l : lumMips) total += l.bytes;
        total += shadowCascades.bytes + localShadows.bytes;
        diagnostics.renderTargetBytes = total;
    }

    bool CreateTargets() {
        if (embeddedMode) {
            D3D11_TEXTURE2D_DESC td{};
            td.Width = static_cast<UINT>(width);
            td.Height = static_cast<UINT>(height);
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(device->CreateTexture2D(&td, nullptr, &embeddedTexture))) return false;
            if (FAILED(device->CreateRenderTargetView(embeddedTexture, nullptr, &backBufferRTV))) return false;
            if (FAILED(device->CreateShaderResourceView(embeddedTexture, nullptr, &embeddedSRV))) return false;
        } else {
            ID3D11Texture2D* backBuffer = nullptr;
            if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer)))) return false;
            const HRESULT targetResult = device->CreateRenderTargetView(backBuffer, nullptr, &backBufferRTV);
            backBuffer->Release();
            if (FAILED(targetResult)) return false;
        }

        currentRenderScale = (std::clamp)(options.renderer.renderScale, 0.5f, 1.5f);
        currentAoHalfRes = options.ao.halfResolution;
        currentBloomScale = options.post.bloomScale;

        renderWidth = (std::max)(1, static_cast<int>(std::round(width * currentRenderScale)));
        renderHeight = (std::max)(1, static_cast<int>(std::round(height * currentRenderScale)));

        if (!hdrTarget.Create(device, renderWidth, renderHeight, DXGI_FORMAT_R16G16B16A16_FLOAT, 8)) return false;
        if (!normalTarget.Create(device, renderWidth, renderHeight, DXGI_FORMAT_R16G16B16A16_FLOAT, 8)) return false;
        if (!postPingTarget.Create(device, renderWidth, renderHeight, DXGI_FORMAT_R16G16B16A16_FLOAT, 8)) return false;

        D3D11_TEXTURE2D_DESC depth{};
        depth.Width = static_cast<UINT>(renderWidth);
        depth.Height = static_cast<UINT>(renderHeight);
        depth.MipLevels = 1;
        depth.ArraySize = 1;
        depth.Format = DXGI_FORMAT_R24G8_TYPELESS;
        depth.SampleDesc.Count = 1;
        depth.Usage = D3D11_USAGE_DEFAULT;
        depth.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&depth, nullptr, &depthTexture))) return false;

        D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
        dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        if (FAILED(device->CreateDepthStencilView(depthTexture, &dsvDesc, &depthView))) return false;

        D3D11_SHADER_RESOURCE_VIEW_DESC depthSrvDesc{};
        depthSrvDesc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        depthSrvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        depthSrvDesc.Texture2D.MipLevels = 1;
        if (FAILED(device->CreateShaderResourceView(depthTexture, &depthSrvDesc, &depthSRV))) return false;

        const int aoW = currentAoHalfRes ? (std::max)(1, renderWidth / 2) : renderWidth;
        const int aoH = currentAoHalfRes ? (std::max)(1, renderHeight / 2) : renderHeight;
        if (!ssaoRawTarget.Create(device, aoW, aoH, DXGI_FORMAT_R16G16_FLOAT, 4)) return false;
        if (!ssaoBlurTargets[0].Create(device, aoW, aoH, DXGI_FORMAT_R16G16_FLOAT, 4)) return false;
        if (!ssaoBlurTargets[1].Create(device, aoW, aoH, DXGI_FORMAT_R16G16_FLOAT, 4)) return false;

        int bw = (std::max)(1, static_cast<int>(std::round(renderWidth * currentBloomScale)));
        int bh = (std::max)(1, static_cast<int>(std::round(renderHeight * currentBloomScale)));
        for (int i = 0; i < kBloomMips; ++i) {
            if (!bloomMips[i].Create(device, bw, bh, DXGI_FORMAT_R16G16B16A16_FLOAT, 8)) return false;
            bw = (std::max)(1, bw / 2);
            bh = (std::max)(1, bh / 2);
        }

        const int lumSizes[kLumMips] = {64, 16, 4, 1};
        for (int i = 0; i < kLumMips; ++i) {
            if (!lumMips[i].Create(device, lumSizes[i], lumSizes[i], DXGI_FORMAT_R32_FLOAT, 4)) return false;
        }
        D3D11_TEXTURE2D_DESC stDesc{};
        stDesc.Width = 1;
        stDesc.Height = 1;
        stDesc.MipLevels = 1;
        stDesc.ArraySize = 1;
        stDesc.Format = DXGI_FORMAT_R32_FLOAT;
        stDesc.SampleDesc.Count = 1;
        stDesc.Usage = D3D11_USAGE_STAGING;
        stDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device->CreateTexture2D(&stDesc, nullptr, &lumStaging))) return false;

        UpdateTargetMemoryDiagnostics();
        return true;
    }

    int DesiredLocalShadowSlices() const {
        if (!scene || !options.shadows.enabled || !options.shadows.localShadowsEnabled) return 0;
        int visibleEnabledLights = 0;
        int slices = 0;
        bool primaryDirectionalAllocated = false;
        for (const auto& entity : scene->entities) {
            if (!scene->IsEffectivelyVisible(entity.id)) continue;
            const auto* light = entity.FindComponent(Gameplay::ComponentType::Light);
            if (!light || !light->enabled) continue;
            if (visibleEnabledLights++ >= kMaxLights) break;
            if (!light->castShadows) continue;
            if (light->lightType == Gameplay::LightType::Directional) {
                if (!primaryDirectionalAllocated) primaryDirectionalAllocated = true;
                else ++slices;
            } else {
                slices += light->lightType == Gameplay::LightType::Point ? 6 : 1;
            }
            if (slices >= kMaxLocalShadowMatrices) return kMaxLocalShadowMatrices;
        }
        return slices;
    }

    bool EnsureShadowTargets() {
        const int wantRes = options.shadows.enabled ? options.shadows.resolution : 0;
        const int wantCascades = options.shadows.enabled ? (std::clamp)(options.shadows.cascadeCount, 1, 4) : 0;
        const int wantLocalSlices = DesiredLocalShadowSlices();

        bool changed = false;
        if (wantRes != currentShadowRes || wantCascades != currentCascades) {
            if (wantRes > 0 && wantCascades > 0) {
                if (!shadowCascades.Create(device, static_cast<UINT>(wantRes), static_cast<UINT>(wantCascades))) return false;
            } else {
                shadowCascades.Release();
            }
            currentShadowRes = wantRes;
            currentCascades = wantCascades;
            changed = true;
        }

        const int localRes = wantRes > 0 ? (std::min)(wantRes, 1024) : 0;
        if (wantLocalSlices != currentLocalShadowSlices ||
            (wantLocalSlices > 0 && static_cast<int>(localShadows.resolution) != localRes)) {
            if (localRes > 0 && wantLocalSlices > 0) {
                if (!localShadows.Create(device, static_cast<UINT>(localRes), static_cast<UINT>(wantLocalSlices))) return false;
            } else {
                localShadows.Release();
            }
            currentLocalShadowSlices = wantLocalSlices;
            changed = true;
        }
        if (changed) UpdateTargetMemoryDiagnostics();
        return true;
    }

    bool CompileShaderBlob(const std::filesystem::path& path, const char* entry, const char* target, ID3DBlob*& outBlob) {
        ID3DBlob* errors = nullptr;
        const HRESULT hr = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
            entry, target, D3DCOMPILE_ENABLE_STRICTNESS, 0, &outBlob, &errors);
        if (FAILED(hr)) {
            std::string errMsg = "Compile failed";
            if (errors) {
                errMsg = static_cast<const char*>(errors->GetBufferPointer());
                errors->Release();
            }
            ShaderCompileErrorRecord rec{path.filename().u8string(), entry, errMsg};
            diagnostics.shaderErrors.push_back(rec);
            Core::Log::Error("Graphics", rec.file + " (" + rec.entryPoint + "): " + rec.message);
            return false;
        }
        if (errors) errors->Release();
        return true;
    }

    bool CreateShaders() {
        diagnostics.shaderErrors.clear();
        const auto mainPath = ShaderFilePath(L"Viewport.hlsl");
        const auto ssaoPath = ShaderFilePath(L"SSAO.hlsl");
        const auto postPath = ShaderFilePath(L"PostProcess.hlsl");

        auto compileVS = [&](const std::filesystem::path& path, const char* entry, ID3D11VertexShader*& dst, ID3DBlob** keepBlob = nullptr) {
            ID3DBlob* blob = nullptr;
            if (!CompileShaderBlob(path, entry, "vs_4_0", blob)) return false;
            const HRESULT hr = device->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &dst);
            if (keepBlob) *keepBlob = blob;
            else blob->Release();
            return SUCCEEDED(hr);
        };
        auto compilePS = [&](const std::filesystem::path& path, const char* entry, ID3D11PixelShader*& dst) {
            ID3DBlob* blob = nullptr;
            if (!CompileShaderBlob(path, entry, "ps_4_0", blob)) return false;
            const HRESULT hr = device->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &dst);
            blob->Release();
            return SUCCEEDED(hr);
        };

        ID3DBlob* mvsBlob = nullptr;
        ID3DBlob* lvsBlob = nullptr;
        bool ok =
            compileVS(mainPath, "MeshVS", meshVS, &mvsBlob) &&
            compilePS(mainPath, "MeshPS", meshPS) &&
            compileVS(mainPath, "ShadowVS", shadowVS) &&
            compileVS(mainPath, "SkyVS", skyVS) &&
            compilePS(mainPath, "SkyPS", skyPS) &&
            compileVS(mainPath, "LineVS", lineVS, &lvsBlob) &&
            compilePS(mainPath, "LinePS", linePS) &&
            compileVS(ssaoPath, "PrepassVS", prepassVS) &&
            compilePS(ssaoPath, "PrepassPS", prepassPS) &&
            compileVS(ssaoPath, "FullscreenVS", ssaoVS) &&
            compilePS(ssaoPath, "SsaoPS", ssaoPS) &&
            compilePS(ssaoPath, "SsaoBlurPS", ssaoBlurPS) &&
            compileVS(postPath, "PostVS", postVS) &&
            compilePS(postPath, "BrightPassPS", brightPassPS) &&
            compilePS(postPath, "DownsamplePS", downsamplePS) &&
            compilePS(postPath, "UpsampleBlurPS", upsampleBlurPS) &&
            compilePS(postPath, "LuminancePS", luminancePS) &&
            compilePS(postPath, "LumDownsamplePS", lumDownsamplePS) &&
            compilePS(postPath, "PostCompositePS", postCompositePS) &&
            compilePS(postPath, "SharpenOutputPS", sharpenOutputPS);

        if (ok && mvsBlob && lvsBlob) {
            const D3D11_INPUT_ELEMENT_DESC meshLayoutDesc[] = {
                {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0}
            };
            const D3D11_INPUT_ELEMENT_DESC lineLayoutDesc[] = {
                {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}
            };
            ok = SUCCEEDED(device->CreateInputLayout(meshLayoutDesc, 4, mvsBlob->GetBufferPointer(), mvsBlob->GetBufferSize(), &meshInputLayout)) &&
                 SUCCEEDED(device->CreateInputLayout(lineLayoutDesc, 2, lvsBlob->GetBufferPointer(), lvsBlob->GetBufferSize(), &lineInputLayout));
        }

        SafeRelease(mvsBlob);
        SafeRelease(lvsBlob);
        return ok;
    }

    bool InitSsaoKernelAndNoise() {
        std::mt19937 rng(1337u);
        std::uniform_real_distribution<float> distSigned(-1.0f, 1.0f);
        std::uniform_real_distribution<float> distUnit(0.05f, 1.0f);

        for (int i = 0; i < 32; ++i) {
            Vec3 sample{distSigned(rng), distSigned(rng), distUnit(rng)};
            sample = Math::Normalize(sample, {0.0f, 0.0f, 1.0f});
            float scale = static_cast<float>(i) / 32.0f;
            scale = 0.1f + 0.9f * (scale * scale);
            sample = Math::Scale(sample, scale * distUnit(rng));
            ssaoKernel[i] = {sample.x, sample.y, sample.z, 0.0f};
        }

        std::uint8_t noisePixels[16 * 4]{};
        for (int i = 0; i < 16; ++i) {
            const float x = distSigned(rng) * 0.5f + 0.5f;
            const float y = distSigned(rng) * 0.5f + 0.5f;
            noisePixels[i * 4 + 0] = static_cast<std::uint8_t>((std::clamp)(x, 0.0f, 1.0f) * 255.0f);
            noisePixels[i * 4 + 1] = static_cast<std::uint8_t>((std::clamp)(y, 0.0f, 1.0f) * 255.0f);
            noisePixels[i * 4 + 2] = 128;
            noisePixels[i * 4 + 3] = 255;
        }
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = 4;
        desc.Height = 4;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{noisePixels, 16, 0};
        if (FAILED(device->CreateTexture2D(&desc, &init, &noiseTexture))) return false;
        return SUCCEEDED(device->CreateShaderResourceView(noiseTexture, nullptr, &noiseSRV));
    }

    void QueryAdapterInfo(D3D_FEATURE_LEVEL selected) {
        diagnostics.featureLevel = selected >= D3D_FEATURE_LEVEL_11_0 ? "11_0" : "10_0";
        IDXGIDevice* dxgiDev = nullptr;
        if (SUCCEEDED(device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgiDev))) && dxgiDev) {
            IDXGIAdapter* adapter = nullptr;
            if (SUCCEEDED(dxgiDev->GetAdapter(&adapter)) && adapter) {
                DXGI_ADAPTER_DESC desc{};
                if (SUCCEEDED(adapter->GetDesc(&desc))) {
                    diagnostics.adapterName = NarrowAscii(desc.Description);
                }
                adapter->Release();
            }
            dxgiDev->Release();
        }
    }

    bool Initialize(HWND hwnd) {
        window = hwnd;
        RECT client{};
        GetClientRect(hwnd, &client);
        width = (std::max)(1, static_cast<int>(client.right - client.left));
        height = (std::max)(1, static_cast<int>(client.bottom - client.top));
        startTime = std::chrono::steady_clock::now();
        lastFrame = startTime;
        lastNavigationUpdate = startTime;

        ApplyQualityPreset(options.preset, options.shadows, options.ao, options.post, options.renderer);

        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferCount = 2;
        desc.BufferDesc.Width = static_cast<UINT>(width);
        desc.BufferDesc.Height = static_cast<UINT>(height);
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow = hwnd;
        desc.SampleDesc.Count = 1;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        const D3D_FEATURE_LEVEL requested[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
        D3D_FEATURE_LEVEL selected{};
        HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, requested, 2,
            D3D11_SDK_VERSION, &desc, &swapChain, &device, &selected, &context);
        if (FAILED(hr)) {
            Core::Log::Warning("Graphics", "Hardware D3D11 initialization failed; trying WARP software adapter.");
            hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, requested, 2,
                D3D11_SDK_VERSION, &desc, &swapChain, &device, &selected, &context);
            if (FAILED(hr)) {
                Core::Log::Error("Graphics", "Could not initialize Direct3D 11 device or swap chain.");
                return false;
            }
        }
        QueryAdapterInfo(selected);
        return InitializeSharedResources();
    }

    bool InitializeEmbedded(ID3D11Device* sharedDevice, ID3D11DeviceContext* sharedContext, HWND host) {
        if (!sharedDevice || !sharedContext) return false;
        embeddedMode = true;
        showBuiltinGizmo = false;
        notifyHost = host;
        width = 640;
        height = 360;
        device = sharedDevice;
        device->AddRef();
        context = sharedContext;
        context->AddRef();
        QueryAdapterInfo(device->GetFeatureLevel());
        return InitializeSharedResources();
    }

    bool InitializeSharedResources() {
        if (!CreateTargets() || !EnsureShadowTargets() || !CreateShaders() || !InitSsaoKernelAndNoise()) {
            Core::Log::Error("Graphics", "Failed creating D3D11 render targets or shaders.");
            return false;
        }
        resources.Initialize(device);

        const auto grid = MakeGrid();
        gridVertexCount = static_cast<UINT>(grid.size());
        D3D11_BUFFER_DESC gvDesc{};
        gvDesc.ByteWidth = static_cast<UINT>(grid.size() * sizeof(LineVertex));
        gvDesc.Usage = D3D11_USAGE_IMMUTABLE;
        gvDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA gvData{grid.data(), 0, 0};
        if (FAILED(device->CreateBuffer(&gvDesc, &gvData, &gridVertexBuffer))) return false;

        auto makeCB = [&](UINT byteSize, ID3D11Buffer*& outBuf) {
            D3D11_BUFFER_DESC cbd{};
            cbd.ByteWidth = byteSize;
            cbd.Usage = D3D11_USAGE_DEFAULT;
            cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            return SUCCEEDED(device->CreateBuffer(&cbd, nullptr, &outBuf));
        };
        if (!makeCB(sizeof(FrameConstants), frameConstantBuffer) ||
            !makeCB(sizeof(ObjectConstants), objectConstantBuffer) ||
            !makeCB(sizeof(ShadowPassConstants), shadowPassConstantBuffer) ||
            !makeCB(sizeof(SsaoFrameConstants), ssaoFrameConstantBuffer) ||
            !makeCB(sizeof(SsaoObjectConstants), ssaoObjectConstantBuffer) ||
            !makeCB(sizeof(PostConstants), postConstantBuffer)) {
            return false;
        }

        auto makeSampler = [&](D3D11_FILTER filter, D3D11_TEXTURE_ADDRESS_MODE addr, ID3D11SamplerState*& outSamp) {
            D3D11_SAMPLER_DESC sd{};
            sd.Filter = filter;
            sd.AddressU = sd.AddressV = sd.AddressW = addr;
            sd.MaxLOD = D3D11_FLOAT32_MAX;
            return SUCCEEDED(device->CreateSamplerState(&sd, &outSamp));
        };
        if (!makeSampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_WRAP, linearWrapSampler) ||
            !makeSampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_CLAMP, pointClampSampler) ||
            !makeSampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_CLAMP, linearClampSampler) ||
            !makeSampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_WRAP, pointWrapSampler)) {
            return false;
        }

        D3D11_RASTERIZER_DESC rBack{};
        rBack.FillMode = D3D11_FILL_SOLID;
        rBack.CullMode = D3D11_CULL_BACK;
        rBack.FrontCounterClockwise = FALSE;
        rBack.DepthClipEnable = TRUE;
        if (FAILED(device->CreateRasterizerState(&rBack, &rasterCullBack))) return false;

        D3D11_RASTERIZER_DESC rNone = rBack;
        rNone.CullMode = D3D11_CULL_NONE;
        if (FAILED(device->CreateRasterizerState(&rNone, &rasterCullNone))) return false;

        D3D11_RASTERIZER_DESC rWire = rNone;
        rWire.FillMode = D3D11_FILL_WIREFRAME;
        if (FAILED(device->CreateRasterizerState(&rWire, &rasterWireframe))) return false;

        D3D11_RASTERIZER_DESC rShadow = rBack;
        rShadow.DepthBias = 600;
        rShadow.SlopeScaledDepthBias = 1.6f;
        rShadow.DepthBiasClamp = 0.0f;
        if (FAILED(device->CreateRasterizerState(&rShadow, &shadowRasterizer))) return false;

        D3D11_DEPTH_STENCIL_DESC defDepth{};
        defDepth.DepthEnable = TRUE;
        defDepth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        defDepth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        if (FAILED(device->CreateDepthStencilState(&defDepth, &defaultDepthState))) return false;

        D3D11_DEPTH_STENCIL_DESC aDepth = defDepth;
        aDepth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        if (FAILED(device->CreateDepthStencilState(&aDepth, &alphaDepthState))) return false;

        D3D11_DEPTH_STENCIL_DESC leNoWrite = defDepth;
        leNoWrite.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        if (FAILED(device->CreateDepthStencilState(&leNoWrite, &lessEqualNoWriteDepthState))) return false;

        D3D11_DEPTH_STENCIL_DESC skyDepth{};
        skyDepth.DepthEnable = FALSE;
        skyDepth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        skyDepth.DepthFunc = D3D11_COMPARISON_ALWAYS;
        if (FAILED(device->CreateDepthStencilState(&skyDepth, &skyDepthState))) return false;

        if (FAILED(device->CreateDepthStencilState(&skyDepth, &overlayDepthState))) return false;

        D3D11_BLEND_DESC blendDesc{};
        blendDesc.RenderTarget[0].BlendEnable = TRUE;
        blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(device->CreateBlendState(&blendDesc, &alphaBlendState))) return false;

        diagnostics.gpuTimingSupported = true;
        for (auto& q : timerQueries) {
            if (!q.Create(device)) {
                diagnostics.gpuTimingSupported = false;
                break;
            }
        }

        stats.gpuReady = true;
        return true;
    }

    void Resize(int newWidth, int newHeight) {
        if ((!swapChain && !embeddedMode) || newWidth <= 0 || newHeight <= 0) return;
        if (embeddedMode && newWidth == width && newHeight == height && embeddedSRV) return;
        width = newWidth;
        height = newHeight;
        context->OMSetRenderTargets(0, nullptr, nullptr);
        ReleaseSizeTargets();
        if (embeddedMode) {
            CreateTargets();
        } else if (SUCCEEDED(swapChain->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN, 0))) {
            CreateTargets();
        }
    }

    void UnbindPSResources() {
        ID3D11ShaderResourceView* nulls[6]{};
        context->PSSetShaderResources(0, 6, nulls);
    }

    void UploadDynamicLines(const std::vector<LineVertex>& lines) {
        if (lines.empty() || !device) return;
        const UINT count = static_cast<UINT>(lines.size());
        if (!dynamicLineBuffer || count > dynamicLineCapacity) {
            SafeRelease(dynamicLineBuffer);
            dynamicLineCapacity = (std::max)(count, 2048u);
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = dynamicLineCapacity * sizeof(LineVertex);
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            if (FAILED(device->CreateBuffer(&desc, nullptr, &dynamicLineBuffer))) {
                dynamicLineCapacity = 0;
                return;
            }
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(context->Map(dynamicLineBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, lines.data(), lines.size() * sizeof(LineVertex));
            context->Unmap(dynamicLineBuffer, 0);
        }
    }

    void ComputeCameraMatrices(XMMATRIX& outView, XMMATRIX& outProj, XMFLOAT3& outCamPos, float& outFov, float& outNear, float& outFar) const {
        const float aspect = static_cast<float>(width) / static_cast<float>((std::max)(1, height));
        if (scene && cameraPreviewEntity != 0) {
            const auto camView = Gameplay::RuntimeSimulation::ResolvePrimaryCamera(*scene, cameraPreviewEntity);
            if (camView.valid) {
                outCamPos = {camView.position.x, camView.position.y, camView.position.z};
                outFov = camView.fieldOfView;
                outNear = camView.nearClip;
                outFar = camView.farClip;
                const XMVECTOR eye = ToXMV(camView.position, 1.0f);
                const XMVECTOR fwd = ToXMV(camView.forward, 0.0f);
                const XMVECTOR up = ToXMV(camView.up, 0.0f);
                outView = XMMatrixLookAtLH(eye, XMVectorAdd(eye, fwd), up);
                if (options.renderer.projectionMode == CameraProjectionMode::Orthographic) {
                    const float h = options.renderer.orthoSize;
                    outProj = XMMatrixOrthographicLH(h * aspect, h, camView.nearClip, camView.farClip);
                } else {
                    outProj = XMMatrixPerspectiveFovLH(XMConvertToRadians(camView.fieldOfView), aspect, camView.nearClip, camView.farClip);
                }
                return;
            }
        }
        outCamPos = cameraPosition;
        outFov = 50.0f;
        outNear = 0.08f;
        outFar = 350.0f;
        const float pitchCos = std::cos(pitch);
        const XMVECTOR forward = XMVectorSet(std::sin(yaw) * pitchCos, std::sin(pitch), std::cos(yaw) * pitchCos, 0.0f);
        const XMVECTOR eye = XMLoadFloat3(&cameraPosition);
        outView = XMMatrixLookAtLH(eye, XMVectorAdd(eye, forward), XMVectorSet(0, 1, 0, 0));
        if (options.renderer.projectionMode == CameraProjectionMode::Orthographic) {
            const float h = options.renderer.orthoSize;
            outProj = XMMatrixOrthographicLH(h * aspect, h, outNear, outFar);
        } else {
            outProj = XMMatrixPerspectiveFovLH(XMConvertToRadians(outFov), aspect, outNear, outFar);
        }
    }

    void ComputeGizmoBasis(const Gameplay::Entity& entity, Vec3& outOrigin, Vec3 outAxes[3], float& outScale) const {
        outOrigin = scene->ComputeWorldLocation(entity.id);
        if (gizmoSpace == GizmoSpace::Local) {
            const Math::Mat4 world = scene->ComputeWorldMatrix(entity.id);
            outAxes[0] = Math::Normalize(world.TransformDirection({1, 0, 0}), {1, 0, 0});
            outAxes[1] = Math::Normalize(world.TransformDirection({0, 1, 0}), {0, 1, 0});
            outAxes[2] = Math::Normalize(world.TransformDirection({0, 0, 1}), {0, 0, 1});
        } else {
            outAxes[0] = {1, 0, 0};
            outAxes[1] = {0, 1, 0};
            outAxes[2] = {0, 0, 1};
        }
        const float dist = Math::Length(Math::Sub(outOrigin, Vec3{cameraPosition.x, cameraPosition.y, cameraPosition.z}));
        outScale = options.renderer.projectionMode == CameraProjectionMode::Orthographic
            ? (std::clamp)(options.renderer.orthoSize * 0.12f, 0.7f, 6.0f)
            : (std::clamp)(dist * 0.16f, 0.7f, 6.0f);
    }

    XMFLOAT3 ProjectPoint(const Vec3& point) const {
        const XMVECTOR projected = XMVector3Project(XMVectorSet(point.x, point.y, point.z, 1.0f),
            0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f,
            XMLoadFloat4x4(&lastProjection), XMLoadFloat4x4(&lastView), XMMatrixIdentity());
        XMFLOAT3 screen{};
        XMStoreFloat3(&screen, projected);
        return screen;
    }

    void ScreenRay(POINT mouse, Vec3& outOrigin, Vec3& outDir) const {
        const float ndcX = (2.0f * static_cast<float>(mouse.x) / static_cast<float>((std::max)(1, width))) - 1.0f;
        const float ndcY = 1.0f - (2.0f * static_cast<float>(mouse.y) / static_cast<float>((std::max)(1, height)));
        const XMMATRIX invVP = XMLoadFloat4x4(&lastInvViewProj);
        const XMVECTOR nearPt = XMVector3TransformCoord(XMVectorSet(ndcX, ndcY, 0.0f, 1.0f), invVP);
        const XMVECTOR farPt = XMVector3TransformCoord(XMVectorSet(ndcX, ndcY, 1.0f, 1.0f), invVP);
        outOrigin = ToVec3(nearPt);
        outDir = Math::Normalize(Math::Sub(ToVec3(farPt), outOrigin), {0, 0, 1});
    }

    bool RayPlaneHit(const Vec3& rayOrigin, const Vec3& rayDir, const Vec3& planePoint, const Vec3& planeNormal, Vec3& outHit) const {
        const float denom = Math::Dot(rayDir, planeNormal);
        if (std::abs(denom) < 1e-5f) return false;
        const float t = Math::Dot(Math::Sub(planePoint, rayOrigin), planeNormal) / denom;
        if (t < 0.0f) return false;
        outHit = Math::Add(rayOrigin, Math::Scale(rayDir, t));
        return true;
    }

    int HitTestGizmo(POINT mouse) const {
        if (!scene || cameraPreviewEntity != 0) return -1;
        const auto* entity = scene->Find(selectedEntity);
        if (!entity) return -1;

        Vec3 origin{};
        Vec3 axes[3]{};
        float gScale = 1.0f;
        ComputeGizmoBasis(*entity, origin, axes, gScale);
        const XMFLOAT3 oScreen = ProjectPoint(origin);
        if (oScreen.z < 0.0f || oScreen.z > 1.0f) return -1;

        float bestDist = 14.0f;
        int bestHandle = -1;

        if (gizmoMode == GizmoMode::Translate) {
            const int planePairs[3][2] = {{0, 1}, {0, 2}, {1, 2}};
            for (int p = 0; p < 3; ++p) {
                const Vec3 center = Math::Add(origin, Math::Add(
                    Math::Scale(axes[planePairs[p][0]], 0.34f * gScale),
                    Math::Scale(axes[planePairs[p][1]], 0.34f * gScale)));
                const XMFLOAT3 sc = ProjectPoint(center);
                const float d = std::sqrt((mouse.x - sc.x) * (mouse.x - sc.x) + (mouse.y - sc.y) * (mouse.y - sc.y));
                if (d < 14.0f) return 3 + p;
            }
            for (int axis = 0; axis < 3; ++axis) {
                const Vec3 end = Math::Add(origin, Math::Scale(axes[axis], 1.25f * gScale));
                const XMFLOAT3 bScreen = ProjectPoint(end);
                float t = 0.0f;
                const float d = DistancePointToSegment2D(static_cast<float>(mouse.x), static_cast<float>(mouse.y),
                    oScreen.x, oScreen.y, bScreen.x, bScreen.y, t);
                if (d < bestDist && t > 0.12f) {
                    bestDist = d;
                    bestHandle = axis;
                }
            }
        } else if (gizmoMode == GizmoMode::Rotate) {
            constexpr int segs = 28;
            const float radius = 1.05f * gScale;
            for (int axis = 0; axis < 3; ++axis) {
                const Vec3 u = axes[(axis + 1) % 3];
                const Vec3 v = axes[(axis + 2) % 3];
                for (int i = 0; i < segs; ++i) {
                    const float a0 = (2.0f * Math::kPi * i) / segs;
                    const float a1 = (2.0f * Math::kPi * (i + 1)) / segs;
                    const Vec3 p0 = Math::Add(origin, Math::Add(Math::Scale(u, std::cos(a0) * radius), Math::Scale(v, std::sin(a0) * radius)));
                    const Vec3 p1 = Math::Add(origin, Math::Add(Math::Scale(u, std::cos(a1) * radius), Math::Scale(v, std::sin(a1) * radius)));
                    const XMFLOAT3 s0 = ProjectPoint(p0), s1 = ProjectPoint(p1);
                    float t = 0.0f;
                    const float d = DistancePointToSegment2D(static_cast<float>(mouse.x), static_cast<float>(mouse.y),
                        s0.x, s0.y, s1.x, s1.y, t);
                    if (d < bestDist) {
                        bestDist = d;
                        bestHandle = axis;
                    }
                }
            }
        } else if (gizmoMode == GizmoMode::Scale) {
            const float centerDist = std::sqrt((mouse.x - oScreen.x) * (mouse.x - oScreen.x) + (mouse.y - oScreen.y) * (mouse.y - oScreen.y));
            if (centerDist < 14.0f) return 3;
            for (int axis = 0; axis < 3; ++axis) {
                const Vec3 end = Math::Add(origin, Math::Scale(axes[axis], 1.15f * gScale));
                const XMFLOAT3 bScreen = ProjectPoint(end);
                float t = 0.0f;
                const float d = DistancePointToSegment2D(static_cast<float>(mouse.x), static_cast<float>(mouse.y),
                    oScreen.x, oScreen.y, bScreen.x, bScreen.y, t);
                if (d < bestDist && t > 0.12f) {
                    bestDist = d;
                    bestHandle = axis;
                }
            }
        }
        return bestHandle;
    }

    Vec3 BestDragPlaneForAxis(const Vec3& axisDir, const Vec3& viewDir) const {
        Vec3 perp = Math::Cross(axisDir, viewDir);
        if (Math::LengthSq(perp) < 1e-4f) {
            perp = Math::Cross(axisDir, {0, 1, 0});
            if (Math::LengthSq(perp) < 1e-4f) perp = Math::Cross(axisDir, {1, 0, 0});
        }
        return Math::Normalize(Math::Cross(perp, axisDir), {0, 1, 0});
    }

    bool BeginGizmoDrag(POINT mouse, HWND hwnd) {
        const int handle = HitTestGizmo(mouse);
        if (handle < 0 || !scene) return false;
        auto* entity = scene->Find(selectedEntity);
        if (!entity) return false;

        float gScale = 1.0f;
        ComputeGizmoBasis(*entity, gizmoOrigin, gizmoAxes, gScale);

        Vec3 rayOrigin{}, rayDir{};
        ScreenRay(mouse, rayOrigin, rayDir);

        if (gizmoMode == GizmoMode::Translate) {
            if (handle >= 3) {
                const int planeNormals[3] = {2, 1, 0};
                dragPlaneNormal = gizmoAxes[planeNormals[handle - 3]];
            } else {
                const Vec3 viewDir = Math::Normalize(Math::Sub(gizmoOrigin, Vec3{cameraPosition.x, cameraPosition.y, cameraPosition.z}), {0, 0, 1});
                dragPlaneNormal = BestDragPlaneForAxis(gizmoAxes[handle], viewDir);
            }
            if (!RayPlaneHit(rayOrigin, rayDir, gizmoOrigin, dragPlaneNormal, dragStartHit)) return false;
        } else if (gizmoMode == GizmoMode::Rotate) {
            dragPlaneNormal = gizmoAxes[handle];
            if (!RayPlaneHit(rayOrigin, rayDir, gizmoOrigin, dragPlaneNormal, dragStartHit)) return false;
            const Vec3 rel = Math::Normalize(Math::Sub(dragStartHit, gizmoOrigin), gizmoAxes[(handle + 1) % 3]);
            const Vec3 u = gizmoAxes[(handle + 1) % 3];
            const Vec3 v = gizmoAxes[(handle + 2) % 3];
            dragStartAngle = std::atan2(Math::Dot(rel, v), Math::Dot(rel, u));
        } else if (gizmoMode == GizmoMode::Scale) {
            const Vec3 viewDir = Math::Normalize(Math::Sub(gizmoOrigin, Vec3{cameraPosition.x, cameraPosition.y, cameraPosition.z}), {0, 0, 1});
            dragPlaneNormal = (handle == 3)
                ? Math::Scale(viewDir, -1.0f)
                : BestDragPlaneForAxis(gizmoAxes[handle], viewDir);
            if (!RayPlaneHit(rayOrigin, rayDir, gizmoOrigin, dragPlaneNormal, dragStartHit)) return false;
        }

        PostMessageW(GetParent(hwnd), SceneGizmoDragStartedMessage, 0, 0);
        draggingGizmo = true;
        activeHandle = handle;
        dragStartTransform = entity->transform;
        SetCapture(hwnd);
        return true;
    }

    void UpdateGizmoDrag(POINT mouse, HWND hwnd) {
        if (!draggingGizmo || !scene) return;
        auto* entity = scene->Find(selectedEntity);
        if (!entity) return;

        Vec3 rayOrigin{}, rayDir{}, hit{};
        ScreenRay(mouse, rayOrigin, rayDir);
        if (!RayPlaneHit(rayOrigin, rayDir, gizmoOrigin, dragPlaneNormal, hit)) return;

        if (gizmoMode == GizmoMode::Translate) {
            Vec3 delta = Math::Sub(hit, dragStartHit);
            if (activeHandle < 3) {
                const float proj = Math::Dot(delta, gizmoAxes[activeHandle]);
                const float snapped = options.snapTranslate ? SnapValue(proj, options.translateSnapStep) : proj;
                delta = Math::Scale(gizmoAxes[activeHandle], snapped);
            } else if (options.snapTranslate) {
                const int pair[3][2] = {{0,1},{0,2},{1,2}};
                const int a0 = pair[activeHandle - 3][0], a1 = pair[activeHandle - 3][1];
                const float p0 = SnapValue(Math::Dot(delta, gizmoAxes[a0]), options.translateSnapStep);
                const float p1 = SnapValue(Math::Dot(delta, gizmoAxes[a1]), options.translateSnapStep);
                delta = Math::Add(Math::Scale(gizmoAxes[a0], p0), Math::Scale(gizmoAxes[a1], p1));
            }
            if (entity->parentId != 0) {
                Math::Mat4 invParent{};
                if (Math::Mat4::Inverse(scene->ComputeWorldMatrix(entity->parentId), invParent)) {
                    delta = invParent.TransformDirection(delta);
                }
            }
            entity->transform.location = Math::Add(dragStartTransform.location, delta);
        } else if (gizmoMode == GizmoMode::Rotate) {
            const Vec3 rel = Math::Normalize(Math::Sub(hit, gizmoOrigin), gizmoAxes[(activeHandle + 1) % 3]);
            const Vec3 u = gizmoAxes[(activeHandle + 1) % 3];
            const Vec3 v = gizmoAxes[(activeHandle + 2) % 3];
            const float angle = std::atan2(Math::Dot(rel, v), Math::Dot(rel, u));
            float deltaDeg = Math::ToDegrees(angle - dragStartAngle);
            if (deltaDeg > 180.0f) deltaDeg -= 360.0f;
            if (deltaDeg < -180.0f) deltaDeg += 360.0f;
            if (options.snapRotate) deltaDeg = SnapValue(deltaDeg, options.rotateSnapDeg);
            if (entity->parentId != 0 && gizmoSpace == GizmoSpace::World) {
                const Math::Mat4 startLocal = Math::Mat4::TRS(dragStartTransform.location, dragStartTransform.rotation, dragStartTransform.scale);
                const Math::Mat4 parentWorld = scene->ComputeWorldMatrix(entity->parentId);
                const Math::Mat4 startWorld = Math::Mat4::Multiply(startLocal, parentWorld);
                const XMVECTOR axisVec = ToXMV(gizmoAxes[activeHandle], 0.0f);
                const XMMATRIX rotDelta = XMMatrixRotationAxis(axisVec, Math::ToRadians(deltaDeg));
                Math::Mat4 rotDeltaM{};
                XMStoreFloat4x4(reinterpret_cast<XMFLOAT4X4*>(&rotDeltaM.m[0][0]), rotDelta);
                Vec3 wLoc{}, wRot{}, wScl{};
                Math::Mat4::DecomposeTRS(startWorld, wLoc, wRot, wScl);
                const Math::Mat4 rStart = Math::Mat4::RotationRollPitchYaw(Math::ToRadians(wRot.x), Math::ToRadians(wRot.y), Math::ToRadians(wRot.z));
                const Math::Mat4 rNew = Math::Mat4::Multiply(rStart, rotDeltaM);
                const Math::Mat4 worldNew = Math::Mat4::Multiply(Math::Mat4::Multiply(Math::Mat4::Scaling(wScl), rNew), Math::Mat4::Translation(wLoc));
                Math::Mat4 invParent{};
                if (Math::Mat4::Inverse(parentWorld, invParent)) {
                    Vec3 outL{}, outR{}, outS{};
                    Math::Mat4::DecomposeTRS(Math::Mat4::Multiply(worldNew, invParent), outL, outR, outS);
                    entity->transform.rotation = outR;
                }
            } else {
                entity->transform.rotation = dragStartTransform.rotation;
                if (activeHandle == 0) entity->transform.rotation.x += deltaDeg;
                else if (activeHandle == 1) entity->transform.rotation.y += deltaDeg;
                else entity->transform.rotation.z += deltaDeg;
            }
        } else if (gizmoMode == GizmoMode::Scale) {
            if (activeHandle == 3) {
                const Vec3 camRight{lastView._11, lastView._21, lastView._31};
                const Vec3 camUp{lastView._12, lastView._22, lastView._32};
                const Vec3 diff = Math::Sub(hit, dragStartHit);
                float delta = (Math::Dot(diff, camRight) + Math::Dot(diff, camUp)) * 0.6f;
                if (options.snapScale) delta = SnapValue(delta, options.scaleSnapStep);
                const float factor = (std::max)(0.02f, 1.0f + delta);
                entity->transform.scale = {
                    dragStartTransform.scale.x * factor,
                    dragStartTransform.scale.y * factor,
                    dragStartTransform.scale.z * factor
                };
            } else {
                const float proj = Math::Dot(Math::Sub(hit, dragStartHit), gizmoAxes[activeHandle]);
                const float delta = options.snapScale ? SnapValue(proj, options.scaleSnapStep) : proj;
                entity->transform.scale = dragStartTransform.scale;
                if (activeHandle == 0) entity->transform.scale.x = (std::max)(0.02f, dragStartTransform.scale.x + delta);
                else if (activeHandle == 1) entity->transform.scale.y = (std::max)(0.02f, dragStartTransform.scale.y + delta);
                else entity->transform.scale.z = (std::max)(0.02f, dragStartTransform.scale.z + delta);
            }
        }

        InvalidateRect(hwnd, nullptr, FALSE);
        PostMessageW(GetParent(hwnd), SceneTransformChangedMessage, 0, 0);
    }

    void PickEntityAt(POINT mouse, HWND hwnd) {
        if (!scene) return;
        Vec3 rayOrigin{}, rayDir{};
        ScreenRay(mouse, rayOrigin, rayDir);

        float closestDist = (std::numeric_limits<float>::max)();
        EntityId hitEntity = 0;

        for (const auto& entity : scene->entities) {
            if (!scene->IsEffectivelyVisible(entity.id)) continue;
            const Math::Mat4 world = scene->ComputeWorldMatrix(entity.id);

            if (const auto* meshComp = entity.FindComponent(Gameplay::ComponentType::StaticMesh)) {
                const GpuMesh* gpuMesh = resources.GetMeshAsset(meshComp->meshAsset, meshComp->primitive);
                if (gpuMesh && !gpuMesh->cpuMesh.indices.empty()) {
                    const Bounds3 worldBounds = Math::TransformBounds(gpuMesh->bounds, world);
                    float boundsDist = 0.0f;
                    if (Math::IntersectRayBounds(rayOrigin, rayDir, worldBounds, boundsDist)) {
                        if (gpuMesh->cpuMesh.indices.size() <= 150000) {
                            const auto& verts = gpuMesh->cpuMesh.vertices;
                            const auto& inds = gpuMesh->cpuMesh.indices;
                            for (std::size_t i = 0; i < inds.size(); i += 3) {
                                const Vec3 v0 = world.TransformPoint({verts[inds[i]].position[0], verts[inds[i]].position[1], verts[inds[i]].position[2]});
                                const Vec3 v1 = world.TransformPoint({verts[inds[i + 1]].position[0], verts[inds[i + 1]].position[1], verts[inds[i + 1]].position[2]});
                                const Vec3 v2 = world.TransformPoint({verts[inds[i + 2]].position[0], verts[inds[i + 2]].position[1], verts[inds[i + 2]].position[2]});
                                float triDist = 0.0f;
                                if (Math::IntersectRayTriangle(rayOrigin, rayDir, v0, v1, v2, triDist) && triDist < closestDist) {
                                    closestDist = triDist;
                                    hitEntity = entity.id;
                                }
                            }
                        } else if (boundsDist < closestDist) {
                            closestDist = boundsDist;
                            hitEntity = entity.id;
                        }
                    }
                }
            } else if (entity.FindComponent(Gameplay::ComponentType::Light) || entity.FindComponent(Gameplay::ComponentType::Camera)) {
                const Vec3 center = scene->ComputeWorldLocation(entity.id);
                float sphereDist = 0.0f;
                if (Math::IntersectRaySphere(rayOrigin, rayDir, center, 0.42f, sphereDist) && sphereDist < closestDist) {
                    closestDist = sphereDist;
                    hitEntity = entity.id;
                }
            }
        }

        if (hitEntity != selectedEntity) {
            selectedEntity = hitEntity;
            PostMessageW(GetParent(hwnd), SceneEntitySelectedMessage, 0, 0);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    }

    void UpdateNavigation(float deltaSeconds) {
        if (!flying || cameraPreviewEntity != 0) return;
        float forwardInput = 0.0f, sideInput = 0.0f, verticalInput = 0.0f;
        if (GetAsyncKeyState('W') & 0x8000) forwardInput += 1.0f;
        if (GetAsyncKeyState('S') & 0x8000) forwardInput -= 1.0f;
        if (GetAsyncKeyState('D') & 0x8000) sideInput += 1.0f;
        if (GetAsyncKeyState('A') & 0x8000) sideInput -= 1.0f;
        if (GetAsyncKeyState('E') & 0x8000) verticalInput += 1.0f;
        if (GetAsyncKeyState('Q') & 0x8000) verticalInput -= 1.0f;
        if (forwardInput == 0.0f && sideInput == 0.0f && verticalInput == 0.0f) return;

        const float pitchCos = std::cos(pitch);
        const XMVECTOR forward = XMVectorSet(std::sin(yaw) * pitchCos, std::sin(pitch), std::cos(yaw) * pitchCos, 0.0f);
        const XMVECTOR right = XMVectorSet(std::cos(yaw), 0.0f, -std::sin(yaw), 0.0f);
        XMVECTOR movement = XMVectorAdd(XMVectorScale(forward, forwardInput), XMVectorScale(right, sideInput));
        movement = XMVectorAdd(movement, XMVectorSet(0.0f, verticalInput, 0.0f, 0.0f));
        if (XMVectorGetX(XMVector3LengthSq(movement)) > 1.0f) movement = XMVector3Normalize(movement);
        const float speed = options.cameraSpeed * ((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? 3.0f : 1.0f) * deltaSeconds;
        XMStoreFloat3(&cameraPosition, XMVectorAdd(XMLoadFloat3(&cameraPosition), XMVectorScale(movement, speed)));
    }

    void AdvanceNavigation(std::chrono::steady_clock::time_point now) {
        if (lastNavigationUpdate.time_since_epoch().count() == 0) {
            lastNavigationUpdate = now;
            return;
        }
        const float dt = std::chrono::duration<float>(now - lastNavigationUpdate).count();
        lastNavigationUpdate = now;
        UpdateNavigation((std::clamp)(dt, 0.0f, 0.05f));
    }

    void RenderFrame(std::chrono::steady_clock::time_point now, bool advanceNavigation) {
        const float rawDt = std::chrono::duration<float>(now - lastFrame).count();
        lastFrame = now;
        lastDeltaSeconds = (std::clamp)(rawDt, 0.001f, 0.1f);
        if (rawDt > 0.0001f) {
            const float instFps = 1.0f / rawDt;
            fpsSmoothed = fpsSmoothed * 0.9f + instFps * 0.1f;
        }
        if (advanceNavigation) AdvanceNavigation(now);
        Draw();
    }

    void AppendOverlaysAndGizmos(std::vector<LineVertex>& lines, std::vector<LineVertex>& gizmos) {
        if (options.renderer.showShadowFrustumDebug) {
            constexpr float cColors[4][4] = {
                {0.20f, 0.85f, 0.35f, 1.0f},
                {0.95f, 0.85f, 0.20f, 1.0f},
                {0.95f, 0.45f, 0.15f, 1.0f},
                {0.90f, 0.18f, 0.25f, 1.0f}
            };
            for (std::size_t i = 0; i < lastCascadeVPs.size() && i < 4; ++i) {
                AppendFrustumFromVP(lines, lastCascadeVPs[i], cColors[i]);
            }
            constexpr float spotCol[4] = {0.80f, 0.50f, 0.95f, 1.0f};
            for (const auto& svp : lastLocalShadowVPs) {
                AppendFrustumFromVP(lines, svp, spotCol);
            }
        }

        if (!scene) return;
        for (const auto& entity : scene->entities) {
            if (!scene->IsEffectivelyVisible(entity.id)) continue;
            const bool isSelected = entity.id == selectedEntity;
            const Math::Mat4 world = scene->ComputeWorldMatrix(entity.id);
            const Vec3 pos{world.m[3][0], world.m[3][1], world.m[3][2]};

            if (options.showLightMarkers) {
                if (const auto* light = entity.FindComponent(Gameplay::ComponentType::Light)) {
                    const float c[4] = {
                        light->enabled ? light->color.x : 0.35f,
                        light->enabled ? light->color.y : 0.35f,
                        light->enabled ? light->color.z : 0.35f,
                        1.0f
                    };
                    const Vec3 fwd = Math::Normalize(world.TransformDirection({0, 0, 1}), {0, 0, 1});
                    const Vec3 right = Math::Normalize(world.TransformDirection({1, 0, 0}), {1, 0, 0});
                    const Vec3 up = Math::Normalize(world.TransformDirection({0, 1, 0}), {0, 1, 0});
                    if (light->lightType == Gameplay::LightType::Directional) {
                        AppendCircle(lines, pos, right, up, 0.32f, 16, c);
                        AppendLine(lines, pos, Math::Add(pos, Math::Scale(fwd, 1.4f)), c);
                        AppendLine(lines, Math::Add(pos, Math::Scale(right, 0.25f)), Math::Add(Math::Add(pos, Math::Scale(right, 0.25f)), Math::Scale(fwd, 0.9f)), c);
                        AppendLine(lines, Math::Sub(pos, Math::Scale(right, 0.25f)), Math::Add(Math::Sub(pos, Math::Scale(right, 0.25f)), Math::Scale(fwd, 0.9f)), c);
                    } else if (light->lightType == Gameplay::LightType::Point) {
                        AppendCircle(lines, pos, {1,0,0}, {0,1,0}, 0.28f, 16, c);
                        AppendCircle(lines, pos, {1,0,0}, {0,0,1}, 0.28f, 16, c);
                        AppendCircle(lines, pos, {0,1,0}, {0,0,1}, 0.28f, 16, c);
                    } else if (light->lightType == Gameplay::LightType::Spot) {
                        const float coneLen = (std::min)(light->range, 3.0f);
                        const float coneR = coneLen * std::tan(Math::ToRadians((std::clamp)(light->spotOuterAngle, 5.0f, 80.0f)));
                        const Vec3 endCenter = Math::Add(pos, Math::Scale(fwd, coneLen));
                        AppendCircle(lines, endCenter, right, up, coneR, 18, c);
                        for (int k = 0; k < 4; ++k) {
                            const float ang = k * Math::kPi * 0.5f;
                            const Vec3 rim = Math::Add(endCenter, Math::Add(Math::Scale(right, std::cos(ang) * coneR), Math::Scale(up, std::sin(ang) * coneR)));
                            AppendLine(lines, pos, rim, c);
                        }
                    } else {
                        const float hw = light->rectSize.x * 0.5f, hh = light->rectSize.y * 0.5f;
                        const Vec3 tl = Math::Add(pos, Math::Add(Math::Scale(right, -hw), Math::Scale(up, hh)));
                        const Vec3 tr = Math::Add(pos, Math::Add(Math::Scale(right,  hw), Math::Scale(up, hh)));
                        const Vec3 br = Math::Add(pos, Math::Add(Math::Scale(right,  hw), Math::Scale(up, -hh)));
                        const Vec3 bl = Math::Add(pos, Math::Add(Math::Scale(right, -hw), Math::Scale(up, -hh)));
                        AppendLine(lines, tl, tr, c); AppendLine(lines, tr, br, c);
                        AppendLine(lines, br, bl, c); AppendLine(lines, bl, tl, c);
                        AppendLine(lines, pos, Math::Add(pos, Math::Scale(fwd, 0.8f)), c);
                    }
                }
            }

            if (options.showCameraFrustums && (isSelected || entity.FindComponent(Gameplay::ComponentType::Camera))) {
                if (const auto* cam = entity.FindComponent(Gameplay::ComponentType::Camera)) {
                    const float c[4] = {0.42f, 0.85f, 0.95f, 1.0f};
                    const Vec3 fwd = Math::Normalize(world.TransformDirection({0, 0, 1}), {0, 0, 1});
                    const Vec3 right = Math::Normalize(world.TransformDirection({1, 0, 0}), {1, 0, 0});
                    const Vec3 up = Math::Normalize(world.TransformDirection({0, 1, 0}), {0, 1, 0});
                    const float d = 1.4f;
                    const float hh = d * std::tan(Math::ToRadians(cam->fieldOfView * 0.5f));
                    const float hw = hh * 1.4f;
                    const Vec3 fc = Math::Add(pos, Math::Scale(fwd, d));
                    const Vec3 tl = Math::Add(fc, Math::Add(Math::Scale(right, -hw), Math::Scale(up, hh)));
                    const Vec3 tr = Math::Add(fc, Math::Add(Math::Scale(right,  hw), Math::Scale(up, hh)));
                    const Vec3 br = Math::Add(fc, Math::Add(Math::Scale(right,  hw), Math::Scale(up, -hh)));
                    const Vec3 bl = Math::Add(fc, Math::Add(Math::Scale(right, -hw), Math::Scale(up, -hh)));
                    AppendLine(lines, pos, tl, c); AppendLine(lines, pos, tr, c);
                    AppendLine(lines, pos, br, c); AppendLine(lines, pos, bl, c);
                    AppendLine(lines, tl, tr, c); AppendLine(lines, tr, br, c);
                    AppendLine(lines, br, bl, c); AppendLine(lines, bl, tl, c);
                }
            }

            if (options.showColliders && isSelected) {
                constexpr float colColor[4] = {0.25f, 0.90f, 0.48f, 1.0f};
                if (const auto* box = entity.FindComponent(Gameplay::ComponentType::BoxCollider)) {
                    AppendWireBox(lines, world, box->offset, {box->size.x * 0.5f, box->size.y * 0.5f, box->size.z * 0.5f}, colColor);
                }
                if (const auto* sphere = entity.FindComponent(Gameplay::ComponentType::SphereCollider)) {
                    const float maxScale = (std::max)(std::abs(entity.transform.scale.x), (std::max)(std::abs(entity.transform.scale.y), std::abs(entity.transform.scale.z)));
                    const float r = 0.5f * (std::max)(sphere->size.x, (std::max)(sphere->size.y, sphere->size.z)) * maxScale;
                    const Vec3 center = Math::Add(pos, sphere->offset);
                    AppendCircle(lines, center, {1,0,0}, {0,1,0}, r, 24, colColor);
                    AppendCircle(lines, center, {1,0,0}, {0,0,1}, r, 24, colColor);
                    AppendCircle(lines, center, {0,1,0}, {0,0,1}, r, 24, colColor);
                }
            }
        }

        if (cameraPreviewEntity == 0) {
            if (const auto* selected = scene->Find(selectedEntity)) {
                Vec3 origin{};
                Vec3 axes[3]{};
                float gScale = 1.0f;
                ComputeGizmoBasis(*selected, origin, axes, gScale);
                constexpr float axisColors[3][4] = {
                    {0.95f, 0.22f, 0.18f, 1.0f},
                    {0.22f, 0.92f, 0.36f, 1.0f},
                    {0.22f, 0.54f, 1.00f, 1.0f}
                };
                constexpr float hiColor[4] = {1.0f, 0.88f, 0.25f, 1.0f};
                const int highlight = draggingGizmo ? activeHandle : hoveredHandle;

                if (gizmoMode == GizmoMode::Translate) {
                    for (int a = 0; a < 3; ++a) {
                        const float* c = (highlight == a) ? hiColor : axisColors[a];
                        const Vec3 tip = Math::Add(origin, Math::Scale(axes[a], 1.25f * gScale));
                        AppendLine(gizmos, origin, tip, c);
                        for (int s = 0; s < 3; ++s) {
                            if (s == a) continue;
                            for (float sign : {-1.0f, 1.0f}) {
                                const Vec3 wing = Math::Add(Math::Sub(tip, Math::Scale(axes[a], 0.20f * gScale)), Math::Scale(axes[s], 0.08f * gScale * sign));
                                AppendLine(gizmos, tip, wing, c);
                            }
                        }
                    }
                    const int pairs[3][2] = {{0,1},{0,2},{1,2}};
                    for (int p = 0; p < 3; ++p) {
                        const float* c = (highlight == 3 + p) ? hiColor : axisColors[3 - pairs[p][0] - pairs[p][1]];
                        const Vec3 u = Math::Scale(axes[pairs[p][0]], 0.24f * gScale);
                        const Vec3 v = Math::Scale(axes[pairs[p][1]], 0.24f * gScale);
                        const Vec3 p00 = Math::Add(origin, Math::Add(u, v));
                        const Vec3 p10 = Math::Add(p00, Math::Scale(axes[pairs[p][0]], 0.18f * gScale));
                        const Vec3 p11 = Math::Add(p10, Math::Scale(axes[pairs[p][1]], 0.18f * gScale));
                        const Vec3 p01 = Math::Add(p00, Math::Scale(axes[pairs[p][1]], 0.18f * gScale));
                        AppendLine(gizmos, p00, p10, c);
                        AppendLine(gizmos, p10, p11, c);
                        AppendLine(gizmos, p11, p01, c);
                        AppendLine(gizmos, p01, p00, c);
                    }
                } else if (gizmoMode == GizmoMode::Rotate) {
                    for (int a = 0; a < 3; ++a) {
                        const float* c = (highlight == a) ? hiColor : axisColors[a];
                        AppendCircle(gizmos, origin, axes[(a + 1) % 3], axes[(a + 2) % 3], 1.05f * gScale, 32, c);
                    }
                } else if (gizmoMode == GizmoMode::Scale) {
                    for (int a = 0; a < 3; ++a) {
                        const float* c = (highlight == a) ? hiColor : axisColors[a];
                        const Vec3 tip = Math::Add(origin, Math::Scale(axes[a], 1.15f * gScale));
                        AppendLine(gizmos, origin, tip, c);
                        AppendWireBox(gizmos, Math::Mat4::Identity(), tip, {0.06f * gScale, 0.06f * gScale, 0.06f * gScale}, c);
                    }
                    const float* centerCol = (highlight == 3) ? hiColor : axisColors[1];
                    constexpr float whiteCol[4] = {0.92f, 0.95f, 0.94f, 1.0f};
                    AppendWireBox(gizmos, Math::Mat4::Identity(), origin, {0.09f * gScale, 0.09f * gScale, 0.09f * gScale},
                        (highlight == 3) ? centerCol : whiteCol);
                }
            }
        }
    }

    void PollCompletedTimerQueries() {
        if (!diagnostics.gpuTimingSupported) return;
        const std::size_t readSlot = static_cast<std::size_t>((frameIndex + 1) % kQueryFrames);
        auto& q = timerQueries[readSlot];
        if (!q.issued) return;

        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj{};
        if (context->GetData(q.disjoint, &dj, sizeof(dj), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) return;
        q.issued = false;
        if (dj.Disjoint || dj.Frequency == 0) return;

        UINT64 t0 = 0, tShad = 0, tAo = 0, tScene = 0, tBloom = 0, tPost = 0;
        if (context->GetData(q.frameStart, &t0, sizeof(t0), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
            context->GetData(q.shadowEnd, &tShad, sizeof(tShad), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
            context->GetData(q.aoEnd, &tAo, sizeof(tAo), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
            context->GetData(q.sceneEnd, &tScene, sizeof(tScene), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
            context->GetData(q.bloomEnd, &tBloom, sizeof(tBloom), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
            context->GetData(q.postEnd, &tPost, sizeof(tPost), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) {
            return;
        }
        const double toMs = 1000.0 / static_cast<double>(dj.Frequency);
        diagnostics.shadowPassMs = static_cast<float>((tShad >= t0 ? tShad - t0 : 0) * toMs);
        diagnostics.aoPassMs = static_cast<float>((tAo >= tShad ? tAo - tShad : 0) * toMs);
        diagnostics.bloomPassMs = static_cast<float>((tBloom >= tScene ? tBloom - tScene : 0) * toMs);
        diagnostics.postPassMs = static_cast<float>((tPost >= tBloom ? tPost - tBloom : 0) * toMs);
        diagnostics.gpuFrameMs = static_cast<float>((tPost >= t0 ? tPost - t0 : 0) * toMs);
        stats.gpuFrameMs = diagnostics.gpuFrameMs;
    }

    void Draw() {
        if (!context || !backBufferRTV || !hdrTarget.rtv || !depthView) return;
        const auto cpuStart = std::chrono::steady_clock::now();

        ValidateRenderSettings(options.shadows, options.ao, options.post, options.renderer);
        if (std::abs(options.renderer.renderScale - currentRenderScale) > 0.01f ||
            options.ao.halfResolution != currentAoHalfRes ||
            std::abs(options.post.bloomScale - currentBloomScale) > 0.01f) {
            context->OMSetRenderTargets(0, nullptr, nullptr);
            ReleaseSizeTargets();
            if (!CreateTargets()) return;
        }
        EnsureShadowTargets();
        PollCompletedTimerQueries();

        const std::size_t qSlot = static_cast<std::size_t>(frameIndex % kQueryFrames);
        auto& activeQ = timerQueries[qSlot];
        if (diagnostics.gpuTimingSupported) {
            context->Begin(activeQ.disjoint);
            context->End(activeQ.frameStart);
        }

        XMMATRIX view{}, proj{};
        XMFLOAT3 camPos{};
        float fov = 50.0f, camNear = 0.08f, camFar = 350.0f;
        ComputeCameraMatrices(view, proj, camPos, fov, camNear, camFar);
        const XMMATRIX vp = view * proj;
        const XMMATRIX invVP = XMMatrixInverse(nullptr, vp);
        const XMMATRIX invProj = XMMatrixInverse(nullptr, proj);
        XMStoreFloat4x4(&lastView, view);
        XMStoreFloat4x4(&lastProjection, proj);
        XMStoreFloat4x4(&lastInvViewProj, invVP);

        // Gather lights
        FrameConstants frame{};
        XMStoreFloat4x4(&frame.viewProjection, XMMatrixTranspose(vp));
        XMStoreFloat4x4(&frame.invViewProjection, XMMatrixTranspose(invVP));
        XMStoreFloat4x4(&frame.viewMatrix, XMMatrixTranspose(view));
        frame.cameraPosition = {camPos.x, camPos.y, camPos.z,
            std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime).count()};

        const Vec3 fogCol = scene ? scene->fog.color : Vec3{0.12f, 0.18f, 0.20f};
        frame.fogColor = {fogCol.x, fogCol.y, fogCol.z, scene ? scene->fog.density : 0.012f};

        Vec3 sunDir{0.55f, 0.72f, 0.42f};
        int lightCount = 0;
        bool hasPrimaryDirLight = false;

        struct LocalShadowSource {
            int lightSlot = 0;
            Gameplay::LightType type = Gameplay::LightType::Point;
            Vec3 pos{};
            Vec3 fwd{};
            float outerDeg = 45.0f;
            float range = 15.0f;
            Vec2 rectSize{1.0f, 1.0f};
            int baseSlice = 0;
        };
        std::vector<LocalShadowSource> localShadowSources;
        int nextLocalShadowSlice = 0;

        if (scene) {
            for (const auto& entity : scene->entities) {
                if (!scene->IsEffectivelyVisible(entity.id) || lightCount >= kMaxLights) continue;
                const auto* light = entity.FindComponent(Gameplay::ComponentType::Light);
                if (!light || !light->enabled) continue;

                const Math::Mat4 world = scene->ComputeWorldMatrix(entity.id);
                const Vec3 pos{world.m[3][0], world.m[3][1], world.m[3][2]};
                const Vec3 fwd = Math::Normalize(world.TransformDirection({0, 0, 1}), {0.0f, -1.0f, 0.0f});

                const int mySlot = lightCount++;
                GpuLight& gl = frame.lights[mySlot];
                gl.positionType = {pos.x, pos.y, pos.z, static_cast<float>(light->lightType)};
                gl.directionRange = {fwd.x, fwd.y, fwd.z, (std::max)(0.1f, light->range)};
                gl.colorIntensity = {light->color.x, light->color.y, light->color.z, (std::max)(0.0f, light->intensity)};
                const float cosIn = std::cos(Math::ToRadians((std::clamp)(light->spotInnerAngle, 1.0f, 89.0f)));
                const float cosOut = std::cos(Math::ToRadians((std::clamp)(light->spotOuterAngle, light->spotInnerAngle + 0.5f, 89.5f)));
                gl.spotParams = {cosIn, cosOut, light->rectSize.x, light->rectSize.y};
                gl.shadowMeta = {-1.0f, static_cast<float>(mySlot), 0.0f, 0.0f};

                if (light->lightType == Gameplay::LightType::Directional && light->castShadows) {
                    if (!hasPrimaryDirLight) {
                        sunDir = Math::Scale(fwd, -1.0f);
                        hasPrimaryDirLight = true;
                        gl.shadowMeta.z = 1.0f; // This light uses the higher-resolution CSM array.
                    } else if (options.shadows.enabled && options.shadows.localShadowsEnabled) {
                        if (nextLocalShadowSlice < currentLocalShadowSlices) {
                            gl.shadowMeta.x = static_cast<float>(nextLocalShadowSlice);
                            localShadowSources.push_back({mySlot, light->lightType, pos, fwd, light->spotOuterAngle,
                                (std::max)(1.0f, light->range), light->rectSize, nextLocalShadowSlice});
                            ++nextLocalShadowSlice;
                        }
                    }
                } else if (light->lightType != Gameplay::LightType::Directional && light->castShadows &&
                           options.shadows.enabled && options.shadows.localShadowsEnabled) {
                    const int faceCount = light->lightType == Gameplay::LightType::Point ? 6 : 1;
                    if (nextLocalShadowSlice + faceCount <= currentLocalShadowSlices) {
                        gl.shadowMeta.x = static_cast<float>(nextLocalShadowSlice);
                        localShadowSources.push_back({mySlot, light->lightType, pos, fwd, light->spotOuterAngle,
                            (std::max)(1.0f, light->range), light->rectSize, nextLocalShadowSlice});
                        nextLocalShadowSlice += faceCount;
                    }
                }
            }
        }
        if (lightCount == 0) {
            GpuLight& gl = frame.lights[lightCount++];
            gl.positionType = {0, 10, 0, 0.0f};
            gl.directionRange = {-0.45f, -0.78f, -0.43f, 100.0f};
            gl.colorIntensity = {0.75f, 0.80f, 0.85f, 0.65f};
            gl.shadowMeta = {-1.0f, 0.0f, 0.0f, 0.0f};
        }

        // Compute CSM splits & texel-snapped cascade matrices
        const bool useDirShadows = hasPrimaryDirLight && options.shadows.enabled &&
            options.shadowQuality != ShadowQuality::Off && shadowCascades.srv != nullptr && currentCascades > 0;
        const int activeCascades = useDirShadows ? (std::min)(currentCascades, static_cast<int>(shadowCascades.slices)) : 0;

        float cascadeSplitDists[4]{20.0f, 45.0f, 75.0f, 100.0f};
        lastCascadeVPs.clear();
        if (useDirShadows) {
            const float nearClip = camNear;
            const float farClip = (std::max)(nearClip + 5.0f, (std::min)(camFar, options.shadows.shadowDistance));
            const float lam = options.shadows.cascadeLambda;
            for (int c = 0; c < activeCascades; ++c) {
                const float p = static_cast<float>(c + 1) / static_cast<float>(activeCascades);
                const float logSplit = nearClip * std::pow(farClip / nearClip, p);
                const float linSplit = nearClip + (farClip - nearClip) * p;
                cascadeSplitDists[c] = lam * logSplit + (1.0f - lam) * linSplit;
            }
            for (int c = activeCascades; c < 4; ++c) {
                cascadeSplitDists[c] = cascadeSplitDists[activeCascades - 1];
            }

            const float aspect = static_cast<float>(width) / static_cast<float>((std::max)(1, height));
            const XMVECTOR sDir = XMVector3Normalize(ToXMV(sunDir, 0.0f));
            const XMVECTOR sUp = std::abs(sunDir.y) > 0.95f ? XMVectorSet(0, 0, 1, 0) : XMVectorSet(0, 1, 0, 0);
            const XMMATRIX invCamView = XMMatrixInverse(nullptr, view);

            for (int c = 0; c < activeCascades; ++c) {
                const float sliceNear = (c == 0) ? nearClip : cascadeSplitDists[c - 1];
                const float sliceFar = cascadeSplitDists[c];
                XMMATRIX sliceProj{};
                if (options.renderer.projectionMode == CameraProjectionMode::Orthographic) {
                    const float h = options.renderer.orthoSize;
                    sliceProj = XMMatrixOrthographicLH(h * aspect, h, sliceNear, sliceFar);
                } else {
                    sliceProj = XMMatrixPerspectiveFovLH(XMConvertToRadians(fov), aspect, sliceNear, sliceFar);
                }
                const XMMATRIX invSliceVP = XMMatrixInverse(nullptr, view * sliceProj);
                XMVECTOR corners[8]{};
                XMVECTOR center = XMVectorZero();
                int idx = 0;
                for (int z = 0; z <= 1; ++z) {
                    const float ndcZ = z == 0 ? 0.0f : 1.0f;
                    for (int y = 0; y <= 1; ++y) {
                        const float ndcY = y == 0 ? -1.0f : 1.0f;
                        for (int x = 0; x <= 1; ++x) {
                            const float ndcX = x == 0 ? -1.0f : 1.0f;
                            corners[idx] = XMVector3TransformCoord(XMVectorSet(ndcX, ndcY, ndcZ, 1.0f), invSliceVP);
                            center = XMVectorAdd(center, corners[idx]);
                            ++idx;
                        }
                    }
                }
                (void)invCamView;
                center = XMVectorScale(center, 1.0f / 8.0f);
                float radius = 0.0f;
                for (int k = 0; k < 8; ++k) {
                    const float d = XMVectorGetX(XMVector3Length(XMVectorSubtract(corners[k], center)));
                    radius = (std::max)(radius, d);
                }
                radius = std::ceil(radius * 16.0f) / 16.0f;

                const XMMATRIX lightView = XMMatrixLookAtLH(
                    XMVectorAdd(center, XMVectorScale(sDir, radius + 75.0f)),
                    center, sUp);
                XMMATRIX lightProj = XMMatrixOrthographicOffCenterLH(-radius, radius, -radius, radius, 1.0f, radius * 2.0f + 150.0f);

                // Texel snapping in light space
                XMMATRIX svp = lightView * lightProj;
                XMVECTOR originLs = XMVector3TransformCoord(XMVectorZero(), svp);
                originLs = XMVectorScale(originLs, static_cast<float>(shadowCascades.resolution) * 0.5f);
                XMFLOAT2 origXY{};
                XMStoreFloat2(&origXY, originLs);
                const float roundX = std::round(origXY.x) - origXY.x;
                const float roundY = std::round(origXY.y) - origXY.y;
                const float ndcOffsetX = (roundX * 2.0f) / static_cast<float>(shadowCascades.resolution);
                const float ndcOffsetY = (roundY * 2.0f) / static_cast<float>(shadowCascades.resolution);
                const XMMATRIX snapOffset = XMMatrixTranslation(ndcOffsetX, ndcOffsetY, 0.0f);
                svp = svp * snapOffset;

                lastCascadeVPs.push_back(svp);
                XMStoreFloat4x4(&frame.cascadeViewProjection[c], XMMatrixTranspose(svp));
            }
        }
        frame.cascadeSplits = {cascadeSplitDists[0], cascadeSplitDists[1], cascadeSplitDists[2], cascadeSplitDists[3]};
        frame.shadowConfig = {
            shadowCascades.resolution > 0 ? (1.0f / static_cast<float>(shadowCascades.resolution)) : 0.0f,
            options.shadows.normalBias,
            options.shadows.pcfRadius,
            static_cast<float>((std::max)(1, activeCascades))
        };
        frame.shadowBiasConfig = {
            options.shadows.depthBias,
            options.shadows.slopeBias,
            localShadows.resolution > 0 ? (1.0f / static_cast<float>(localShadows.resolution)) : 0.0f,
            static_cast<float>(nextLocalShadowSlice)
        };

        lastLocalShadowVPs.clear();
        lastLocalShadowVPs.reserve(static_cast<std::size_t>(nextLocalShadowSlice));
        const float directionalFar = (std::max)(camNear + 5.0f, (std::min)(camFar, options.shadows.shadowDistance));
        const float directionalAspect = static_cast<float>(width) / static_cast<float>((std::max)(1, height));
        XMMATRIX directionalCameraProj{};
        if (options.renderer.projectionMode == CameraProjectionMode::Orthographic) {
            const float h = options.renderer.orthoSize;
            directionalCameraProj = XMMatrixOrthographicLH(h * directionalAspect, h, camNear, directionalFar);
        } else {
            directionalCameraProj = XMMatrixPerspectiveFovLH(XMConvertToRadians(fov), directionalAspect, camNear, directionalFar);
        }
        const XMMATRIX invDirectionalCameraVP = XMMatrixInverse(nullptr, view * directionalCameraProj);
        XMVECTOR directionalCorners[8]{};
        XMVECTOR directionalCenter = XMVectorZero();
        int directionalCornerIndex = 0;
        for (int z = 0; z <= 1; ++z) {
            const float ndcZ = z == 0 ? 0.0f : 1.0f;
            for (int y = 0; y <= 1; ++y) {
                const float ndcY = y == 0 ? -1.0f : 1.0f;
                for (int x = 0; x <= 1; ++x) {
                    const float ndcX = x == 0 ? -1.0f : 1.0f;
                    directionalCorners[directionalCornerIndex] = XMVector3TransformCoord(
                        XMVectorSet(ndcX, ndcY, ndcZ, 1.0f), invDirectionalCameraVP);
                    directionalCenter = XMVectorAdd(directionalCenter, directionalCorners[directionalCornerIndex]);
                    ++directionalCornerIndex;
                }
            }
        }
        directionalCenter = XMVectorScale(directionalCenter, 1.0f / 8.0f);
        float directionalRadius = 0.0f;
        for (const XMVECTOR corner : directionalCorners) {
            directionalRadius = (std::max)(directionalRadius,
                XMVectorGetX(XMVector3Length(XMVectorSubtract(corner, directionalCenter))));
        }
        directionalRadius = (std::max)(1.0f, std::ceil(directionalRadius * 16.0f) / 16.0f);
        constexpr Vec3 pointFaceDirections[6] = {
            { 1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f},
            { 0.0f, 1.0f, 0.0f}, { 0.0f,-1.0f, 0.0f},
            { 0.0f, 0.0f, 1.0f}, { 0.0f, 0.0f,-1.0f}
        };
        constexpr Vec3 pointFaceUps[6] = {
            {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
            {0.0f, 0.0f,-1.0f}, {0.0f, 0.0f, 1.0f},
            {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}
        };
        for (const auto& src : localShadowSources) {
            const XMVECTOR eye = ToXMV(src.pos, 1.0f);
            if (src.type == Gameplay::LightType::Point) {
                const XMMATRIX projection = XMMatrixPerspectiveFovLH(XM_PIDIV2, 1.0f, 0.05f, src.range);
                for (int face = 0; face < 6; ++face) {
                    const XMVECTOR dir = ToXMV(pointFaceDirections[face], 0.0f);
                    const XMVECTOR up = ToXMV(pointFaceUps[face], 0.0f);
                    const XMMATRIX viewToFace = XMMatrixLookAtLH(eye, XMVectorAdd(eye, dir), up);
                    const XMMATRIX shadowVP = viewToFace * projection;
                    lastLocalShadowVPs.push_back(shadowVP);
                    XMStoreFloat4x4(&frame.localShadowVP[src.baseSlice + face], XMMatrixTranspose(shadowVP));
                }
            } else if (src.type == Gameplay::LightType::Directional) {
                const XMVECTOR toLight = XMVector3Normalize(ToXMV(Math::Scale(src.fwd, -1.0f), 0.0f));
                const XMVECTOR up = std::abs(src.fwd.y) > 0.95f
                    ? XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f)
                    : XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
                const XMVECTOR eye = XMVectorAdd(directionalCenter,
                    XMVectorScale(toLight, directionalRadius + 75.0f));
                const XMMATRIX viewToLight = XMMatrixLookAtLH(eye, directionalCenter, up);
                const XMMATRIX projection = XMMatrixOrthographicOffCenterLH(
                    -directionalRadius, directionalRadius, -directionalRadius, directionalRadius,
                    1.0f, directionalRadius * 2.0f + 150.0f);
                const XMMATRIX shadowVP = viewToLight * projection;
                lastLocalShadowVPs.push_back(shadowVP);
                XMStoreFloat4x4(&frame.localShadowVP[src.baseSlice], XMMatrixTranspose(shadowVP));
            } else {
                const XMVECTOR dir = XMVector3Normalize(ToXMV(src.fwd, 0.0f));
                const Vec3 upVec = std::abs(src.fwd.y) > 0.95f ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};
                const XMMATRIX viewToLight = XMMatrixLookAtLH(eye, XMVectorAdd(eye, dir), ToXMV(upVec, 0.0f));
                const float fovDeg = src.type == Gameplay::LightType::Spot
                    ? (std::clamp)(src.outerDeg * 2.0f, 10.0f, 165.0f)
                    : (std::clamp)(80.0f + 2.0f * std::atan2((std::max)(src.rectSize.x, src.rectSize.y) * 0.5f, src.range) * (180.0f / XM_PI), 80.0f, 130.0f);
                const XMMATRIX projection = XMMatrixPerspectiveFovLH(XMConvertToRadians(fovDeg), 1.0f, 0.05f, src.range);
                const XMMATRIX shadowVP = viewToLight * projection;
                lastLocalShadowVPs.push_back(shadowVP);
                XMStoreFloat4x4(&frame.localShadowVP[src.baseSlice], XMMatrixTranspose(shadowVP));
            }
        }

        const auto viewMode = options.renderer.viewMode;
        const bool isAoDebug = (viewMode == ViewportViewMode::AoOnly || viewMode == ViewportViewMode::AoRaw ||
                                viewMode == ViewportViewMode::AoBlurred || viewMode == ViewportViewMode::AoComposite);
        const bool isWireframe = (viewMode == ViewportViewMode::Wireframe);
        const bool runAoPass = (options.ao.enabled || isAoDebug) && viewMode != ViewportViewMode::Unlit && viewMode != ViewportViewMode::MaterialPreview;

        frame.environment = {
            (scene && scene->fog.enabled) ? 1.0f : 0.0f,
            (!scene || scene->skyEnabled) ? 1.0f : 0.0f,
            useDirShadows ? 1.0f : 0.0f,
            static_cast<float>(lightCount)
        };
        frame.sunDirection = {sunDir.x, sunDir.y, sunDir.z, static_cast<float>(static_cast<int>(viewMode))};
        frame.aoConfig = {
            runAoPass ? 1.0f : 0.0f,
            options.ao.intensity,
            1.0f / static_cast<float>((std::max)(1, renderWidth)),
            1.0f / static_cast<float>((std::max)(1, renderHeight))
        };
        context->UpdateSubresource(frameConstantBuffer, 0, nullptr, &frame, 0, 0);

        // Collect draw batches
        const FrustumPlanes frustum = ExtractFrustumPlanes(vp);
        struct DrawItem {
            EntityId id;
            const GpuMesh* mesh;
            Math::Mat4 world;
            Bounds3 worldBounds;
            Vec3 inlineColor;
            const MaterialData* material;
            std::string materialPath;
            bool selected;
            bool hasCustomMesh;
            float distSq;
        };
        std::vector<DrawItem> allOpaque;
        std::vector<DrawItem> opaqueItems;
        std::vector<DrawItem> transparentItems;
        std::uint32_t culled = 0;
        std::uint32_t triCount = 0;
        std::uint32_t draws = 0;

        if (scene) {
            opaqueItems.reserve(scene->entities.size());
            allOpaque.reserve(scene->entities.size());
            for (const auto& entity : scene->entities) {
                if (!scene->IsEffectivelyVisible(entity.id)) continue;
                const auto* meshComp = entity.FindComponent(Gameplay::ComponentType::StaticMesh);
                if (!meshComp) continue;
                const GpuMesh* gpuMesh = resources.GetMeshAsset(meshComp->meshAsset, meshComp->primitive);
                if (!gpuMesh || !gpuMesh->vertexBuffer || !gpuMesh->indexBuffer || gpuMesh->indexCount == 0) continue;
                const Math::Mat4 world = scene->ComputeWorldMatrix(entity.id);
                const Bounds3 worldBounds = Math::TransformBounds(gpuMesh->bounds, world);
                const MaterialData* mat = !meshComp->materialAsset.empty() ? resources.GetMaterial(meshComp->materialAsset) : nullptr;
                const Vec3 wPos{world.m[3][0], world.m[3][1], world.m[3][2]};
                const float dSq = Math::LengthSq(Math::Sub(wPos, Vec3{camPos.x, camPos.y, camPos.z}));
                DrawItem item{entity.id, gpuMesh, world, worldBounds, meshComp->color, mat,
                    meshComp->materialAsset,
                    entity.id == selectedEntity, !meshComp->meshAsset.empty(), dSq};
                const bool isTrans = mat && (mat->opacity < 0.999f || mat->baseColor.w < 0.999f);
                if (!isTrans) allOpaque.push_back(item);
                if (!IsBoundsInFrustum(frustum, worldBounds)) {
                    ++culled;
                    continue;
                }
                if (isTrans) transparentItems.push_back(item);
                else opaqueItems.push_back(item);
            }
        }
        std::sort(transparentItems.begin(), transparentItems.end(),
            [](const DrawItem& a, const DrawItem& b) { return a.distSq > b.distSq; });

        UnbindPSResources();

        // 1. Directional CSM & Spot Shadow Passes
        auto renderShadowSlice = [&](ID3D11DepthStencilView* dsv, UINT res, const XMMATRIX& lightVP) {
            D3D11_VIEWPORT svp{0, 0, static_cast<float>(res), static_cast<float>(res), 0.0f, 1.0f};
            context->RSSetViewports(1, &svp);
            context->OMSetRenderTargets(0, nullptr, dsv);
            context->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
            context->IASetInputLayout(meshInputLayout);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->VSSetShader(shadowVS, nullptr, 0);
            context->PSSetShader(nullptr, nullptr, 0);
            context->VSSetConstantBuffers(1, 1, &objectConstantBuffer);
            context->VSSetConstantBuffers(2, 1, &shadowPassConstantBuffer);
            context->RSSetState(shadowRasterizer);
            context->OMSetDepthStencilState(defaultDepthState, 0);
            context->OMSetBlendState(nullptr, nullptr, 0xffffffffu);

            ShadowPassConstants spc{};
            XMStoreFloat4x4(&spc.activeShadowViewProjection, XMMatrixTranspose(lightVP));
            context->UpdateSubresource(shadowPassConstantBuffer, 0, nullptr, &spc, 0, 0);
            const FrustumPlanes sFrustum = ExtractFrustumPlanes(lightVP);

            for (const auto& item : allOpaque) {
                if (!IsBoundsInFrustum(sFrustum, item.worldBounds)) continue;
                ObjectConstants oc{};
                XMStoreFloat4x4(&oc.world, XMMatrixTranspose(ToXM(item.world)));
                context->UpdateSubresource(objectConstantBuffer, 0, nullptr, &oc, 0, 0);
                const UINT stride = sizeof(Vertex), offset = 0;
                context->IASetVertexBuffers(0, 1, &item.mesh->vertexBuffer, &stride, &offset);
                context->IASetIndexBuffer(item.mesh->indexBuffer, DXGI_FORMAT_R32_UINT, 0);
                context->DrawIndexed(item.mesh->indexCount, 0, 0);
                ++draws;
            }
        };

        if (useDirShadows) {
            for (int c = 0; c < activeCascades; ++c) {
                renderShadowSlice(shadowCascades.dsv[c], shadowCascades.resolution, lastCascadeVPs[c]);
            }
        }
        for (std::size_t s = 0; s < lastLocalShadowVPs.size() && s < localShadows.slices; ++s) {
            renderShadowSlice(localShadows.dsv[s], localShadows.resolution, lastLocalShadowVPs[s]);
        }
        if (diagnostics.gpuTimingSupported) context->End(activeQ.shadowEnd);

        // 2. Depth-Normal Prepass + 3. SSAO & Bilateral Blur
        D3D11_VIEWPORT vpRender{0, 0, static_cast<float>(renderWidth), static_cast<float>(renderHeight), 0.0f, 1.0f};
        context->RSSetViewports(1, &vpRender);
        context->OMSetRenderTargets(1, &normalTarget.rtv, depthView);
        const float clearNorm[4] = {0.5f, 0.5f, 1.0f, 1000.0f};
        context->ClearRenderTargetView(normalTarget.rtv, clearNorm);
        context->ClearDepthStencilView(depthView, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

        if (!isWireframe && !opaqueItems.empty()) {
            context->IASetInputLayout(meshInputLayout);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->VSSetShader(prepassVS, nullptr, 0);
            context->PSSetShader(prepassPS, nullptr, 0);
            context->VSSetConstantBuffers(1, 1, &ssaoObjectConstantBuffer);
            context->OMSetDepthStencilState(defaultDepthState, 0);
            context->OMSetBlendState(nullptr, nullptr, 0xffffffffu);

            for (const auto& item : opaqueItems) {
                SsaoObjectConstants soc{};
                const XMMATRIX w = ToXM(item.world);
                XMVECTOR det{};
                const XMMATRIX invW = XMMatrixInverse(&det, w);
                const XMMATRIX wit = std::abs(XMVectorGetX(det)) > 1e-6f ? XMMatrixTranspose(invW) : XMMatrixIdentity();
                XMStoreFloat4x4(&soc.world, XMMatrixTranspose(w));
                XMStoreFloat4x4(&soc.worldInvTranspose, XMMatrixTranspose(wit));
                XMStoreFloat4x4(&soc.viewProjection, XMMatrixTranspose(vp));
                context->UpdateSubresource(ssaoObjectConstantBuffer, 0, nullptr, &soc, 0, 0);
                context->RSSetState((item.material && item.material->twoSided) ? rasterCullNone : rasterCullBack);
                const UINT stride = sizeof(Vertex), offset = 0;
                context->IASetVertexBuffers(0, 1, &item.mesh->vertexBuffer, &stride, &offset);
                context->IASetIndexBuffer(item.mesh->indexBuffer, DXGI_FORMAT_R32_UINT, 0);
                context->DrawIndexed(item.mesh->indexCount, 0, 0);
                ++draws;
            }
        }

        ID3D11ShaderResourceView* finalAoSRV = resources.WhiteTexture();
        if (runAoPass && ssaoRawTarget.rtv && depthSRV && normalTarget.srv && noiseSRV) {
            UnbindPSResources();
            context->OMSetRenderTargets(1, &ssaoRawTarget.rtv, nullptr);
            D3D11_VIEWPORT vpAo{0, 0, static_cast<float>(ssaoRawTarget.width), static_cast<float>(ssaoRawTarget.height), 0.0f, 1.0f};
            context->RSSetViewports(1, &vpAo);

            SsaoFrameConstants sfc{};
            XMStoreFloat4x4(&sfc.viewMatrix, XMMatrixTranspose(view));
            XMStoreFloat4x4(&sfc.projectionMatrix, XMMatrixTranspose(proj));
            XMStoreFloat4x4(&sfc.invProjectionMatrix, XMMatrixTranspose(invProj));
            sfc.ssaoParams = {options.ao.radius, options.ao.bias, options.ao.intensity, static_cast<float>(options.ao.sampleCount)};
            sfc.ssaoRejectParams = {options.ao.depthRejection, options.ao.normalRejection,
                static_cast<float>(ssaoRawTarget.width), static_cast<float>(ssaoRawTarget.height)};
            std::memcpy(sfc.kernelSamples, ssaoKernel, sizeof(ssaoKernel));
            context->UpdateSubresource(ssaoFrameConstantBuffer, 0, nullptr, &sfc, 0, 0);

            context->IASetInputLayout(nullptr);
            context->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->VSSetShader(ssaoVS, nullptr, 0);
            context->PSSetShader(ssaoPS, nullptr, 0);
            context->PSSetConstantBuffers(0, 1, &ssaoFrameConstantBuffer);
            ID3D11SamplerState* ssaoSamps[3] = {pointClampSampler, linearClampSampler, pointWrapSampler};
            context->PSSetSamplers(0, 3, ssaoSamps);
            ID3D11ShaderResourceView* ssaoSrvs[3] = {depthSRV, normalTarget.srv, noiseSRV};
            context->PSSetShaderResources(0, 3, ssaoSrvs);
            context->RSSetState(rasterCullNone);
            context->OMSetDepthStencilState(skyDepthState, 0);
            context->OMSetBlendState(nullptr, nullptr, 0xffffffffu);
            context->Draw(3, 0);
            ++draws;

            finalAoSRV = ssaoRawTarget.srv;
            if (viewMode != ViewportViewMode::AoRaw && options.ao.blurPasses > 0) {
                ID3D11ShaderResourceView* currentIn = ssaoRawTarget.srv;
                for (int pass = 0; pass < options.ao.blurPasses; ++pass) {
                    // Horizontal
                    UnbindPSResources();
                    context->OMSetRenderTargets(1, &ssaoBlurTargets[0].rtv, nullptr);
                    sfc.blurDir = {1.0f / ssaoBlurTargets[0].width, 0.0f, options.ao.depthRejection, options.ao.normalRejection};
                    context->UpdateSubresource(ssaoFrameConstantBuffer, 0, nullptr, &sfc, 0, 0);
                    context->PSSetShader(ssaoBlurPS, nullptr, 0);
                    ID3D11ShaderResourceView* hIn[4] = {depthSRV, normalTarget.srv, noiseSRV, currentIn};
                    context->PSSetShaderResources(0, 4, hIn);
                    context->Draw(3, 0);
                    ++draws;

                    // Vertical
                    UnbindPSResources();
                    context->OMSetRenderTargets(1, &ssaoBlurTargets[1].rtv, nullptr);
                    sfc.blurDir = {0.0f, 1.0f / ssaoBlurTargets[1].height, options.ao.depthRejection, options.ao.normalRejection};
                    context->UpdateSubresource(ssaoFrameConstantBuffer, 0, nullptr, &sfc, 0, 0);
                    ID3D11ShaderResourceView* vIn[4] = {depthSRV, normalTarget.srv, noiseSRV, ssaoBlurTargets[0].srv};
                    context->PSSetShaderResources(0, 4, vIn);
                    context->Draw(3, 0);
                    ++draws;
                    currentIn = ssaoBlurTargets[1].srv;
                }
                finalAoSRV = ssaoBlurTargets[1].srv;
            }
        }
        if (diagnostics.gpuTimingSupported) context->End(activeQ.aoEnd);

        // 4. Main HDR Scene Pass
        UnbindPSResources();
        context->RSSetViewports(1, &vpRender);
        context->OMSetRenderTargets(1, &hdrTarget.rtv, depthView);
        const float clear[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        context->ClearRenderTargetView(hdrTarget.rtv, clear);
        if (isWireframe) {
            context->ClearDepthStencilView(depthView, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
        }

        // Sky
        context->IASetInputLayout(nullptr);
        context->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(skyVS, nullptr, 0);
        context->PSSetShader(skyPS, nullptr, 0);
        context->VSSetConstantBuffers(0, 1, &frameConstantBuffer);
        context->PSSetConstantBuffers(0, 1, &frameConstantBuffer);
        context->RSSetState(rasterCullNone);
        context->OMSetDepthStencilState(skyDepthState, 0);
        context->OMSetBlendState(nullptr, nullptr, 0xffffffffu);
        context->Draw(3, 0);

        // Meshes (Lit, Unlit, Wireframe, Debug)
        context->IASetInputLayout(meshInputLayout);
        context->VSSetShader(meshVS, nullptr, 0);
        context->PSSetShader(meshPS, nullptr, 0);
        context->VSSetConstantBuffers(0, 1, &frameConstantBuffer);
        context->VSSetConstantBuffers(1, 1, &objectConstantBuffer);
        context->PSSetConstantBuffers(0, 1, &frameConstantBuffer);
        context->PSSetConstantBuffers(1, 1, &objectConstantBuffer);
        ID3D11SamplerState* samplers[3] = {linearWrapSampler, pointClampSampler, linearClampSampler};
        context->PSSetSamplers(0, 3, samplers);
        if (useDirShadows && shadowCascades.srv) context->PSSetShaderResources(3, 1, &shadowCascades.srv);
        if (!localShadowSources.empty() && localShadows.srv) context->PSSetShaderResources(4, 1, &localShadows.srv);
        context->PSSetShaderResources(5, 1, &finalAoSRV);

        auto renderBatch = [&](const std::vector<DrawItem>& batch) {
            ID3D11PixelShader* lastBoundPS = nullptr;
            for (const auto& item : batch) {
                ObjectConstants oc{};
                const XMMATRIX w = ToXM(item.world);
                XMVECTOR det{};
                const XMMATRIX invW = XMMatrixInverse(&det, w);
                const XMMATRIX wit = std::abs(XMVectorGetX(det)) > 1e-6f ? XMMatrixTranspose(invW) : XMMatrixIdentity();
                XMStoreFloat4x4(&oc.world, XMMatrixTranspose(w));
                XMStoreFloat4x4(&oc.worldInvTranspose, XMMatrixTranspose(wit));

                ID3D11ShaderResourceView* albedoSRV = resources.WhiteTexture();
                ID3D11ShaderResourceView* normalSRV = resources.FlatNormalTexture();
                ID3D11ShaderResourceView* roughSRV = resources.WhiteTexture();
                ID3D11ShaderResourceView* metallicSRV = resources.WhiteTexture();
                ID3D11ShaderResourceView* matAoSrv = resources.WhiteTexture();
                ID3D11ShaderResourceView* emissiveSRV = resources.WhiteTexture();
                int flags = 0;
                bool graphMaterial = item.material && item.material->useGraph;

                if (item.material && !graphMaterial) {
                    oc.baseColor = {item.material->baseColor.x, item.material->baseColor.y, item.material->baseColor.z, item.material->baseColor.w};
                    oc.materialParams = {item.material->metallic, item.material->roughness, item.material->emissiveIntensity, item.material->opacity};
                    oc.emissiveColor = {item.material->emissiveColor.x, item.material->emissiveColor.y, item.material->emissiveColor.z, 0.0f};
                    if (!item.material->albedoTexture.empty()) {
                        if (auto* tex = resources.GetTexture(item.material->albedoTexture)) { albedoSRV = tex; flags |= 1; }
                    }
                    if (!item.material->normalTexture.empty()) {
                        if (auto* tex = resources.GetTexture(item.material->normalTexture)) { normalSRV = tex; flags |= 2; }
                    }
                    if (!item.material->roughnessTexture.empty()) {
                        if (auto* tex = resources.GetTexture(item.material->roughnessTexture)) { roughSRV = tex; flags |= 4; }
                    }
                    if (!item.material->metallicTexture.empty()) {
                        if (auto* tex = resources.GetTexture(item.material->metallicTexture)) { metallicSRV = tex; flags |= 32; }
                    }
                    if (!item.material->aoTexture.empty()) {
                        if (auto* tex = resources.GetTexture(item.material->aoTexture)) { matAoSrv = tex; flags |= 64; }
                    }
                    if (!item.material->emissiveTexture.empty()) {
                        if (auto* tex = resources.GetTexture(item.material->emissiveTexture)) { emissiveSRV = tex; flags |= 128; }
                    }
                    oc.materialExtra = {item.material->uvTiling.x, item.material->uvTiling.y,
                        item.material->uvOffset.x, item.material->uvOffset.y};
                    oc.materialSurface = {item.material->ambientOcclusion, 0.0f, 0.0f, 0.0f};
                    context->RSSetState(isWireframe ? rasterWireframe : (item.material->twoSided ? rasterCullNone : rasterCullBack));
                } else if (item.material) {
                    // Graph-based material: surface comes from the compiled graph shader.
                    oc.baseColor = {item.material->baseColor.x, item.material->baseColor.y, item.material->baseColor.z, item.material->baseColor.w};
                    oc.materialParams = {item.material->metallic, item.material->roughness, item.material->emissiveIntensity, item.material->opacity};
                    oc.emissiveColor = {item.material->emissiveColor.x, item.material->emissiveColor.y, item.material->emissiveColor.z, 0.0f};
                    context->RSSetState(isWireframe ? rasterWireframe : (item.material->twoSided ? rasterCullNone : rasterCullBack));
                } else {
                    const bool isDefaultWhite = item.inlineColor.x == 1.0f && item.inlineColor.y == 1.0f && item.inlineColor.z == 1.0f;
                    if (item.hasCustomMesh) {
                        oc.baseColor = {item.inlineColor.x, item.inlineColor.y, item.inlineColor.z, 1.0f};
                        flags |= 16;
                    } else {
                        oc.baseColor = isDefaultWhite
                            ? XMFLOAT4{0.34f, 0.40f, 0.38f, 1.0f}
                            : XMFLOAT4{item.inlineColor.x, item.inlineColor.y, item.inlineColor.z, 1.0f};
                    }
                    oc.materialParams = {0.06f, 0.58f, 0.0f, 1.0f};
                    oc.emissiveColor = {0.0f, 0.0f, 0.0f, 0.0f};
                    oc.materialExtra = {1.0f, 1.0f, 0.0f, 0.0f};
                    oc.materialSurface = {1.0f, 0.0f, 0.0f, 0.0f};
                    context->RSSetState(isWireframe ? rasterWireframe : rasterCullBack);
                }
                if (item.selected && !graphMaterial) flags |= 8;
                oc.emissiveColor.w = static_cast<float>(flags);

                if (graphMaterial) {
                    std::string error;
                    ID3D11PixelShader* gps = resources.GetOrCreateMaterialShader(item.materialPath, *item.material, &error);
                    if (gps) {
                        if (gps != lastBoundPS) {
                            context->PSSetShader(gps, nullptr, 0);
                            lastBoundPS = gps;
                        }
                        resources.BindMaterialShader(context, item.materialPath, gps, *item.material);
                        ID3D11ShaderResourceView* nulls[3] = {resources.WhiteTexture(), resources.WhiteTexture(), resources.WhiteTexture()};
                        context->PSSetShaderResources(0, 3, nulls);
                    } else {
                        // Fallback: render with the fixed pipeline using planar properties.
                        graphMaterial = false;
                    }
                }
                if (!graphMaterial) {
                    if (meshPS != lastBoundPS) {
                        context->PSSetShader(meshPS, nullptr, 0);
                        lastBoundPS = meshPS;
                    }
                    ID3D11ShaderResourceView* srvs[3] = {albedoSRV, normalSRV, roughSRV};
                    context->PSSetShaderResources(0, 3, srvs);
                    ID3D11ShaderResourceView* extraSrvs[3] = {metallicSRV, matAoSrv, emissiveSRV};
                    context->PSSetShaderResources(6, 3, extraSrvs);
                }
                context->UpdateSubresource(objectConstantBuffer, 0, nullptr, &oc, 0, 0);

                const UINT stride = sizeof(Vertex), offset = 0;
                context->IASetVertexBuffers(0, 1, &item.mesh->vertexBuffer, &stride, &offset);
                context->IASetIndexBuffer(item.mesh->indexBuffer, DXGI_FORMAT_R32_UINT, 0);
                context->DrawIndexed(item.mesh->indexCount, 0, 0);
                ++draws;
                triCount += item.mesh->indexCount / 3u;
            }
        };

        context->OMSetDepthStencilState(isWireframe ? defaultDepthState : lessEqualNoWriteDepthState, 0);
        context->OMSetBlendState(nullptr, nullptr, 0xffffffffu);
        renderBatch(opaqueItems);

        if (!transparentItems.empty()) {
            context->OMSetDepthStencilState(alphaDepthState, 0);
            context->OMSetBlendState(alphaBlendState, nullptr, 0xffffffffu);
            renderBatch(transparentItems);
            context->OMSetBlendState(nullptr, nullptr, 0xffffffffu);
        }
        if (diagnostics.gpuTimingSupported) context->End(activeQ.sceneEnd);

        // 5. Bloom + Optional Auto-Exposure Luminance Downsample
        const bool isDiagnosticColorView = (viewMode == ViewportViewMode::ShadowMapDebug || viewMode == ViewportViewMode::CascadeIndexDebug ||
            viewMode == ViewportViewMode::DepthDebug || viewMode == ViewportViewMode::BiasDebug ||
            viewMode == ViewportViewMode::AoOnly || viewMode == ViewportViewMode::AoRaw ||
            viewMode == ViewportViewMode::AoBlurred || viewMode == ViewportViewMode::Unlit);
        const bool runBloom = !isDiagnosticColorView && options.post.enabled &&
            (options.post.bloomEnabled || viewMode == ViewportViewMode::PostBloom);

        PostConstants pc{};
        pc.bloomParams = {options.post.bloomThreshold, options.post.bloomSoftKnee, options.post.bloomIntensity, runBloom ? 1.0f : 0.0f};
        pc.exposureParams = {
            (options.post.autoExposure ? adaptedExposure : options.post.exposure) * std::pow(2.0f, options.post.exposureCompensation),
            options.post.contrast, options.post.saturation, options.post.brightness
        };
        pc.gradingParams = {options.post.temperature, options.post.tint, options.post.sharpening, options.post.tonemappingEnabled ? 1.0f : 0.0f};
        pc.colorBalance = {options.post.colorBalance.x, options.post.colorBalance.y, options.post.colorBalance.z,
            (options.post.enabled && !isDiagnosticColorView) ? 1.0f : 0.0f};
        pc.vignetteParams = {options.post.vignetteIntensity, options.post.vignetteRadius, options.post.vignetteSmoothness,
            options.post.vignetteEnabled ? 1.0f : 0.0f};
        pc.vignetteExtra = {options.post.vignetteCenter.x, options.post.vignetteCenter.y, static_cast<float>(static_cast<int>(viewMode)), 0.0f};
        pc.vignetteColor = {options.post.vignetteColor.x, options.post.vignetteColor.y, options.post.vignetteColor.z, 1.0f};

        context->IASetInputLayout(nullptr);
        context->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(postVS, nullptr, 0);
        context->PSSetConstantBuffers(0, 1, &postConstantBuffer);
        ID3D11SamplerState* postSamps[2] = {linearClampSampler, pointClampSampler};
        context->PSSetSamplers(0, 2, postSamps);
        context->RSSetState(rasterCullNone);
        context->OMSetDepthStencilState(skyDepthState, 0);
        context->OMSetBlendState(nullptr, nullptr, 0xffffffffu);

        ID3D11ShaderResourceView* bloomFinalSRV = hdrTarget.srv;
        if (runBloom) {
            UnbindPSResources();
            context->OMSetRenderTargets(1, &bloomMips[0].rtv, nullptr);
            D3D11_VIEWPORT vp0{0, 0, static_cast<float>(bloomMips[0].width), static_cast<float>(bloomMips[0].height), 0.0f, 1.0f};
            context->RSSetViewports(1, &vp0);
            context->PSSetShader(brightPassPS, nullptr, 0);
            context->UpdateSubresource(postConstantBuffer, 0, nullptr, &pc, 0, 0);
            context->PSSetShaderResources(0, 1, &hdrTarget.srv);
            context->Draw(3, 0);
            ++draws;

            for (int m = 1; m < kBloomMips; ++m) {
                UnbindPSResources();
                context->OMSetRenderTargets(1, &bloomMips[m].rtv, nullptr);
                D3D11_VIEWPORT vpM{0, 0, static_cast<float>(bloomMips[m].width), static_cast<float>(bloomMips[m].height), 0.0f, 1.0f};
                context->RSSetViewports(1, &vpM);
                pc.texelParams = {1.0f / bloomMips[m - 1].width, 1.0f / bloomMips[m - 1].height, 0, 0};
                context->UpdateSubresource(postConstantBuffer, 0, nullptr, &pc, 0, 0);
                context->PSSetShader(downsamplePS, nullptr, 0);
                context->PSSetShaderResources(0, 1, &bloomMips[m - 1].srv);
                context->Draw(3, 0);
                ++draws;
            }
            for (int m = kBloomMips - 2; m >= 0; --m) {
                UnbindPSResources();
                context->OMSetRenderTargets(1, &bloomMips[m].rtv, nullptr);
                D3D11_VIEWPORT vpU{0, 0, static_cast<float>(bloomMips[m].width), static_cast<float>(bloomMips[m].height), 0.0f, 1.0f};
                context->RSSetViewports(1, &vpU);
                pc.texelParams = {1.0f / bloomMips[m + 1].width, 1.0f / bloomMips[m + 1].height, 0, 0};
                context->UpdateSubresource(postConstantBuffer, 0, nullptr, &pc, 0, 0);
                context->PSSetShader(upsampleBlurPS, nullptr, 0);
                ID3D11ShaderResourceView* bIn[2] = {bloomMips[m + 1].srv, bloomMips[m].srv};
                context->PSSetShaderResources(0, 2, bIn);
                context->Draw(3, 0);
                ++draws;
            }
            bloomFinalSRV = bloomMips[0].srv;
        }
        if (diagnostics.gpuTimingSupported) context->End(activeQ.bloomEnd);

        // Optional Auto-Exposure smooth adaptation
        if (options.post.enabled && options.post.autoExposure && lumStaging && lumMips[kLumMips - 1].tex) {
            D3D11_MAPPED_SUBRESOURCE lumMap{};
            if (SUCCEEDED(context->Map(lumStaging, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &lumMap))) {
                const float avgLog = *reinterpret_cast<const float*>(lumMap.pData);
                context->Unmap(lumStaging, 0);
                if (std::isfinite(avgLog)) {
                    const float avgLum = (std::max)(0.005f, std::exp2(avgLog));
                    const float targetExp = (std::clamp)(0.18f / avgLum, options.post.minExposure, options.post.maxExposure);
                    const float t = 1.0f - std::exp(-options.post.adaptationSpeed * (std::clamp)(lastDeltaSeconds, 0.001f, 0.1f));
                    adaptedExposure = adaptedExposure + (targetExp - adaptedExposure) * t;
                }
            }
            UnbindPSResources();
            context->OMSetRenderTargets(1, &lumMips[0].rtv, nullptr);
            D3D11_VIEWPORT vpL0{0, 0, static_cast<float>(lumMips[0].width), static_cast<float>(lumMips[0].height), 0, 1};
            context->RSSetViewports(1, &vpL0);
            context->PSSetShader(luminancePS, nullptr, 0);
            context->PSSetShaderResources(0, 1, &hdrTarget.srv);
            context->Draw(3, 0);
            for (int l = 1; l < kLumMips; ++l) {
                UnbindPSResources();
                context->OMSetRenderTargets(1, &lumMips[l].rtv, nullptr);
                D3D11_VIEWPORT vpLi{0, 0, static_cast<float>(lumMips[l].width), static_cast<float>(lumMips[l].height), 0, 1};
                context->RSSetViewports(1, &vpLi);
                pc.texelParams = {1.0f / lumMips[l - 1].width, 1.0f / lumMips[l - 1].height, 0, 0};
                context->UpdateSubresource(postConstantBuffer, 0, nullptr, &pc, 0, 0);
                context->PSSetShader(lumDownsamplePS, nullptr, 0);
                context->PSSetShaderResources(0, 1, &lumMips[l - 1].srv);
                context->Draw(3, 0);
            }
            context->CopyResource(lumStaging, lumMips[kLumMips - 1].tex);
        }

        // 6. Post-Process Composite + Optional Sharpen -> Backbuffer (Single Gamma 1/2.2)
        const bool runSharpen = !isDiagnosticColorView && options.post.enabled && options.post.sharpeningEnabled &&
            options.post.sharpening > 0.001f &&
            viewMode != ViewportViewMode::PostHdr && viewMode != ViewportViewMode::PostBloom &&
            viewMode != ViewportViewMode::PostExposure && viewMode != ViewportViewMode::PostTonemap;

        UnbindPSResources();
        if (runSharpen && postPingTarget.rtv) {
            D3D11_VIEWPORT vpPing{0, 0, static_cast<float>(postPingTarget.width), static_cast<float>(postPingTarget.height), 0, 1};
            context->RSSetViewports(1, &vpPing);
            context->OMSetRenderTargets(1, &postPingTarget.rtv, nullptr);
            pc.vignetteExtra.w = 1.0f; // output linear before SharpenOutputPS applies gamma
            context->UpdateSubresource(postConstantBuffer, 0, nullptr, &pc, 0, 0);
            context->PSSetShader(postCompositePS, nullptr, 0);
            ID3D11ShaderResourceView* compIn[2] = {hdrTarget.srv, bloomFinalSRV};
            context->PSSetShaderResources(0, 2, compIn);
            context->Draw(3, 0);
            ++draws;

            UnbindPSResources();
            D3D11_VIEWPORT vpOut{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
            context->RSSetViewports(1, &vpOut);
            context->OMSetRenderTargets(1, &backBufferRTV, nullptr);
            pc.texelParams = {1.0f / postPingTarget.width, 1.0f / postPingTarget.height, 0, 0};
            context->UpdateSubresource(postConstantBuffer, 0, nullptr, &pc, 0, 0);
            context->PSSetShader(sharpenOutputPS, nullptr, 0);
            context->PSSetShaderResources(0, 1, &postPingTarget.srv);
            context->Draw(3, 0);
            ++draws;
        } else {
            D3D11_VIEWPORT vpOut{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
            context->RSSetViewports(1, &vpOut);
            context->OMSetRenderTargets(1, &backBufferRTV, nullptr);
            pc.vignetteExtra.w = 0.0f; // apply gamma 1/2.2 directly in PostCompositePS
            context->UpdateSubresource(postConstantBuffer, 0, nullptr, &pc, 0, 0);
            context->PSSetShader(postCompositePS, nullptr, 0);
            ID3D11ShaderResourceView* compIn[2] = {hdrTarget.srv, bloomFinalSRV};
            context->PSSetShaderResources(0, 2, compIn);
            context->Draw(3, 0);
            ++draws;
        }
        if (diagnostics.gpuTimingSupported) {
            context->End(activeQ.postEnd);
            context->End(activeQ.disjoint);
            activeQ.issued = true;
        }

        // 7. Editor Overlays & 3D Gizmos on Backbuffer (Never affected by Post-Processing)
        UnbindPSResources();
        const bool canUseDepthForOverlays = (renderWidth == width && renderHeight == height && depthView != nullptr);
        context->OMSetRenderTargets(1, &backBufferRTV, canUseDepthForOverlays ? depthView : nullptr);
        context->IASetInputLayout(lineInputLayout);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        context->VSSetShader(lineVS, nullptr, 0);
        context->PSSetShader(linePS, nullptr, 0);
        context->VSSetConstantBuffers(0, 1, &frameConstantBuffer);
        context->RSSetState(rasterCullNone);
        context->OMSetDepthStencilState(canUseDepthForOverlays ? defaultDepthState : overlayDepthState, 0);

        const UINT lineStride = sizeof(LineVertex), lineOffset = 0;
        if (options.showGrid && gridVertexBuffer && gridVertexCount > 0) {
            context->IASetVertexBuffers(0, 1, &gridVertexBuffer, &lineStride, &lineOffset);
            context->Draw(gridVertexCount, 0);
        }

        std::vector<LineVertex> overlayLines, gizmoLines;
        AppendOverlaysAndGizmos(overlayLines, gizmoLines);
        if (!overlayLines.empty()) {
            UploadDynamicLines(overlayLines);
            if (dynamicLineBuffer) {
                context->IASetVertexBuffers(0, 1, &dynamicLineBuffer, &lineStride, &lineOffset);
                context->Draw(static_cast<UINT>(overlayLines.size()), 0);
            }
        }
        if (showBuiltinGizmo && !gizmoLines.empty()) {
            UploadDynamicLines(gizmoLines);
            if (dynamicLineBuffer) {
                context->OMSetDepthStencilState(overlayDepthState, 0);
                context->IASetVertexBuffers(0, 1, &dynamicLineBuffer, &lineStride, &lineOffset);
                context->Draw(static_cast<UINT>(gizmoLines.size()), 0);
            }
        }
        context->OMSetDepthStencilState(defaultDepthState, 0);

        const auto cpuEnd = std::chrono::steady_clock::now();
        stats.cpuFrameMs = std::chrono::duration<float, std::milli>(cpuEnd - cpuStart).count();
        stats.drawCalls = draws;
        stats.triangles = triCount;
        stats.culledObjects = culled;
        stats.fps = fpsSmoothed;

        diagnostics.viewportWidth = width;
        diagnostics.viewportHeight = height;
        diagnostics.renderWidth = renderWidth;
        diagnostics.renderHeight = renderHeight;
        diagnostics.shadowResolution = useDirShadows ? static_cast<int>(shadowCascades.resolution) : 0;
        diagnostics.activeCascades = activeCascades;
        diagnostics.activeAdditionalShadowLights = static_cast<int>(localShadowSources.size());
        diagnostics.aoScaleLabel = !runAoPass ? "Off" : (options.ao.halfResolution ? "Half-Res" : "Full-Res");
        std::string passes;
        if (options.post.enabled) {
            if (runBloom) passes += "Bloom ";
            if (options.post.autoExposure) passes += "AutoExp ";
            else passes += "Exp ";
            passes += "Grade ";
            if (options.post.tonemappingEnabled) passes += "ACES ";
            if (options.post.vignetteEnabled) passes += "Vignette ";
            if (runSharpen) passes += "Sharpen ";
        } else {
            passes = options.post.tonemappingEnabled ? "TonemapOnly" : "Bypass";
        }
        diagnostics.activePostPasses = passes;
        diagnostics.cachedMeshes = resources.CachedMeshCount();
        diagnostics.cachedMaterials = resources.CachedMaterialCount();
        diagnostics.cachedTextures = resources.CachedTextureCount();
        diagnostics.textureBytes = resources.TextureMemoryBytes();

        ++frameIndex;
        if (swapChain && !embeddedMode) {
            swapChain->Present(options.renderer.vsync ? 1u : 0u, 0);
        }
    }
};

Viewport::Viewport() : impl_(new Impl) {}
Viewport::~Viewport() {
    if (impl_) {
        if (impl_->window && IsWindow(impl_->window)) DestroyWindow(impl_->window);
        impl_->Shutdown();
        delete impl_;
    }
}

bool Viewport::Create(HWND parent) {
    if (!parent || impl_->window) return false;
    WNDCLASSEXW cls{};
    cls.cbSize = sizeof(cls);
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpfnWndProc = WindowProc;
    cls.lpszClassName = kViewportClass;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    if (!RegisterClassExW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    impl_->window = CreateWindowExW(0, kViewportClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
        0, 0, 1, 1, parent, nullptr, cls.hInstance, this);
    if (!impl_->window) return false;
    if (!impl_->device) {
        if (!GetWindowLongPtrW(impl_->window, GWLP_USERDATA)) {
            DestroyWindow(impl_->window);
            impl_->window = nullptr;
            return false;
        }
    }
    SetTimer(impl_->window, 1, 16, nullptr);
    return true;
}

bool Viewport::Reparent(HWND newParent) {
    if (!impl_->window || !newParent) return false;
    SetParent(impl_->window, newParent);
    InvalidateRect(impl_->window, nullptr, FALSE);
    return true;
}

bool Viewport::CreateEmbedded(ID3D11Device* sharedDevice, ID3D11DeviceContext* sharedContext, HWND notifyHost) {
    if (!sharedDevice || !sharedContext || impl_->device) return false;
    return impl_->InitializeEmbedded(sharedDevice, sharedContext, notifyHost);
}

void Viewport::RenderEmbedded(int width, int height) {
    if (!impl_->embeddedMode || !impl_->device || width <= 0 || height <= 0) return;
    if (width != impl_->width || height != impl_->height || !impl_->embeddedSRV) {
        impl_->Resize(width, height);
    }
    impl_->RenderFrame(std::chrono::steady_clock::now(), false);
}

ID3D11ShaderResourceView* Viewport::OutputTexture() const noexcept {
    return impl_->embeddedSRV;
}

void Viewport::GetCameraMatrices(float outView[16], float outProj[16]) const noexcept {
    if (!outView || !outProj) return;
    XMMATRIX view{}, proj{};
    XMFLOAT3 camPos{};
    float fov = 50.0f, nearC = 0.08f, farC = 350.0f;
    impl_->ComputeCameraMatrices(view, proj, camPos, fov, nearC, farC);
    XMFLOAT4X4 v{}, p{};
    XMStoreFloat4x4(&v, view);
    XMStoreFloat4x4(&p, proj);
    std::memcpy(outView, &v, sizeof(float) * 16);
    std::memcpy(outProj, &p, sizeof(float) * 16);
}

void Viewport::StepFreeCamera(float forwardInput, float rightInput, float upInput, float yawDeltaRad, float pitchDeltaRad, float dt) {
    if (impl_->cameraPreviewEntity != 0) return;
    impl_->yaw += yawDeltaRad;
    impl_->pitch = (std::clamp)(impl_->pitch + pitchDeltaRad, -1.48f, 1.48f);

    const float pitchCos = std::cos(impl_->pitch);
    const XMVECTOR forward = XMVectorSet(std::sin(impl_->yaw) * pitchCos, std::sin(impl_->pitch), std::cos(impl_->yaw) * pitchCos, 0.0f);
    const XMVECTOR right = XMVector3Normalize(XMVector3Cross(XMVectorSet(0, 1, 0, 0), forward));
    const XMVECTOR up = XMVectorSet(0, 1, 0, 0);
    XMVECTOR move = XMVectorZero();
    move = XMVectorAdd(move, XMVectorScale(forward, forwardInput));
    move = XMVectorAdd(move, XMVectorScale(right, rightInput));
    move = XMVectorAdd(move, XMVectorScale(up, upInput));
    if (XMVectorGetX(XMVector3LengthSq(move)) > 0.0f && dt > 0.0f) {
        move = XMVector3Normalize(move);
        const float step = (std::max)(0.5f, impl_->options.cameraSpeed) * dt;
        XMStoreFloat3(&impl_->cameraPosition, XMVectorAdd(XMLoadFloat3(&impl_->cameraPosition), XMVectorScale(move, step)));
    }
}

void Viewport::DollyCamera(float wheelSteps) {
    if (impl_->cameraPreviewEntity != 0 || std::abs(wheelSteps) < 1e-4f) return;
    const float pitchCos = std::cos(impl_->pitch);
    const XMVECTOR forward = XMVectorSet(std::sin(impl_->yaw) * pitchCos, std::sin(impl_->pitch), std::cos(impl_->yaw) * pitchCos, 0.0f);
    const float step = wheelSteps * (std::max)(0.4f, impl_->options.cameraSpeed * 0.25f);
    XMStoreFloat3(&impl_->cameraPosition, XMVectorAdd(XMLoadFloat3(&impl_->cameraPosition), XMVectorScale(forward, step)));
}

EntityId Viewport::PickAt(int localX, int localY) {
    if (!impl_->scene) return 0;
    POINT pt{localX, localY};
    Vec3 rayOrigin{}, rayDir{};
    impl_->ScreenRay(pt, rayOrigin, rayDir);

    float closestDist = (std::numeric_limits<float>::max)();
    EntityId hitEntity = 0;
    for (const auto& entity : impl_->scene->entities) {
        if (!impl_->scene->IsEffectivelyVisible(entity.id)) continue;
        const Math::Mat4 world = impl_->scene->ComputeWorldMatrix(entity.id);
        if (const auto* meshComp = entity.FindComponent(Gameplay::ComponentType::StaticMesh)) {
            const GpuMesh* gpuMesh = impl_->resources.GetMeshAsset(meshComp->meshAsset, meshComp->primitive);
            if (gpuMesh && !gpuMesh->cpuMesh.indices.empty()) {
                const Bounds3 worldBounds = Math::TransformBounds(gpuMesh->bounds, world);
                float boundsDist = 0.0f;
                if (Math::IntersectRayBounds(rayOrigin, rayDir, worldBounds, boundsDist)) {
                    if (gpuMesh->cpuMesh.indices.size() <= 150000) {
                        const auto& verts = gpuMesh->cpuMesh.vertices;
                        const auto& inds = gpuMesh->cpuMesh.indices;
                        for (std::size_t i = 0; i < inds.size(); i += 3) {
                            const Vec3 v0 = world.TransformPoint({verts[inds[i]].position[0], verts[inds[i]].position[1], verts[inds[i]].position[2]});
                            const Vec3 v1 = world.TransformPoint({verts[inds[i + 1]].position[0], verts[inds[i + 1]].position[1], verts[inds[i + 1]].position[2]});
                            const Vec3 v2 = world.TransformPoint({verts[inds[i + 2]].position[0], verts[inds[i + 2]].position[1], verts[inds[i + 2]].position[2]});
                            float triDist = 0.0f;
                            if (Math::IntersectRayTriangle(rayOrigin, rayDir, v0, v1, v2, triDist) && triDist < closestDist) {
                                closestDist = triDist;
                                hitEntity = entity.id;
                            }
                        }
                    } else if (boundsDist < closestDist) {
                        closestDist = boundsDist;
                        hitEntity = entity.id;
                    }
                }
            }
        } else if (entity.FindComponent(Gameplay::ComponentType::Light) || entity.FindComponent(Gameplay::ComponentType::Camera)) {
            const Vec3 center = impl_->scene->ComputeWorldLocation(entity.id);
            float sphereDist = 0.0f;
            if (Math::IntersectRaySphere(rayOrigin, rayDir, center, 0.42f, sphereDist) && sphereDist < closestDist) {
                closestDist = sphereDist;
                hitEntity = entity.id;
            }
        }
    }
    impl_->selectedEntity = hitEntity;
    return hitEntity;
}

void Viewport::GetPickRay(int localX, int localY, Vec3& outOrigin, Vec3& outDir) const noexcept {
    POINT pt{localX, localY};
    impl_->ScreenRay(pt, outOrigin, outDir);
}

bool Viewport::PickPlane(int localX, int localY, const Vec3& planePoint, const Vec3& planeNormal,
    Vec3& outHit) const noexcept {
    Vec3 origin{}, dir{};
    GetPickRay(localX, localY, origin, dir);
    return impl_->RayPlaneHit(origin, dir, planePoint, planeNormal, outHit);
}

void Viewport::SetShowBuiltinGizmo(bool show) noexcept {
    impl_->showBuiltinGizmo = show;
}

void Viewport::SetBounds(int x, int y, int width, int height) {
    if (impl_->window) MoveWindow(impl_->window, x, y, (std::max)(1, width), (std::max)(1, height), TRUE);
}

void Viewport::SetScene(Gameplay::Scene* scene, EntityId selectedEntity) {
    impl_->scene = scene;
    impl_->selectedEntity = selectedEntity;
    if (impl_->window) InvalidateRect(impl_->window, nullptr, FALSE);
}

void Viewport::SetProjectRoot(const std::filesystem::path& rootPath) {
    impl_->resources.SetProjectRoot(rootPath);
}

void Viewport::InvalidateAssetCaches() {
    impl_->resources.InvalidateAll();
    if (impl_->window) InvalidateRect(impl_->window, nullptr, FALSE);
}

void Viewport::SetMaterialOverride(const std::string& relativePath, const MaterialData& material) {
    impl_->resources.SetMaterialOverride(relativePath, material);
    if (impl_->window) InvalidateRect(impl_->window, nullptr, FALSE);
}

void Viewport::ClearMaterialOverride(const std::string& relativePath) {
    impl_->resources.ClearMaterialOverride(relativePath);
    if (impl_->window) InvalidateRect(impl_->window, nullptr, FALSE);
}

bool Viewport::CompileMaterialGraph(const std::string& relativePath, const MaterialData& material,
    std::string* error, bool* pending) {
    if (pending) *pending = false;
    const auto* shader = impl_->resources.GetOrCreateMaterialShader(relativePath, material, error, pending);
    return shader != nullptr && (!error || error->empty()) && (!pending || !*pending);
}

void Viewport::SetGizmoMode(GizmoMode mode) {
    impl_->gizmoMode = mode;
    if (impl_->window) InvalidateRect(impl_->window, nullptr, FALSE);
}

GizmoMode Viewport::GetGizmoMode() const noexcept { return impl_->gizmoMode; }

void Viewport::SetGizmoSpace(GizmoSpace space) {
    impl_->gizmoSpace = space;
    if (impl_->window) InvalidateRect(impl_->window, nullptr, FALSE);
}

GizmoSpace Viewport::GetGizmoSpace() const noexcept { return impl_->gizmoSpace; }

void Viewport::SetRenderOptions(const ViewportRenderOptions& options) {
    impl_->options = options;
    ValidateRenderSettings(impl_->options.shadows, impl_->options.ao, impl_->options.post, impl_->options.renderer);
    if (!impl_->options.shadows.enabled) impl_->options.shadowQuality = ShadowQuality::Off;
    else if (impl_->options.shadows.resolution <= 1024) impl_->options.shadowQuality = ShadowQuality::Medium;
    else impl_->options.shadowQuality = ShadowQuality::High;
    if (impl_->window) InvalidateRect(impl_->window, nullptr, FALSE);
}

const ViewportRenderOptions& Viewport::RenderOptions() const noexcept { return impl_->options; }

void Viewport::ApplyPreset(QualityPreset preset) {
    impl_->options.preset = preset;
    ApplyQualityPreset(preset, impl_->options.shadows, impl_->options.ao, impl_->options.post, impl_->options.renderer);
    impl_->options.shadowQuality = impl_->options.shadows.enabled
        ? (impl_->options.shadows.resolution <= 1024 ? ShadowQuality::Medium : ShadowQuality::High)
        : ShadowQuality::Off;
    if (impl_->window) InvalidateRect(impl_->window, nullptr, FALSE);
}

void Viewport::FocusOnEntity(EntityId id) {
    if (!impl_->scene) return;
    const auto* e = impl_->scene->Find(id);
    if (!e) return;
    const Vec3 target = impl_->scene->ComputeWorldLocation(id);
    const float pitchCos = std::cos(impl_->pitch);
    const Vec3 fwd{std::sin(impl_->yaw) * pitchCos, std::sin(impl_->pitch), std::cos(impl_->yaw) * pitchCos};
    const Vec3 pos = Math::Sub(target, Math::Scale(fwd, 5.0f));
    impl_->cameraPosition = {pos.x, pos.y, pos.z};
    if (impl_->window) InvalidateRect(impl_->window, nullptr, FALSE);
}

void Viewport::SetCameraPreviewEntity(EntityId cameraEntityId) {
    impl_->cameraPreviewEntity = cameraEntityId;
    if (impl_->window) InvalidateRect(impl_->window, nullptr, FALSE);
}

EntityId Viewport::CameraPreviewEntity() const noexcept { return impl_->cameraPreviewEntity; }
EntityId Viewport::SelectedEntity() const noexcept { return impl_->selectedEntity; }
ViewportStats Viewport::Stats() const noexcept { return impl_->stats; }
GraphicsDiagnostics Viewport::Diagnostics() const { return impl_->diagnostics; }
HWND Viewport::Handle() const noexcept { return impl_->window; }

LRESULT CALLBACK Viewport::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    Viewport* self = reinterpret_cast<Viewport*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<Viewport*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->HandleMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT Viewport::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    const auto stopFlying = [&]() {
        if (impl_->cursorHidden) {
            ShowCursor(TRUE);
            impl_->cursorHidden = false;
        }
        ClipCursor(nullptr);
        if (impl_->rawMouseEnabled) {
            RAWINPUTDEVICE rawMouse{};
            rawMouse.usUsagePage = 0x01;
            rawMouse.usUsage = 0x02;
            rawMouse.dwFlags = RIDEV_REMOVE;
            rawMouse.hwndTarget = nullptr;
            RegisterRawInputDevices(&rawMouse, 1, sizeof(rawMouse));
            impl_->rawMouseEnabled = false;
        }
        impl_->flying = false;
        if (GetCapture() == window) ReleaseCapture();
    };

    switch (message) {
    case WM_CREATE:
        if (!impl_->Initialize(window)) return -1;
        return 0;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            impl_->Resize(LOWORD(lParam), HIWORD(lParam));
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        BeginPaint(window, &ps);
        impl_->Draw();
        EndPaint(window, &ps);
        return 0;
    }
    case WM_TIMER: {
        const auto now = std::chrono::steady_clock::now();
        impl_->RenderFrame(now, true);
        return 0;
    }
    case WM_RBUTTONDOWN:
        if (!impl_->flying && impl_->cameraPreviewEntity == 0) {
            impl_->flying = true;
            SetFocus(window);
            SetCapture(window);
            impl_->lastNavigationUpdate = std::chrono::steady_clock::now();
            RAWINPUTDEVICE rawMouse{};
            rawMouse.usUsagePage = 0x01;
            rawMouse.usUsage = 0x02;
            rawMouse.dwFlags = 0;
            rawMouse.hwndTarget = window;
            impl_->rawMouseEnabled = RegisterRawInputDevices(&rawMouse, 1, sizeof(rawMouse)) != FALSE;
            RECT client{};
            GetClientRect(window, &client);
            POINT center{(client.right - client.left) / 2, (client.bottom - client.top) / 2};
            POINT topLeft{0, 0}, bottomRight{client.right, client.bottom};
            ClientToScreen(window, &topLeft);
            ClientToScreen(window, &bottomRight);
            RECT clipBounds{topLeft.x, topLeft.y, bottomRight.x, bottomRight.y};
            ClipCursor(&clipBounds);
            if (!impl_->rawMouseEnabled) {
                ClientToScreen(window, &center);
                SetCursorPos(center.x, center.y);
            }
            ShowCursor(FALSE);
            impl_->cursorHidden = true;
        }
        return 0;
    case WM_RBUTTONUP:
        stopFlying();
        return 0;
    case WM_LBUTTONDOWN: {
        SetFocus(window);
        const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (impl_->BeginGizmoDrag(pt, window)) return 0;
        impl_->PickEntityAt(pt, window);
        return 0;
    }
    case WM_LBUTTONUP:
        if (impl_->draggingGizmo) {
            impl_->draggingGizmo = false;
            impl_->activeHandle = -1;
            if (GetCapture() == window) ReleaseCapture();
            PostMessageW(GetParent(window), SceneTransformCommittedMessage, 0, 0);
            return 0;
        }
        return 0;
    case WM_MOUSEMOVE: {
        const POINT current{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (impl_->draggingGizmo) {
            impl_->UpdateGizmoDrag(current, window);
            return 0;
        }
        if (impl_->flying) {
            if (!impl_->rawMouseEnabled) {
                const POINT center{impl_->width / 2, impl_->height / 2};
                const int dx = current.x - center.x, dy = current.y - center.y;
                if (dx || dy) {
                    impl_->yaw += dx * 0.0065f;
                    impl_->pitch = (std::clamp)(impl_->pitch - dy * 0.0065f, -1.45f, 1.45f);
                    POINT screenCenter = center;
                    ClientToScreen(window, &screenCenter);
                    SetCursorPos(screenCenter.x, screenCenter.y);
                    const auto now = std::chrono::steady_clock::now();
                    impl_->AdvanceNavigation(now);
                    if (now - impl_->lastFrame >= std::chrono::milliseconds(16)) {
                        impl_->RenderFrame(now, false);
                    }
                }
            }
            return 0;
        }
        const int newHover = impl_->HitTestGizmo(current);
        if (newHover != impl_->hoveredHandle) {
            impl_->hoveredHandle = newHover;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    }
    case WM_INPUT: {
        if (impl_->flying && impl_->rawMouseEnabled) {
            UINT dataSize = 0;
            const HRAWINPUT rawHandle = reinterpret_cast<HRAWINPUT>(lParam);
            if (GetRawInputData(rawHandle, RID_INPUT, nullptr, &dataSize, sizeof(RAWINPUTHEADER)) == 0 &&
                dataSize >= sizeof(RAWINPUT)) {
                std::vector<std::uint8_t> rawBytes(dataSize);
                if (GetRawInputData(rawHandle, RID_INPUT, rawBytes.data(), &dataSize, sizeof(RAWINPUTHEADER)) == dataSize) {
                    const auto* input = reinterpret_cast<const RAWINPUT*>(rawBytes.data());
                    if (input->header.dwType == RIM_TYPEMOUSE && !(input->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                        const LONG dx = input->data.mouse.lLastX;
                        const LONG dy = input->data.mouse.lLastY;
                        if (dx != 0 || dy != 0) {
                            impl_->yaw += static_cast<float>(dx) * 0.0065f;
                            impl_->pitch = (std::clamp)(impl_->pitch - static_cast<float>(dy) * 0.0065f, -1.45f, 1.45f);
                        }
                    }
                }
            }

            const auto now = std::chrono::steady_clock::now();
            impl_->AdvanceNavigation(now);
            if (now - impl_->lastFrame >= std::chrono::milliseconds(16)) {
                impl_->RenderFrame(now, false);
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
    case WM_MOUSEWHEEL: {
        const short delta = GET_WHEEL_DELTA_WPARAM(wParam);
        if (impl_->flying) {
            impl_->options.cameraSpeed = (std::clamp)(impl_->options.cameraSpeed + (delta > 0 ? 1.5f : -1.5f), 1.0f, 40.0f);
        } else if (impl_->cameraPreviewEntity == 0) {
            if (impl_->options.renderer.projectionMode == CameraProjectionMode::Orthographic) {
                impl_->options.renderer.orthoSize = (std::clamp)(impl_->options.renderer.orthoSize * (delta > 0 ? 0.88f : 1.14f), 2.0f, 160.0f);
            } else {
                const float cp = std::cos(impl_->pitch);
                const XMVECTOR forward = XMVectorSet(std::sin(impl_->yaw) * cp, std::sin(impl_->pitch), std::cos(impl_->yaw) * cp, 0.0f);
                const float step = (delta > 0 ? 1.2f : -1.2f) * (impl_->options.cameraSpeed / 6.0f);
                XMStoreFloat3(&impl_->cameraPosition, XMVectorAdd(XMLoadFloat3(&impl_->cameraPosition), XMVectorScale(forward, step)));
            }
            impl_->Draw();
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (!impl_->flying) {
            if (wParam == 'W') { SetGizmoMode(GizmoMode::Translate); PostMessageW(GetParent(window), ViewportStateChangedMessage, 0, 0); }
            else if (wParam == 'E') { SetGizmoMode(GizmoMode::Rotate); PostMessageW(GetParent(window), ViewportStateChangedMessage, 0, 0); }
            else if (wParam == 'R') { SetGizmoMode(GizmoMode::Scale); PostMessageW(GetParent(window), ViewportStateChangedMessage, 0, 0); }
            else if (wParam == 'F' && impl_->selectedEntity != 0) { FocusOnEntity(impl_->selectedEntity); }
        }
        if (wParam == VK_ESCAPE) {
            stopFlying();
        }
        return 0;
    case WM_KILLFOCUS:
    case WM_CAPTURECHANGED:
        stopFlying();
        impl_->draggingGizmo = false;
        impl_->activeHandle = -1;
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        stopFlying();
        KillTimer(window, 1);
        impl_->Shutdown();
        impl_->window = nullptr;
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}
}
