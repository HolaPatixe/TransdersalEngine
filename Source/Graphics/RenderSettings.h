#pragma once

#include "../Core/Types.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace Transdersal::Graphics {

enum class QualityPreset : std::uint8_t {
    Low = 0,
    Medium = 1,
    High = 2,
    Ultra = 3,
    Custom = 4
};

enum class CameraProjectionMode : std::uint8_t {
    Perspective = 0,
    Orthographic = 1
};

enum class ViewportViewMode : std::uint8_t {
    Lit = 0,
    Unlit = 1,
    Wireframe = 2,
    MaterialPreview = 3,
    ShadowMapDebug = 4,
    CascadeIndexDebug = 5,
    DepthDebug = 6,
    BiasDebug = 7,
    AoOnly = 8,
    AoRaw = 9,
    AoBlurred = 10,
    AoComposite = 11,
    PostHdr = 12,
    PostBloom = 13,
    PostExposure = 14,
    PostTonemap = 15
};

struct ShadowSettings {
    bool enabled = true;
    int resolution = 2048;       // 512, 1024, 2048, 4096
    int cascadeCount = 3;        // 1..4
    float shadowDistance = 90.0f;
    float cascadeLambda = 0.65f; // logarithmic vs uniform split
    float depthBias = 0.0008f;
    float slopeBias = 0.0022f;
    float normalBias = 0.035f;
    float pcfRadius = 1.0f;      // 0..2.5 texels
    bool localShadowsEnabled = true;
};

struct AmbientOcclusionSettings {
    bool enabled = true;
    bool halfResolution = true;
    int sampleCount = 16;        // 8, 12, 16, 24, 32
    int blurPasses = 2;          // 0..3
    float radius = 0.75f;
    float intensity = 1.15f;
    float bias = 0.025f;
    float depthRejection = 0.15f;
    float normalRejection = 0.55f;
};

struct PostProcessSettings {
    bool enabled = true;
    bool bloomEnabled = true;
    float bloomIntensity = 0.22f;
    float bloomThreshold = 1.05f;
    float bloomSoftKnee = 0.5f;
    float bloomScale = 0.5f;     // 0.5 or 1.0

    bool autoExposure = false;
    float exposure = 1.0f;
    float exposureCompensation = 0.0f;
    float minExposure = 0.25f;
    float maxExposure = 4.0f;
    float adaptationSpeed = 2.0f;

    float contrast = 1.04f;
    float saturation = 1.05f;
    float brightness = 0.0f;
    float temperature = 0.0f;    // -1 cool .. +1 warm
    float tint = 0.0f;           // -1 green .. +1 magenta
    Vec3 colorBalance{1.0f, 1.0f, 1.0f};

    bool vignetteEnabled = true;
    float vignetteIntensity = 0.22f;
    float vignetteRadius = 0.78f;
    float vignetteSmoothness = 0.45f;
    Vec2 vignetteCenter{0.5f, 0.5f};
    Vec3 vignetteColor{0.0f, 0.0f, 0.0f};

    bool sharpeningEnabled = true;
    float sharpening = 0.28f;
    bool tonemappingEnabled = true;
};

struct RendererSettings {
    bool hdrEnabled = true;
    bool vsync = true;
    float renderScale = 1.0f;    // 0.5 .. 1.5
    CameraProjectionMode projectionMode = CameraProjectionMode::Perspective;
    float orthoSize = 14.0f;
    ViewportViewMode viewMode = ViewportViewMode::Lit;
    bool showShadowFrustumDebug = false;
};

struct ShaderCompileErrorRecord {
    std::string file;
    std::string entryPoint;
    std::string message;
};

struct GraphicsDiagnostics {
    std::string adapterName = "Unknown";
    std::string featureLevel = "Unknown";
    int viewportWidth = 0;
    int viewportHeight = 0;
    int renderWidth = 0;
    int renderHeight = 0;
    int shadowResolution = 0;
    int activeCascades = 0;
    int activeAdditionalShadowLights = 0;
    std::string aoScaleLabel = "Off";
    std::string activePostPasses = "None";

    std::uint32_t cachedMeshes = 0;
    std::uint32_t cachedMaterials = 0;
    std::uint32_t cachedTextures = 0;
    std::uint64_t renderTargetBytes = 0;
    std::uint64_t textureBytes = 0;

    bool gpuTimingSupported = false;
    float gpuFrameMs = 0.0f;
    float shadowPassMs = 0.0f;
    float aoPassMs = 0.0f;
    float bloomPassMs = 0.0f;
    float postPassMs = 0.0f;

    std::vector<ShaderCompileErrorRecord> shaderErrors;
};

