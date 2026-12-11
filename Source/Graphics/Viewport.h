#pragma once

#include "RenderSettings.h"
#include "../Assets/Material.h"
#include "../Core/ModuleApi.h"
#include "../Gameplay/Scene.h"
#include <windows.h>
#include <cstdint>
#include <filesystem>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;

namespace Transdersal::Graphics {
inline constexpr UINT SceneTransformChangedMessage = WM_APP + 0x251;
inline constexpr UINT SceneTransformCommittedMessage = WM_APP + 0x252;
inline constexpr UINT SceneEntitySelectedMessage = WM_APP + 0x253;
inline constexpr UINT SceneGizmoDragStartedMessage = WM_APP + 0x254;
inline constexpr UINT ViewportStateChangedMessage = WM_APP + 0x255;

enum class GizmoMode : std::uint8_t { Translate, Rotate, Scale };
enum class GizmoSpace : std::uint8_t { World, Local };
enum class ShadowQuality : std::uint8_t { Off, Medium, High };

struct ViewportRenderOptions {
    bool showGrid = true;
    bool showColliders = true;
    bool showLightMarkers = true;
    bool showCameraFrustums = true;
    ShadowQuality shadowQuality = ShadowQuality::High;
    float cameraSpeed = 6.0f;
    bool snapTranslate = false;
    float translateSnapStep = 0.5f;
    bool snapRotate = false;
    float rotateSnapDeg = 15.0f;
    bool snapScale = false;
    float scaleSnapStep = 0.1f;

    QualityPreset preset = QualityPreset::High;
    ShadowSettings shadows{};
    AmbientOcclusionSettings ao{};
    PostProcessSettings post{};
    RendererSettings renderer{};
};

struct ViewportStats {
    float fps = 0.0f;
    float cpuFrameMs = 0.0f;
    float gpuFrameMs = 0.0f;
    std::uint32_t drawCalls = 0;
    std::uint32_t triangles = 0;
    std::uint32_t culledObjects = 0;
    bool gpuReady = false;
};

class TD_GRAPHICS_API Viewport {
public:
    Viewport();
    ~Viewport();
    Viewport(const Viewport&) = delete;
    Viewport& operator=(const Viewport&) = delete;

    bool Create(HWND parent);
    bool CreateEmbedded(ID3D11Device* sharedDevice, ID3D11DeviceContext* sharedContext, HWND notifyHost = nullptr);
    bool Reparent(HWND newParent);
    void SetBounds(int x, int y, int width, int height);
    void RenderEmbedded(int width, int height);
    ID3D11ShaderResourceView* OutputTexture() const noexcept;
    void GetCameraMatrices(float outView[16], float outProj[16]) const noexcept;
    void StepFreeCamera(float forwardInput, float rightInput, float upInput, float yawDeltaRad, float pitchDeltaRad, float dt);
    void DollyCamera(float wheelSteps);
    EntityId PickAt(int localX, int localY);
    // Returns the pick ray (origin + direction) for the given screen-space
    // position within the viewport.
    void GetPickRay(int localX, int localY, Vec3& outOrigin, Vec3& outDir) const noexcept;
    // Intersects the pick ray at the given screen position with a plane.
    // Returns true and fills outHit when the ray hits the plane.
    bool PickPlane(int localX, int localY, const Vec3& planePoint, const Vec3& planeNormal,
        Vec3& outHit) const noexcept;
    void SetShowBuiltinGizmo(bool show) noexcept;
    void SetScene(Gameplay::Scene* scene, EntityId selectedEntity);
    void SetProjectRoot(const std::filesystem::path& rootPath);
    void InvalidateAssetCaches();
    // Shows unsaved material edits in the viewport (Material Editor preview).
    void SetMaterialOverride(const std::string& relativePath, const MaterialData& material);
    void ClearMaterialOverride(const std::string& relativePath = {});
    bool CompileMaterialGraph(const std::string& relativePath, const MaterialData& material,
        std::string* error = nullptr, bool* pending = nullptr);

    void SetGizmoMode(GizmoMode mode);
    GizmoMode GetGizmoMode() const noexcept;
    void SetGizmoSpace(GizmoSpace space);
    GizmoSpace GetGizmoSpace() const noexcept;
    void SetRenderOptions(const ViewportRenderOptions& options);
    const ViewportRenderOptions& RenderOptions() const noexcept;
    void ApplyPreset(QualityPreset preset);

    void FocusOnEntity(EntityId id);
    void SetCameraPreviewEntity(EntityId cameraEntityId);
    EntityId CameraPreviewEntity() const noexcept;
    EntityId SelectedEntity() const noexcept;
    ViewportStats Stats() const noexcept;
    GraphicsDiagnostics Diagnostics() const;
    HWND Handle() const noexcept;

private:
    struct Impl;
    Impl* impl_;
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
};
}
