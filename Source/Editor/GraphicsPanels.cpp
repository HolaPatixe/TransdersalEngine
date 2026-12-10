#include "EditorPanels.h"
#include "ImGuiTheme.h"

#include <imgui.h>
#include <algorithm>

namespace Transdersal::EditorUI::Panels {

void DrawGraphicsSettingsPanel(EditorState& state) {
    auto ro = state.viewport.RenderOptions();
    bool changed = false;

    const char* presets[] = {"Low", "Medium", "High", "Ultra"};
    int presetIdx = static_cast<int>(ro.preset);
    if (ImGui::Combo("Quality Preset", &presetIdx, presets, 4)) {
        state.viewport.ApplyPreset(static_cast<Graphics::QualityPreset>(presetIdx));
        return;
    }

    ImGui::Spacing();
    if (BeginEditorCategory("Shadows (CSM & Local)", true)) {
        changed |= ImGui::Checkbox("Enable Shadows", &ro.shadows.enabled);
        const char* resLabels[] = {"512", "1024", "2048", "4096"};
        int resIdx = ro.shadows.resolution >= 4096 ? 3 : (ro.shadows.resolution >= 2048 ? 2 : (ro.shadows.resolution >= 1024 ? 1 : 0));
        if (ImGui::Combo("Shadow Resolution", &resIdx, resLabels, 4)) {
            const int vals[] = {512, 1024, 2048, 4096};
            ro.shadows.resolution = vals[resIdx];
            changed = true;
        }
        changed |= ImGui::SliderInt("CSM Cascades", &ro.shadows.cascadeCount, 1, 4);
        changed |= ImGui::SliderFloat("Shadow Distance", &ro.shadows.shadowDistance, 20.0f, 300.0f, "%.0f m");
        changed |= ImGui::SliderFloat("Depth Bias", &ro.shadows.depthBias, 0.0001f, 0.01f, "%.4f");
        changed |= ImGui::SliderFloat("Normal Bias", &ro.shadows.normalBias, 0.0f, 0.05f, "%.3f");
        changed |= ImGui::Checkbox("Local Light Shadows", &ro.shadows.localShadowsEnabled);
    }

    if (BeginEditorCategory("Screen-Space Ambient Occlusion", true)) {
        changed |= ImGui::Checkbox("Enable SSAO", &ro.ao.enabled);
        changed |= ImGui::Checkbox("Half Resolution", &ro.ao.halfResolution);
        changed |= ImGui::SliderInt("Sample Count", &ro.ao.sampleCount, 4, 32);
        changed |= ImGui::SliderInt("Blur Passes", &ro.ao.blurPasses, 0, 4);
        changed |= ImGui::SliderFloat("AO Radius", &ro.ao.radius, 0.1f, 4.0f, "%.2f");
        changed |= ImGui::SliderFloat("AO Intensity", &ro.ao.intensity, 0.0f, 3.0f, "%.2f");
    }

    if (BeginEditorCategory("HDR Post-Processing", true)) {
        changed |= ImGui::Checkbox("Enable Post-Processing", &ro.post.enabled);
        changed |= ImGui::Checkbox("HDR Bloom", &ro.post.bloomEnabled);
        changed |= ImGui::SliderFloat("Bloom Intensity", &ro.post.bloomIntensity, 0.0f, 2.0f, "%.2f");
        changed |= ImGui::SliderFloat("Bloom Threshold", &ro.post.bloomThreshold, 0.1f, 4.0f, "%.2f");
        changed |= ImGui::Checkbox("Auto Exposure", &ro.post.autoExposure);
        changed |= ImGui::SliderFloat("Exposure", &ro.post.exposure, -4.0f, 4.0f, "%.2f EV");
        changed |= ImGui::SliderFloat("Contrast", &ro.post.contrast, 0.5f, 1.8f, "%.2f");
        changed |= ImGui::SliderFloat("Saturation", &ro.post.saturation, 0.0f, 2.0f, "%.2f");
        changed |= ImGui::Checkbox("ACES Tonemapping", &ro.post.tonemappingEnabled);
        changed |= ImGui::Checkbox("Vignette", &ro.post.vignetteEnabled);
        changed |= ImGui::Checkbox("Sharpening", &ro.post.sharpeningEnabled);
    }

    if (BeginEditorCategory("Renderer & Display", false)) {
        changed |= ImGui::SliderFloat("Render Scale", &ro.renderer.renderScale, 0.5f, 1.5f, "%.2fx");
        changed |= ImGui::Checkbox("VSync", &ro.renderer.vsync);
        changed |= ImGui::Checkbox("Show Shadow Frustums", &ro.renderer.showShadowFrustumDebug);
    }

    if (changed) {
        state.viewport.SetRenderOptions(ro);
    }

    ImGui::Spacing();
    if (AccentButton("Save Settings to Project", ImVec2(-1.0f, 0.0f))) {
        const auto cur = state.viewport.RenderOptions();
        auto& g = state.project.graphics;
        g.preset = presets[(std::clamp)(static_cast<int>(cur.preset), 0, 3)];
        g.shadowsEnabled = cur.shadows.enabled;
        g.shadowResolution = cur.shadows.resolution;
        g.cascadeCount = cur.shadows.cascadeCount;
        g.shadowDistance = cur.shadows.shadowDistance;
        g.localShadowsEnabled = cur.shadows.localShadowsEnabled;
        g.aoEnabled = cur.ao.enabled;
        g.aoHalfResolution = cur.ao.halfResolution;
        g.aoSampleCount = cur.ao.sampleCount;
        g.aoRadius = cur.ao.radius;
        g.aoIntensity = cur.ao.intensity;
        g.postEnabled = cur.post.enabled;
        g.bloomEnabled = cur.post.bloomEnabled;
        g.bloomIntensity = cur.post.bloomIntensity;
        g.bloomThreshold = cur.post.bloomThreshold;
        g.autoExposure = cur.post.autoExposure;
        g.exposure = cur.post.exposure;
        g.contrast = cur.post.contrast;
        g.saturation = cur.post.saturation;
        g.vignetteIntensity = cur.post.vignetteIntensity;
        g.sharpening = cur.post.sharpening;
        g.renderScale = cur.renderer.renderScale;
        g.vsync = cur.renderer.vsync;
        if (state.IsProjectOpen()) {
            std::string err;
            if (ProjectManager::SaveManifest(state.project, &err)) {
                state.PushToast(L"Graphics settings saved to project manifest.", 0);
            } else {
                state.PushToast(L"Failed saving graphics settings.", 2);
            }
        }
    }
}

void DrawGraphicsDiagnosticsPanel(EditorState& state) {
    const auto stats = state.viewport.Stats();
    const auto diag = state.viewport.Diagnostics();
    const auto phys = state.playing ? state.simulation.GetPhysicsStats() : Gameplay::PhysicsStats{};

    if (BeginEditorCategory("GPU & Frame Timing", true)) {
        ImGui::Text("Adapter: %s", diag.adapterName.c_str());
        ImGui::Text("Feature Level: %s", diag.featureLevel.c_str());
        ImGui::Text("Viewport: %dx%d  (Render %dx%d)", diag.viewportWidth, diag.viewportHeight, diag.renderWidth, diag.renderHeight);
        ImGui::Separator();
        ImGui::Text("FPS: %.1f  |  CPU: %.2f ms  |  GPU: %.2f ms", stats.fps, stats.cpuFrameMs, stats.gpuFrameMs);
        ImGui::Text("Draw Calls: %u  |  Triangles: %u  |  Culled: %u", stats.drawCalls, stats.triangles, stats.culledObjects);
    }

    if (BeginEditorCategory("Pipeline Passes & Memory", true)) {
        ImGui::Text("CSM Cascades: %d  (%dx%d)", diag.activeCascades, diag.shadowResolution, diag.shadowResolution);
        ImGui::Text("Local Shadow Lights: %d", diag.activeAdditionalShadowLights);
        ImGui::Text("AO Mode: %s", diag.aoScaleLabel.c_str());
        ImGui::Text("Post Passes: %s", diag.activePostPasses.c_str());
        ImGui::Separator();
        ImGui::Text("Render Targets: %.1f MB", static_cast<double>(diag.renderTargetBytes) / (1024.0 * 1024.0));
        ImGui::Text("Texture Cache: %zu (%.1f MB)", diag.cachedTextures, static_cast<double>(diag.textureBytes) / (1024.0 * 1024.0));
        ImGui::Text("Meshes: %zu  |  Materials: %zu", diag.cachedMeshes, diag.cachedMaterials);
    }

    if (BeginEditorCategory("Box3D Physics Diagnostics", true)) {
        if (state.playing) {
            ImGui::TextColored(TransdersalColors::kPlayGreen, "SIMULATION RUNNING");
            ImGui::Text("Bodies: %d  |  Shapes: %d  |  Contacts: %d", phys.bodyCount, phys.shapeCount, phys.contactCount);
            ImGui::Text("Triggers Overlapping: %zu  |  Step: %.2f ms", state.simulation.ActiveTriggerCount(), phys.stepMs);
        } else {
            ImGui::TextDisabled("Simulation idle (Press Play to inspect Box3D counters).");
        }
    }

    if (!diag.shaderErrors.empty() && BeginEditorCategory("Shader Errors", true)) {
        for (const auto& err : diag.shaderErrors) {
            ImGui::TextColored(TransdersalColors::kError, "%s (%s): %s", err.file.c_str(), err.entryPoint.c_str(), err.message.c_str());
        }
    }
}

} // namespace Transdersal::EditorUI::Panels