inline void ValidateRenderSettings(ShadowSettings& s, AmbientOcclusionSettings& ao, PostProcessSettings& p, RendererSettings& r) noexcept {
    auto clampFinite = [](float v, float lo, float hi, float def) {
        return std::isfinite(v) ? (std::clamp)(v, lo, hi) : def;
    };
    if (s.resolution <= 768) s.resolution = 512;
    else if (s.resolution <= 1536) s.resolution = 1024;
    else if (s.resolution <= 3072) s.resolution = 2048;
    else s.resolution = 4096;
    s.cascadeCount = (std::clamp)(s.cascadeCount, 1, 4);
    s.shadowDistance = clampFinite(s.shadowDistance, 15.0f, 350.0f, 90.0f);
    s.cascadeLambda = clampFinite(s.cascadeLambda, 0.05f, 0.95f, 0.65f);
    s.depthBias = clampFinite(s.depthBias, 0.0f, 0.02f, 0.0008f);
    s.slopeBias = clampFinite(s.slopeBias, 0.0f, 0.03f, 0.0022f);
    s.normalBias = clampFinite(s.normalBias, 0.0f, 0.35f, 0.035f);
    s.pcfRadius = clampFinite(s.pcfRadius, 0.0f, 2.5f, 1.0f);

    ao.sampleCount = (std::clamp)(ao.sampleCount, 4, 32);
    ao.blurPasses = (std::clamp)(ao.blurPasses, 0, 3);
    ao.radius = clampFinite(ao.radius, 0.1f, 5.0f, 0.75f);
    ao.intensity = clampFinite(ao.intensity, 0.0f, 3.0f, 1.15f);
    ao.bias = clampFinite(ao.bias, 0.001f, 0.25f, 0.025f);
    ao.depthRejection = clampFinite(ao.depthRejection, 0.01f, 2.0f, 0.15f);
    ao.normalRejection = clampFinite(ao.normalRejection, 0.0f, 1.0f, 0.55f);

    p.bloomIntensity = clampFinite(p.bloomIntensity, 0.0f, 4.0f, 0.22f);
    p.bloomThreshold = clampFinite(p.bloomThreshold, 0.1f, 16.0f, 1.05f);
    p.bloomSoftKnee = clampFinite(p.bloomSoftKnee, 0.01f, 1.0f, 0.5f);
    p.bloomScale = p.bloomScale < 0.75f ? 0.5f : 1.0f;

    p.exposure = clampFinite(p.exposure, 0.05f, 16.0f, 1.0f);
    p.exposureCompensation = clampFinite(p.exposureCompensation, -4.0f, 4.0f, 0.0f);
    p.minExposure = clampFinite(p.minExposure, 0.05f, 8.0f, 0.25f);
    p.maxExposure = (std::max)(p.minExposure + 0.05f, clampFinite(p.maxExposure, 0.1f, 16.0f, 4.0f));
    p.adaptationSpeed = clampFinite(p.adaptationSpeed, 0.1f, 15.0f, 2.0f);

    p.contrast = clampFinite(p.contrast, 0.5f, 2.0f, 1.04f);
    p.saturation = clampFinite(p.saturation, 0.0f, 2.5f, 1.05f);
    p.brightness = clampFinite(p.brightness, -0.5f, 0.5f, 0.0f);
    p.temperature = clampFinite(p.temperature, -1.0f, 1.0f, 0.0f);
    p.tint = clampFinite(p.tint, -1.0f, 1.0f, 0.0f);
    p.colorBalance.x = clampFinite(p.colorBalance.x, 0.2f, 2.5f, 1.0f);
    p.colorBalance.y = clampFinite(p.colorBalance.y, 0.2f, 2.5f, 1.0f);
    p.colorBalance.z = clampFinite(p.colorBalance.z, 0.2f, 2.5f, 1.0f);

    p.vignetteIntensity = clampFinite(p.vignetteIntensity, 0.0f, 1.0f, 0.22f);
    p.vignetteRadius = clampFinite(p.vignetteRadius, 0.1f, 1.5f, 0.78f);
    p.vignetteSmoothness = clampFinite(p.vignetteSmoothness, 0.05f, 1.0f, 0.45f);
    p.vignetteCenter.x = clampFinite(p.vignetteCenter.x, 0.0f, 1.0f, 0.5f);
    p.vignetteCenter.y = clampFinite(p.vignetteCenter.y, 0.0f, 1.0f, 0.5f);
    p.sharpening = clampFinite(p.sharpening, 0.0f, 1.0f, 0.28f);

    r.renderScale = clampFinite(r.renderScale, 0.5f, 1.5f, 1.0f);
    r.orthoSize = clampFinite(r.orthoSize, 2.0f, 200.0f, 14.0f);
}

inline void ApplyQualityPreset(QualityPreset preset, ShadowSettings& s, AmbientOcclusionSettings& ao, PostProcessSettings& p, RendererSettings& r) noexcept {
    switch (preset) {
    case QualityPreset::Low:
        s.enabled = true;
        s.resolution = 1024;
        s.cascadeCount = 1;
        s.shadowDistance = 55.0f;
        s.pcfRadius = 0.5f;
        s.localShadowsEnabled = true;

        ao.enabled = false;
        ao.halfResolution = true;
        ao.sampleCount = 8;
        ao.blurPasses = 1;

        p.enabled = true;
        p.bloomEnabled = false;
        p.autoExposure = false;
        p.vignetteEnabled = false;
        p.sharpeningEnabled = false;
        p.tonemappingEnabled = true;

        r.renderScale = 0.85f;
        break;
    case QualityPreset::Medium:
        s.enabled = true;
        s.resolution = 1024;
        s.cascadeCount = 2;
        s.shadowDistance = 75.0f;
        s.pcfRadius = 1.0f;
        s.localShadowsEnabled = true;

        ao.enabled = true;
        ao.halfResolution = true;
        ao.sampleCount = 12;
        ao.blurPasses = 1;

        p.enabled = true;
        p.bloomEnabled = true;
        p.bloomIntensity = 0.18f;
        p.bloomScale = 0.5f;
        p.vignetteEnabled = true;
        p.sharpeningEnabled = false;
        p.tonemappingEnabled = true;

        r.renderScale = 1.0f;
        break;
    case QualityPreset::High:
        s.enabled = true;
        s.resolution = 2048;
        s.cascadeCount = 3;
        s.shadowDistance = 95.0f;
        s.pcfRadius = 1.0f;
        s.localShadowsEnabled = true;

        ao.enabled = true;
        ao.halfResolution = true;
        ao.sampleCount = 16;
        ao.blurPasses = 2;

        p.enabled = true;
        p.bloomEnabled = true;
        p.bloomIntensity = 0.22f;
        p.bloomScale = 0.5f;
        p.vignetteEnabled = true;
        p.sharpeningEnabled = true;
        p.tonemappingEnabled = true;

        r.renderScale = 1.0f;
        break;
    case QualityPreset::Ultra:
        s.enabled = true;
        s.resolution = 2048;
        s.cascadeCount = 4;
        s.shadowDistance = 135.0f;
        s.pcfRadius = 1.35f;
        s.localShadowsEnabled = true;

        ao.enabled = true;
        ao.halfResolution = false;
        ao.sampleCount = 24;
        ao.blurPasses = 2;

        p.enabled = true;
        p.bloomEnabled = true;
        p.bloomIntensity = 0.24f;
        p.bloomScale = 1.0f;
        p.vignetteEnabled = true;
        p.sharpeningEnabled = true;
        p.tonemappingEnabled = true;

        r.renderScale = 1.0f;
        break;
    case QualityPreset::Custom:
        break;
    }
    ValidateRenderSettings(s, ao, p, r);
}

inline const wchar_t* QualityPresetLabel(QualityPreset q) noexcept {
    switch (q) {
    case QualityPreset::Low: return L"Low";
    case QualityPreset::Medium: return L"Medium";
    case QualityPreset::High: return L"High";
    case QualityPreset::Ultra: return L"Ultra";
    default: return L"Custom";
    }
}

inline const wchar_t* ViewModeLabel(ViewportViewMode m) noexcept {
    switch (m) {
    case ViewportViewMode::Lit: return L"Lit";
    case ViewportViewMode::Unlit: return L"Unlit";
    case ViewportViewMode::Wireframe: return L"Wireframe";
    case ViewportViewMode::MaterialPreview: return L"Mat Preview";
    case ViewportViewMode::ShadowMapDebug: return L"Shadow Map";
    case ViewportViewMode::CascadeIndexDebug: return L"Cascades";
    case ViewportViewMode::DepthDebug: return L"Scene Depth";
    case ViewportViewMode::BiasDebug: return L"Shadow Bias";
    case ViewportViewMode::AoOnly: return L"AO Only";
    case ViewportViewMode::AoRaw: return L"AO Raw";
    case ViewportViewMode::AoBlurred: return L"AO Blurred";
    case ViewportViewMode::AoComposite: return L"AO Composite";
    case ViewportViewMode::PostHdr: return L"HDR Buffer";
    case ViewportViewMode::PostBloom: return L"Bloom Buffer";
    case ViewportViewMode::PostExposure: return L"Exposure";
    case ViewportViewMode::PostTonemap: return L"Tonemapped";
    }
    return L"Lit";
}

} // namespace Transdersal::Graphics
