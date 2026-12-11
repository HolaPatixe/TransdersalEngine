#include "EditorApi.h"
#include "Dialogs.h"
#include "EditorPanels.h"
#include "EditorState.h"
#include "ImGuiHost.h"
#include "ImGuiTheme.h"
#include "MaterialGraphPanel.h"
#include "../Assets/MaterialIO.h"
#include "../Assets/MeshIO.h"
#include "../Core/CoreApi.h"
#include "../Core/Log.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>
#include <commdlg.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Transdersal::EditorUI {
namespace {
constexpr wchar_t kWindowClass[] = L"TransdersalEditorWindow";
constexpr wchar_t kFloatingClass[] = L"TransdersalFloatingWindow";

bool BrowseFile(HWND owner, const wchar_t* filter, const wchar_t* title, bool saveMode, const wchar_t* defExt, std::filesystem::path& outPath) {
    wchar_t buffer[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buffer;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = title;
    ofn.lpstrDefExt = defExt;
    ofn.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | (saveMode ? OFN_OVERWRITEPROMPT : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST));
    const BOOL ok = saveMode ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    if (!ok) return false;
    outPath = buffer;
    return true;
}

bool ContainsCaseInsensitive(const std::string& hay, const char* needle) {
    if (!needle || !*needle) return true;
    std::string h = hay, n = needle;
    for (char& c : h) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return h.find(n) != std::string::npos;
}

void ApplyDarkTitleBar(HWND window) {
    if (!window) return;
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    using SetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    const auto setAttribute = reinterpret_cast<SetWindowAttributeFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (setAttribute) {
        const BOOL enabled = TRUE;
        constexpr DWORD kUseImmersiveDarkMode = 20;
        if (FAILED(setAttribute(window, kUseImmersiveDarkMode, &enabled, sizeof(enabled)))) {
            constexpr DWORD kUseImmersiveDarkModeLegacy = 19;
            setAttribute(window, kUseImmersiveDarkModeLegacy, &enabled, sizeof(enabled));
        }
    }
    FreeLibrary(dwm);
}
} // namespace

namespace Panels {

void DrawPanelContent(PanelId id, EditorState& state) {
    switch (id) {
    case PanelId::Viewport:            DrawViewportPanel(state); break;
    case PanelId::Outliner:            DrawOutlinerPanel(state); break;
    case PanelId::Inspector:           DrawInspectorPanel(state); break;
    case PanelId::ContentBrowser:      DrawContentBrowserPanel(state); break;
    case PanelId::MaterialEditor:      DrawMaterialEditorPanel(state); break;
    case PanelId::GraphicsSettings:    DrawGraphicsSettingsPanel(state); break;
    case PanelId::GraphicsDiagnostics: DrawGraphicsDiagnosticsPanel(state); break;
    case PanelId::PlaceActors:         DrawPlaceActorsPanel(state); break;
    case PanelId::OutputLog:           DrawOutputLogPanel(state); break;
    case PanelId::MaterialGraph:
        if (state.materialGraphPanel) state.materialGraphPanel->DrawEmbedded();
        else ImGui::TextDisabled("Material Graph unavailable.");
        break;
    default: break;
    }
}

void DrawViewportPanel(EditorState& state) {
    const float scale = state.host.Fonts().scale;
    auto ro = state.viewport.RenderOptions();

    // Transdersal-style compact viewport top toolbar
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f * scale, 3.0f * scale));
    const bool isOrtho = (ro.renderer.projectionMode == Graphics::CameraProjectionMode::Orthographic);
    if (ImGui::Button(isOrtho ? "Orthographic" : "Perspective")) {
        ro.renderer.projectionMode = isOrtho ? Graphics::CameraProjectionMode::Perspective : Graphics::CameraProjectionMode::Orthographic;
        state.viewport.SetRenderOptions(ro);
    }
    ImGui::SameLine();

    const char* viewLabel = "Lit";
    switch (ro.renderer.viewMode) {
    case Graphics::ViewportViewMode::Lit:                  viewLabel = "Lit"; break;
    case Graphics::ViewportViewMode::Unlit:                viewLabel = "Unlit"; break;
    case Graphics::ViewportViewMode::Wireframe:            viewLabel = "Wireframe"; break;
    case Graphics::ViewportViewMode::ShadowMapDebug:       viewLabel = "Shadow Map"; break;
    case Graphics::ViewportViewMode::CascadeIndexDebug:    viewLabel = "CSM Cascades"; break;
    case Graphics::ViewportViewMode::AoOnly:               viewLabel = "AO Only"; break;
    case Graphics::ViewportViewMode::AoRaw:                viewLabel = "AO Raw"; break;
    case Graphics::ViewportViewMode::PostBloom:            viewLabel = "Bloom"; break;
    case Graphics::ViewportViewMode::PostTonemap:          viewLabel = "Tonemapped"; break;
    default:                                               viewLabel = "Debug"; break;
    }
    if (ImGui::Button(viewLabel)) ImGui::OpenPopup("VpViewModePopup");
    if (ImGui::BeginPopup("VpViewModePopup")) {
        auto vmItem = [&](const char* lbl, Graphics::ViewportViewMode m) {
            if (ImGui::MenuItem(lbl, nullptr, ro.renderer.viewMode == m)) {
                ro.renderer.viewMode = m;
                state.viewport.SetRenderOptions(ro);
            }
        };
        vmItem("Lit", Graphics::ViewportViewMode::Lit);
        vmItem("Unlit", Graphics::ViewportViewMode::Unlit);
        vmItem("Wireframe", Graphics::ViewportViewMode::Wireframe);
        ImGui::Separator();
        vmItem("Shadow Map Debug", Graphics::ViewportViewMode::ShadowMapDebug);
        vmItem("CSM Cascade Index", Graphics::ViewportViewMode::CascadeIndexDebug);
        vmItem("AO Only", Graphics::ViewportViewMode::AoOnly);
        vmItem("AO Raw", Graphics::ViewportViewMode::AoRaw);
        vmItem("Bloom Buffer", Graphics::ViewportViewMode::PostBloom);
        vmItem("Tonemapped Output", Graphics::ViewportViewMode::PostTonemap);
        ImGui::EndPopup();
    }
    ImGui::SameLine();

    if (ImGui::Button("Show")) ImGui::OpenPopup("VpShowFlagsPopup");
    if (ImGui::BeginPopup("VpShowFlagsPopup")) {
        bool changed = false;
        changed |= ImGui::MenuItem("Grid", nullptr, &ro.showGrid);
        changed |= ImGui::MenuItem("Colliders", nullptr, &ro.showColliders);
        changed |= ImGui::MenuItem("Light Icons", nullptr, &ro.showLightMarkers);
        changed |= ImGui::MenuItem("Camera Frustums", nullptr, &ro.showCameraFrustums);
        ImGui::Separator();
        changed |= ImGui::MenuItem("Shadows", nullptr, &ro.shadows.enabled);
        changed |= ImGui::MenuItem("Ambient Occlusion (SSAO)", nullptr, &ro.ao.enabled);
        changed |= ImGui::MenuItem("Post-Processing", nullptr, &ro.post.enabled);
        if (changed) state.viewport.SetRenderOptions(ro);
        ImGui::EndPopup();
    }
    ImGui::SameLine();

    const bool camPreview = (state.viewport.CameraPreviewEntity() != 0);
    if (ImGui::Button(camPreview ? "Cam: Scene" : "Cam: Free")) {
        if (camPreview) {
            state.viewport.SetCameraPreviewEntity(0);
        } else {
            const auto cam = Gameplay::RuntimeSimulation::ResolvePrimaryCamera(state.ActiveScene(), state.selectedEntity);
            if (cam.valid) state.viewport.SetCameraPreviewEntity(cam.cameraEntity);
        }
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(74.0f * scale);
    if (ImGui::DragFloat("##CamSpd", &ro.cameraSpeed, 0.25f, 1.0f, 60.0f, "Spd %.0f")) {
        state.viewport.SetRenderOptions(ro);
    }

    const auto stats = state.viewport.Stats();
    char statBuf[96]{};
    std::snprintf(statBuf, sizeof(statBuf), "%.0f FPS  |  %u Draws  |  %u Tris", stats.fps, stats.drawCalls, stats.triangles);
    const float statW = ImGui::CalcTextSize(statBuf).x + 12.0f * scale;
    if (ImGui::GetContentRegionAvail().x > statW) {
        ImGui::SameLine(ImGui::GetWindowWidth() - statW);
        ImGui::TextColored(TransdersalColors::kTextSub, "%s", statBuf);
    }
    ImGui::PopStyleVar();

    // Render 3D scene to embedded offscreen SRV
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const int vpW = (std::max)(16, static_cast<int>(avail.x));
    const int vpH = (std::max)(16, static_cast<int>(avail.y));
    state.viewport.SetScene(&state.ActiveScene(), state.selectedEntity);
    state.viewport.RenderEmbedded(vpW, vpH);

    const ImVec2 imgPos = ImGui::GetCursorScreenPos();
    if (auto* srv = state.viewport.OutputTexture()) {
        ImGui::Image(reinterpret_cast<ImTextureID>(srv), ImVec2(static_cast<float>(vpW), static_cast<float>(vpH)));
    } else {
        ImGui::Dummy(ImVec2(static_cast<float>(vpW), static_cast<float>(vpH)));
    }

    // Drag-and-drop target: assets dropped into the viewport are placed into
    // the scene as entities. Meshes spawn a StaticMesh actor at the drop point.
    if (!state.playing) {
        const ImRect dropRect(imgPos, ImVec2(imgPos.x + static_cast<float>(vpW),
            imgPos.y + static_cast<float>(vpH)));
        if (ImGui::BeginDragDropTargetCustom(dropRect, ImGui::GetID("##ViewportAssetDrop"))) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("TD_ASSET_PATH",
                ImGuiDragDropFlags_AcceptBeforeDelivery)) {
                const std::string dropPath(static_cast<const char*>(payload->Data));
                // Find the asset record by path.
                AssetRecord* foundAsset = nullptr;
                for (auto& a : state.project.assets) {
                    if (a.path.generic_string() == dropPath) {
                        foundAsset = &a;
                        break;
                    }
                }
                if (foundAsset && !foundAsset->missing && foundAsset->type == AssetType::Mesh) {
                    // Compute placement position on the ground plane (Y=0).
                    ImVec2 mousePos = ImGui::GetMousePos();
                    ImVec2 localPos = {mousePos.x - imgPos.x, mousePos.y - imgPos.y};
                    Vec3 placePos{0.0f, 1.0f, 0.0f};
                    if (state.viewport.PickPlane(static_cast<int>(localPos.x),
                        static_cast<int>(localPos.y),
                        {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, placePos)) {
                        placePos.y = 0.0f; // snap to ground plane
                    }
                    placePos.y += 0.5f; // slight offset above ground

                    const Gameplay::Scene before = state.project.scene;
                    const EntityId previousSelection = state.selectedEntity;
                    auto& e = state.project.scene.CreateEntity("Placed " + foundAsset->path.filename().string());
                    e.transform.location = placePos;
                    Gameplay::Component sm{};
                    sm.type = Gameplay::ComponentType::StaticMesh;
                    sm.meshAsset = dropPath;
                    sm.materialAsset = ""; // default material
                    state.project.scene.AddComponent(e.id, sm);
                    state.selectedEntity = e.id;
                    state.history.RecordChange("Place Mesh Asset", before, previousSelection,
                        state.project.scene, e.id);
                    state.sceneDirty = true;
                    state.PushToast(L"Placed mesh asset in scene.", 0);
                } else if (foundAsset && !foundAsset->missing) {
                    state.PushToast(L"Asset type cannot be placed directly into the scene.", 2);
                } else {
                    state.PushToast(L"Asset is missing or invalid.", 2);
                }
            }
            ImGui::EndDragDropTarget();
        }
    }

    const bool hovered = ImGui::IsItemHovered();
    state.viewportHovered = hovered;

    // ImGuizmo 1.10 overlay
    ImGuizmo::BeginFrame();
    ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
    ImGuizmo::SetRect(imgPos.x, imgPos.y, static_cast<float>(vpW), static_cast<float>(vpH));
    ImGuizmo::SetOrthographic(isOrtho);

    float viewMat[16]{};
    float projMat[16]{};
    state.viewport.GetCameraMatrices(viewMat, projMat);

    // Manipulate selected entity
    if (!state.playing && state.selectedEntity != 0) {
        if (auto* entity = state.project.scene.Find(state.selectedEntity)) {
            const Math::Mat4 worldMat = state.project.scene.ComputeWorldMatrix(entity->id);
            Vec3 wLoc{}, wRot{}, wScl{};
            Math::Mat4::DecomposeTRS(worldMat, wLoc, wRot, wScl);

            float loc[3]{wLoc.x, wLoc.y, wLoc.z};
            float rot[3]{wRot.x, wRot.y, wRot.z};
            float scl[3]{wScl.x, wScl.y, wScl.z};
            float modelMat[16]{};
            ImGuizmo::RecomposeMatrixFromComponents(loc, rot, scl, modelMat);

            ImGuizmo::OPERATION op = ImGuizmo::TRANSLATE;
            switch (state.viewport.GetGizmoMode()) {
            case Graphics::GizmoMode::Translate: op = ImGuizmo::TRANSLATE; break;
            case Graphics::GizmoMode::Rotate:    op = ImGuizmo::ROTATE; break;
            case Graphics::GizmoMode::Scale:     op = ImGuizmo::SCALE; break;
            }
            const ImGuizmo::MODE mode = (state.viewport.GetGizmoSpace() == Graphics::GizmoSpace::Local)
                ? ImGuizmo::LOCAL : ImGuizmo::WORLD;

            float snap[3]{};
            const float* snapPtr = nullptr;
            if (op == ImGuizmo::TRANSLATE && ro.snapTranslate) {
                snap[0] = snap[1] = snap[2] = ro.translateSnapStep;
                snapPtr = snap;
            } else if (op == ImGuizmo::ROTATE && ro.snapRotate) {
                snap[0] = snap[1] = snap[2] = ro.rotateSnapDeg;
                snapPtr = snap;
            } else if (op == ImGuizmo::SCALE && ro.snapScale) {
                snap[0] = snap[1] = snap[2] = ro.scaleSnapStep;
                snapPtr = snap;
            }

            if (ImGuizmo::IsUsing() && !state.gizmoUndoBefore.has_value()) {
                state.gizmoUndoBefore = state.project.scene;
            }

            if (ImGuizmo::Manipulate(viewMat, projMat, op, mode, modelMat, nullptr, snapPtr)) {
                if (!state.gizmoUndoBefore.has_value()) {
                    state.gizmoUndoBefore = state.project.scene;
                }
                ImGuizmo::DecomposeMatrixToComponents(modelMat, loc, rot, scl);
                const Math::Mat4 newWorld = Math::Mat4::TRS({loc[0], loc[1], loc[2]}, {rot[0], rot[1], rot[2]}, {scl[0], scl[1], scl[2]});
                if (entity->parentId == 0) {
                    entity->transform.location = {loc[0], loc[1], loc[2]};
                    entity->transform.rotation = {rot[0], rot[1], rot[2]};
                    entity->transform.scale = {scl[0], scl[1], scl[2]};
                } else {
                    const Math::Mat4 pWorld = state.project.scene.ComputeWorldMatrix(entity->parentId);
                    Math::Mat4 invP{};
                    if (Math::Mat4::Inverse(pWorld, invP)) {
                        const Math::Mat4 localM = Math::Mat4::Multiply(newWorld, invP);
                        Math::Mat4::DecomposeTRS(localM, entity->transform.location, entity->transform.rotation, entity->transform.scale);
                    }
                }
                state.sceneDirty = true;
            }
        }
    }

    if (!ImGuizmo::IsUsing() && state.gizmoUndoBefore.has_value()) {
        state.history.RecordChange("Transform Gizmo", *state.gizmoUndoBefore, state.selectedEntity, state.project.scene, state.selectedEntity);
        state.gizmoUndoBefore.reset();
    }

    // ViewManipulate orientation cube in top-right corner
    const float cubeSz = 84.0f * scale;
    const ImVec2 cubePos(imgPos.x + static_cast<float>(vpW) - cubeSz - 10.0f * scale, imgPos.y + 10.0f * scale);
    ImGuizmo::ViewManipulate(viewMat, 8.0f, cubePos, ImVec2(cubeSz, cubeSz), 0x20151518);

    // Free-fly navigation & picking
    ImGuiIO& io = ImGui::GetIO();
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        state.viewportFlyActive = true;
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        state.viewportFlyActive = false;
    }

    if (state.viewportFlyActive) {
        float fwd = 0.0f, right = 0.0f, up = 0.0f;
        if (ImGui::IsKeyDown(ImGuiKey_W)) fwd += 1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_S)) fwd -= 1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_D)) right += 1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_A)) right -= 1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_E)) up += 1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_Q)) up -= 1.0f;
        const float yawDelta = io.MouseDelta.x * 0.0045f;
        const float pitchDelta = -io.MouseDelta.y * 0.0045f;
        state.viewport.StepFreeCamera(fwd, right, up, yawDelta, pitchDelta, io.DeltaTime);
    } else if (hovered) {
        if (std::abs(io.MouseWheel) > 0.001f) {
            state.viewport.DollyCamera(io.MouseWheel);
        }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGuizmo::IsOver() && !ImGuizmo::IsUsing()) {
            const int lx = static_cast<int>(io.MousePos.x - imgPos.x);
            const int ly = static_cast<int>(io.MousePos.y - imgPos.y);
            state.selectedEntity = state.viewport.PickAt(lx, ly);
        }
    }
}

void DrawMainMenuAndToolbar(EditorState& state, float width, float& outTopOffset) {
    const float scale = state.host.Fonts().scale;
    float menuH = 26.0f * scale;

    if (ImGui::BeginMainMenuBar()) {
        if (auto* srv = state.host.EngineIconSRV()) {
            const float iconSz = 18.0f * scale;
            ImGui::Image(reinterpret_cast<ImTextureID>(srv), ImVec2(iconSz, iconSz));
            ImGui::SameLine(0.0f, 8.0f * scale);
        }
        ImGui::TextColored(TransdersalColors::kAccent, "TRANSDERSAL ENGINE");
        ImGui::SameLine(0.0f, 14.0f * scale);

        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New Project...")) { if (state.actions.newProject) state.actions.newProject(); }
            if (ImGui::MenuItem("Open Project...")) { if (state.actions.openProjectDialog) state.actions.openProjectDialog(); }
            if (ImGui::BeginMenu("Recent Projects")) {
                if (state.recentProjects.empty()) {
                    ImGui::MenuItem("(None)", nullptr, false, false);
                } else {
                    for (const auto& r : state.recentProjects) {
                        if (ImGui::MenuItem(r.name.c_str())) {
                            if (state.actions.openProjectPath) state.actions.openProjectPath(r.filePath);
                        }
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Save Scene", "Ctrl+S")) { if (state.actions.saveScene) state.actions.saveScene(); }
            if (ImGui::MenuItem("Save All", "Ctrl+Shift+S")) { if (state.actions.saveAll) state.actions.saveAll(); }
            ImGui::Separator();
            if (ImGui::MenuItem("Project Settings...")) { if (state.actions.openProjectSettings) state.actions.openProjectSettings(); }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit", "Alt+F4")) { if (state.actions.requestExit) state.actions.requestExit(); }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit")) {
            const std::string materialKey = state.hasEditingMaterial ? state.editingMaterialRelPath.generic_string() : std::string{};
            if (ImGui::MenuItem("Undo", "Ctrl+Z", false, state.history.CanUndo(materialKey))) { if (state.actions.undo) state.actions.undo(); }
            if (ImGui::MenuItem("Redo", "Ctrl+Y", false, state.history.CanRedo(materialKey))) { if (state.actions.redo) state.actions.redo(); }
            ImGui::Separator();
            if (!state.playing) {
                if (ImGui::MenuItem("Duplicate Selected", "Ctrl+D", false, state.selectedEntity != 0)) {
                    if (state.actions.duplicateEntity) state.actions.duplicateEntity(state.selectedEntity);
                }
                if (ImGui::MenuItem("Delete Selected", "Del", false, state.selectedEntity != 0)) {
                    if (state.actions.deleteEntity) state.actions.deleteEntity(state.selectedEntity);
                }
                ImGui::Separator();
            }
            if (ImGui::MenuItem("Editor Preferences...")) { if (state.actions.openEditorPreferences) state.actions.openEditorPreferences(); }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Window")) {
            for (std::size_t i = 0; i < static_cast<std::size_t>(PanelId::Count); ++i) {
                const PanelId pid = static_cast<PanelId>(i);
                const auto& desc = state.windowManager.Descriptor(pid);
                const std::string title = ToUtf8(desc.title);
                bool vis = desc.visible;
                if (ImGui::MenuItem(title.c_str(), nullptr, vis)) {
                    if (state.actions.togglePanel) state.actions.togglePanel(pid);
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Reset Default Layout")) {
                state.windowManager.ApplyPreset(LayoutPreset::Default);
                if (state.actions.syncAllFloatingHosts) state.actions.syncAllFloatingHosts();
            }
            if (ImGui::MenuItem("Compact Layout")) {
                state.windowManager.ApplyPreset(LayoutPreset::Compact);
                if (state.actions.syncAllFloatingHosts) state.actions.syncAllFloatingHosts();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Tools")) {
            if (ImGui::MenuItem("Import Mesh...")) { if (state.actions.importMesh) state.actions.importMesh(); }
            if (ImGui::MenuItem("Procedural Mesh Generator...")) { if (state.actions.openProceduralDialog) state.actions.openProceduralDialog(); }
            if (ImGui::BeginMenu("New Material (.tmat)...")) {
                if (ImGui::MenuItem("Empty Material")) { if (state.actions.newMaterialTemplate) state.actions.newMaterialTemplate(0); }
                if (ImGui::MenuItem("Default PBR Material")) { if (state.actions.newMaterialTemplate) state.actions.newMaterialTemplate(1); }
                if (ImGui::MenuItem("Textured Material")) { if (state.actions.newMaterialTemplate) state.actions.newMaterialTemplate(2); }
                if (ImGui::MenuItem("Emissive Material")) { if (state.actions.newMaterialTemplate) state.actions.newMaterialTemplate(3); }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("New Scene (.tscene)...")) { if (state.actions.newScene) state.actions.newScene(); }
            ImGui::Separator();
            if (ImGui::MenuItem("Plugin Manager")) { state.show_plugin_manager = true; }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Build")) {
            if (ImGui::MenuItem("Rebuild Asset Catalog")) {
                ProjectManager::RefreshCatalog(state.project);
                state.viewport.InvalidateAssetCaches();
                state.PushToast(L"Asset catalog rebuilt.", 0);
            }
            if (ImGui::MenuItem("Generate Procedural Mesh...")) {
                if (state.actions.openProceduralDialog) state.actions.openProceduralDialog();
            }
            ImGui::Separator();
            const bool selectedMeshAsset = std::any_of(state.project.assets.begin(), state.project.assets.end(), [&](const AssetRecord& asset) {
                return asset.id == state.selectedAsset && asset.type == AssetType::Mesh;
            });
            if (ImGui::MenuItem("Export Selected Mesh Asset...", nullptr, false, selectedMeshAsset)) {
                if (state.actions.exportSelectedObj) state.actions.exportSelectedObj();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Select")) {
            if (ImGui::MenuItem("Select None", nullptr, false, state.selectedEntity != 0)) state.selectedEntity = 0;
            if (ImGui::MenuItem("Focus Selected", "F", false, state.selectedEntity != 0)) {
                state.viewport.FocusOnEntity(state.selectedEntity);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Actor")) {
            if (!state.playing) {
                if (ImGui::MenuItem("Empty Actor")) { if (state.actions.createEntity) state.actions.createEntity("Empty"); }
                if (ImGui::MenuItem("Camera")) { if (state.actions.createEntity) state.actions.createEntity("Camera"); }
                ImGui::Separator();
                if (ImGui::MenuItem("Cube")) { if (state.actions.createEntity) state.actions.createEntity("Cube"); }
                if (ImGui::MenuItem("Sphere")) { if (state.actions.createEntity) state.actions.createEntity("Sphere"); }
                if (ImGui::MenuItem("Plane")) { if (state.actions.createEntity) state.actions.createEntity("Plane"); }
                ImGui::Separator();
                if (ImGui::MenuItem("Directional Light")) { if (state.actions.createEntity) state.actions.createEntity("DirectionalLight"); }
                if (ImGui::MenuItem("Point Light")) { if (state.actions.createEntity) state.actions.createEntity("PointLight"); }
                if (ImGui::MenuItem("Spot Light")) { if (state.actions.createEntity) state.actions.createEntity("SpotLight"); }
                if (ImGui::MenuItem("Rect Light")) { if (state.actions.createEntity) state.actions.createEntity("RectLight"); }
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("About Transdersal Engine")) { if (state.actions.showAbout) state.actions.showAbout(); }
            ImGui::EndMenu();
        }

        // Right-aligned Project / Scene badge
        char projBadge[256]{};
        std::snprintf(projBadge, sizeof(projBadge), "%s  -  %s%s",
            state.project.name.c_str(),
            state.project.scene.name.c_str(),
            (state.sceneDirty || state.materialDirty) ? " *" : "");
        const float badgeW = ImGui::CalcTextSize(projBadge).x + 16.0f * scale;
        if (ImGui::GetWindowWidth() > badgeW + 260.0f * scale) {
            ImGui::SameLine(ImGui::GetWindowWidth() - badgeW);
            ImGui::TextColored((state.sceneDirty || state.materialDirty) ? TransdersalColors::kWarning : TransdersalColors::kTextSub, "%s", projBadge);
        }

        menuH = ImGui::GetWindowHeight();
        ImGui::EndMainMenuBar();
    }

    // Transdersal editor toolbar
    const float toolbarH = 40.0f * scale;
    ImGui::SetNextWindowPos(ImVec2(0.0f, menuH));
    ImGui::SetNextWindowSize(ImVec2(width, toolbarH));
    const ImGuiWindowFlags tbFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, TransdersalColors::kHeaderBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * scale, 6.0f * scale));
    ImGui::Begin("##TransdersalMainToolbar", nullptr, tbFlags);

    // A material document tab shows material tools instead of level tools.
    if (!state.activeMaterialDocument.empty()) {
        if (AccentButton("Save Material")) { if (state.actions.saveMaterial) state.actions.saveMaterial(); }
        ImGui::SameLine();
        if (ImGui::Button("Save All")) { if (state.actions.saveAll) state.actions.saveAll(); }
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        const std::string materialKey = state.hasEditingMaterial ? state.editingMaterialRelPath.generic_string() : std::string{};
        const bool canUndoMaterial = state.history.CanUndo(materialKey);
        const bool canRedoMaterial = state.history.CanRedo(materialKey);
        if (!canUndoMaterial) ImGui::BeginDisabled();
        if (ImGui::Button("Undo")) { if (state.actions.undo) state.actions.undo(); }
        if (!canUndoMaterial) ImGui::EndDisabled();
        ImGui::SameLine();
        if (!canRedoMaterial) ImGui::BeginDisabled();
        if (ImGui::Button("Redo")) { if (state.actions.redo) state.actions.redo(); }
        if (!canRedoMaterial) ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        if (state.hasEditingMaterial) {
            ImGui::TextColored(state.materialDirty ? TransdersalColors::kWarning : TransdersalColors::kTextSub,
                "%s%s", state.editingMaterial.name.c_str(), state.materialDirty ? "  (Unsaved)" : "  (Saved)");
            ImGui::SameLine();
            ImGui::TextDisabled("%s", state.editingMaterialRelPath.generic_string().c_str());
            ImGui::SameLine();
        }
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        if (ImGui::Button("Level")) {
            state.activeMaterialDocument.clear();
            if (state.materialGraphPanel) state.materialGraphPanel->SyncFromMaterial();
        }
        ImGui::SameLine();
        if (ImGui::Button("Close Material Tab")) {
            if (state.actions.closeMaterial) state.actions.closeMaterial(state.activeMaterialDocument);
        }

        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        outTopOffset = menuH + toolbarH;
        return;
    }

    if (ImGui::Button("Save")) { if (state.actions.saveScene) state.actions.saveScene(); }
    ImGui::SameLine();
    if (ImGui::Button("Save All")) { if (state.actions.saveAll) state.actions.saveAll(); }
    ImGui::SameLine();
    if (!state.playing) {
        if (AccentButton("+ Add")) ImGui::OpenPopup("ToolbarAddActor");
        if (ImGui::BeginPopup("ToolbarAddActor")) {
            if (ImGui::MenuItem("Cube")) { if (state.actions.createEntity) state.actions.createEntity("Cube"); }
            if (ImGui::MenuItem("Sphere")) { if (state.actions.createEntity) state.actions.createEntity("Sphere"); }
            if (ImGui::MenuItem("Plane")) { if (state.actions.createEntity) state.actions.createEntity("Plane"); }
            ImGui::Separator();
            if (ImGui::MenuItem("Empty Actor")) { if (state.actions.createEntity) state.actions.createEntity("Empty"); }
            if (ImGui::MenuItem("Camera")) { if (state.actions.createEntity) state.actions.createEntity("Camera"); }
            ImGui::Separator();
            if (ImGui::MenuItem("Directional Light")) { if (state.actions.createEntity) state.actions.createEntity("DirectionalLight"); }
            if (ImGui::MenuItem("Point Light")) { if (state.actions.createEntity) state.actions.createEntity("PointLight"); }
            if (ImGui::MenuItem("Spot Light")) { if (state.actions.createEntity) state.actions.createEntity("SpotLight"); }
            if (ImGui::MenuItem("Rect Light")) { if (state.actions.createEntity) state.actions.createEntity("RectLight"); }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
    }
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    const std::string historyMaterialKey = state.hasEditingMaterial ? state.editingMaterialRelPath.generic_string() : std::string{};
    const bool canUndo = state.history.CanUndo(historyMaterialKey);
    const bool canRedo = state.history.CanRedo(historyMaterialKey);
    if (!canUndo) ImGui::BeginDisabled();
    if (ImGui::Button("Undo")) { if (state.actions.undo) state.actions.undo(); }
    if (!canUndo) ImGui::EndDisabled();
    ImGui::SameLine();

    if (!canRedo) ImGui::BeginDisabled();
    if (ImGui::Button("Redo")) { if (state.actions.redo) state.actions.redo(); }
    if (!canRedo) ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    // Gizmo Mode buttons
    auto gizmoBtn = [&](const char* lbl, Graphics::GizmoMode m) {
        const bool active = (state.viewport.GetGizmoMode() == m);
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, TransdersalColors::kAccent);
        if (ImGui::Button(lbl)) state.viewport.SetGizmoMode(m);
        if (active) ImGui::PopStyleColor();
    };
    gizmoBtn("Move (W)", Graphics::GizmoMode::Translate);
    ImGui::SameLine();
    gizmoBtn("Rotate (E)", Graphics::GizmoMode::Rotate);
    ImGui::SameLine();
    gizmoBtn("Scale (R)", Graphics::GizmoMode::Scale);
    ImGui::SameLine();

    const bool localSpace = (state.viewport.GetGizmoSpace() == Graphics::GizmoSpace::Local);
    if (ImGui::Button(localSpace ? "Local" : "World")) {
        state.viewport.SetGizmoSpace(localSpace ? Graphics::GizmoSpace::World : Graphics::GizmoSpace::Local);
    }
    ImGui::SameLine();

    auto ro = state.viewport.RenderOptions();
    if (ro.snapTranslate) ImGui::PushStyleColor(ImGuiCol_Button, TransdersalColors::kAccent);
    if (ImGui::Button("Snap")) {
        ro.snapTranslate = !ro.snapTranslate;
        ro.snapRotate = ro.snapTranslate;
        ro.snapScale = ro.snapTranslate;
        state.viewport.SetRenderOptions(ro);
    }
    if (ro.snapTranslate) ImGui::PopStyleColor();

    // Center Play/Stop button (Transdersal signature green/red button)
    const float playW = 92.0f * scale;
    const float centerX = (width - playW) * 0.5f;
    if (centerX > ImGui::GetCursorPosX() + 16.0f) {
        ImGui::SameLine(centerX);
    } else {
        ImGui::SameLine();
    }
    ImGui::PushStyleColor(ImGuiCol_Button, state.playing ? TransdersalColors::kStopRed : TransdersalColors::kPlayGreen);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, state.playing ? ImVec4(0.92f, 0.36f, 0.34f, 1.0f) : ImVec4(0.28f, 0.80f, 0.48f, 1.0f));
    if (ImGui::Button(state.playing ? "STOP" : "PLAY", ImVec2(playW, 0.0f))) {
        if (state.actions.togglePlay) state.actions.togglePlay();
    }
    ImGui::PopStyleColor(2);

    // Right: Quality Preset quick selector
    const char* presetNames[] = {"Low", "Medium", "High", "Ultra"};
    const float rightW = 130.0f * scale;
    if (width - rightW - 12.0f * scale > ImGui::GetCursorPosX() + 20.0f) {
        ImGui::SameLine(width - rightW - 12.0f * scale);
        int pIdx = static_cast<int>(ro.preset);
        ImGui::SetNextItemWidth(rightW);
        if (ImGui::Combo("##ToolbarPreset", &pIdx, presetNames, 4)) {
            state.viewport.ApplyPreset(static_cast<Graphics::QualityPreset>(pIdx));
        }
    }

    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    outTopOffset = menuH + toolbarH;
}

void DrawStatusBarAndToasts(EditorState& state, float width, float height, float& outBottomOffset) {
    const float scale = state.host.Fonts().scale;
    const float barH = 26.0f * scale;
    outBottomOffset = barH;

    ImGui::SetNextWindowPos(ImVec2(0.0f, height - barH));
    ImGui::SetNextWindowSize(ImVec2(width, barH));
    const ImGuiWindowFlags sbFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, TransdersalColors::kCanvasBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * scale, 4.0f * scale));
    ImGui::Begin("##TransdersalStatusBar", nullptr, sbFlags);

    const std::string statusUtf8 = ToUtf8(state.status);
    ImGui::TextColored(state.statusIsError ? TransdersalColors::kError : TransdersalColors::kTextSub, "%s",
        statusUtf8.empty() ? "Ready" : statusUtf8.c_str());

    if (state.playing) {
        const auto phys = state.simulation.GetPhysicsStats();
        ImGui::SameLine();
        ImGui::TextColored(TransdersalColors::kPlayGreen, "  |  Box3D: %d Bodies, %d Contacts, %zu Triggers",
            phys.bodyCount, phys.contactCount, state.simulation.ActiveTriggerCount());
    }

    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // Non-blocking Toasts (bottom-right)
    const auto now = std::chrono::steady_clock::now();
    state.toasts.erase(std::remove_if(state.toasts.begin(), state.toasts.end(),
        [&](const ToastItem& t) { return now >= t.expiresAt; }), state.toasts.end());

    float toastY = height - barH - 12.0f * scale;
    for (int i = static_cast<int>(state.toasts.size()) - 1; i >= 0; --i) {
        const auto& t = state.toasts[i];
        const std::string txt = ToUtf8(t.text);
        const float tw = (std::min)(420.0f * scale, (std::max)(200.0f * scale, ImGui::CalcTextSize(txt.c_str()).x + 28.0f * scale));
        const float th = 32.0f * scale;
        toastY -= th;

        ImGui::SetNextWindowPos(ImVec2(width - tw - 14.0f * scale, toastY));
        ImGui::SetNextWindowSize(ImVec2(tw, th));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.13f, 0.13f, 0.14f, 0.96f));
        ImGui::PushStyleColor(ImGuiCol_Border, t.severity == 2 ? TransdersalColors::kError : (t.severity == 1 ? TransdersalColors::kWarning : TransdersalColors::kAccent));
        char wid[32]{};
        std::snprintf(wid, sizeof(wid), "##Toast%d", i);
        ImGui::Begin(wid, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
        ImGui::TextColored(t.severity == 2 ? TransdersalColors::kError : (t.severity == 1 ? TransdersalColors::kWarning : TransdersalColors::kText), "%s", txt.c_str());
        ImGui::End();
        ImGui::PopStyleColor(2);
        toastY -= 6.0f * scale;
    }
}

// Full-area material document: base parameters on the left, graph and preview
// on the right. Opened by double-clicking a .tmat in the Content Browser.
void DrawMaterialDocument(EditorState& state, int x, int y, int width, int height) {
    const float scale = state.host.Fonts().scale;
    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(x), static_cast<float>(y)));
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(width), static_cast<float>(height)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f * scale, 4.0f * scale));
    ImGui::Begin("##MaterialDocument", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse);

    const float detailsWidth = (std::clamp)(310.0f * scale, 250.0f,
        (std::max)(250.0f, static_cast<float>(width) * 0.30f));
    if (ImGui::Button(state.materialParametersVisible ? "<<" : ">>", ImVec2(24.0f * scale, 0.0f))) {
        state.materialParametersVisible = !state.materialParametersVisible;
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(state.materialParametersVisible ? "Hide material parameters" : "Show material parameters");
    }
    ImGui::SameLine();
    if (state.materialParametersVisible) {
        ImGui::BeginChild("##MaterialDocumentDetails", ImVec2(detailsWidth, 0.0f), true);
        DrawMaterialEditorPanel(state);
        ImGui::EndChild();
        ImGui::SameLine();
    }
    ImGui::BeginChild("##MaterialDocumentGraph", ImVec2(0.0f, 0.0f), false);
    if (state.materialGraphPanel) state.materialGraphPanel->DrawEmbedded();
    else ImGui::TextDisabled("Material editor unavailable.");
    ImGui::EndChild();

    ImGui::End();
    ImGui::PopStyleVar();
}

// Document tab strip above the dock layout: LEVEL is the fixed, non-closable
// main tab, every open .tmat gets its own closable tab (Unreal style).
void DrawWorkspaceDocumentTabs(EditorState& state, int x, int y, int width, float height) {
    const float scale = state.host.Fonts().scale;
    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(x), static_cast<float>(y)));
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(width), height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f * scale, 3.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.0f, 1.0f));
    ImGui::Begin("##WorkspaceDocumentTabs", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);

    const bool selectLevel = state.pendingLevelDocumentTab;
    const bool selectProjectSettings = state.pendingProjectSettingsTab;
    const std::string selectMaterial = state.pendingMaterialDocumentTab;
    state.pendingLevelDocumentTab = false;
    state.pendingProjectSettingsTab = false;
    state.pendingMaterialDocumentTab.clear();

    std::string closeRequest;
    if (ImGui::BeginTabBar("##OpenDocuments", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_FittingPolicyScroll)) {
        if (ImGui::BeginTabItem("LEVEL", nullptr, selectLevel ? ImGuiTabItemFlags_SetSelected : 0)) {
            if (!state.activeMaterialDocument.empty()) {
                state.activeMaterialDocument.clear();
                if (state.materialGraphPanel) state.materialGraphPanel->SyncFromMaterial();
            }
            state.projectSettingsTabActive = false;
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("PROJECT SETTINGS", nullptr,
                selectProjectSettings ? ImGuiTabItemFlags_SetSelected : 0)) {
            state.activeMaterialDocument.clear();
            state.projectSettingsTabActive = true;
            ImGui::EndTabItem();
        }
        for (auto& document : state.openMaterialDocuments) {
            const std::string path = document.relativePath.generic_string();
            const std::string label = document.relativePath.filename().string() +
                (document.dirty ? " *" : "") + "##" + path;
            const bool active = state.activeMaterialDocument == path;
            bool open = true;
            if (ImGui::BeginTabItem(label.c_str(), &open, selectMaterial == path ? ImGuiTabItemFlags_SetSelected : 0)) {
                if (!active && state.actions.openMaterial) state.actions.openMaterial(path);
                ImGui::EndTabItem();
            }
            if (!open) closeRequest = path;
        }
        ImGui::EndTabBar();
    }

    ImGui::End();
    ImGui::PopStyleVar(2);

    if (!closeRequest.empty()) {
        if (state.actions.closeMaterial) state.actions.closeMaterial(closeRequest);
        if (state.activeMaterialDocument == closeRequest) {
            state.activeMaterialDocument.clear();
            if (!state.openMaterialDocuments.empty()) {
                const std::string next = state.openMaterialDocuments.back().relativePath.generic_string();
                state.activeMaterialDocument = next;
                state.pendingMaterialDocumentTab = next;
            } else {
                state.pendingLevelDocumentTab = true;
            }
        }
    }
}

void DrawWorkspace(EditorState& state, int x, int y, int width, int height) {
    const float scale = state.host.Fonts().scale;
    const float tabsHeight = ImGui::GetFrameHeight() + 8.0f * scale;
    DrawWorkspaceDocumentTabs(state, x, y, width, tabsHeight);

    const int contentY = y + static_cast<int>(tabsHeight);
    const int contentH = (std::max)(80, height - static_cast<int>(tabsHeight));

    // A .tmat tab replaces the whole workspace area, like Unreal's document tabs.
    if (!state.activeMaterialDocument.empty()) {
        const bool stillOpen = std::any_of(state.openMaterialDocuments.begin(), state.openMaterialDocuments.end(),
            [&](const OpenMaterialDocument& document) {
                return document.relativePath.generic_string() == state.activeMaterialDocument;
            });
        if (!stillOpen) {
            state.activeMaterialDocument.clear();
            state.pendingLevelDocumentTab = true;
        } else {
            DrawMaterialDocument(state, x, contentY, width, contentH);
            return;
        }
    }

    // PROJECT SETTINGS tab replaces the whole workspace area.
    if (state.projectSettingsTabActive) {
        ProjectSettings::DrawProjectSettingsPanel(state);
        return;
    }

    const RECT ws{x, contentY, x + (std::max)(200, width), contentY + (std::max)(140, contentH)};
    state.windowManager.ComputeLayout(ws, state.theme.metrics);

    const auto& leaves = state.windowManager.VisibleLeaves();

    const ImGuiWindowFlags dockFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus;

    for (std::size_t li = 0; li < leaves.size(); ++li) {
        DockNode* leaf = leaves[li];
        if (!leaf) continue;

        const float bx = static_cast<float>(leaf->bounds.left);
        const float by = static_cast<float>(leaf->bounds.top);
        const float bw = static_cast<float>((std::max)(40L, leaf->bounds.right - leaf->bounds.left));
        const float bh = static_cast<float>((std::max)(40L, leaf->bounds.bottom - leaf->bounds.top));

        ImGui::SetNextWindowPos(ImVec2(bx, by));
        ImGui::SetNextWindowSize(ImVec2(bw, bh));

        char winId[64]{};
        std::snprintf(winId, sizeof(winId), "##DockLeaf_%zu", li);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f * scale, 4.0f * scale));
        ImGui::Begin(winId, nullptr, dockFlags);

        // Transdersal-style Tab Strip for docked panels in this leaf
        if (ImGui::BeginTabBar("##LeafTabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
            for (PanelId pid : leaf->tabs) {
                const auto& desc = state.windowManager.Descriptor(pid);
                if (!desc.visible || desc.isFloating) continue;
                const std::string title = ToUtf8(desc.title);
                bool open = true;
                bool* openPtr = desc.canClose ? &open : nullptr;
                const ImGuiTabItemFlags tFlags = (leaf->activeTab == pid) ? ImGuiTabItemFlags_SetSelected : 0;
                if (ImGui::BeginTabItem(title.c_str(), openPtr, tFlags)) {
                    if (leaf->activeTab != pid && ImGui::IsItemClicked()) {
                        leaf->activeTab = pid;
                        state.windowManager.SetFocusedPanel(pid);
                    }
                    ImGui::EndTabItem();
                }
                if (ImGui::IsItemClicked()) {
                    leaf->activeTab = pid;
                    state.windowManager.SetFocusedPanel(pid);
                }
                if (ImGui::BeginPopupContextItem()) {
                    if (desc.canFloat && ImGui::MenuItem("Float Window")) {
                        if (state.actions.floatPanel) state.actions.floatPanel(pid);
                    }
                    if (desc.canClose && ImGui::MenuItem("Close Tab")) {
                        if (state.actions.togglePanel) state.actions.togglePanel(pid);
                    }
                    ImGui::EndPopup();
                }
                if (openPtr && !open) {
                    if (state.actions.togglePanel) state.actions.togglePanel(pid);
                }
            }
            ImGui::EndTabBar();
        }

        ImGui::BeginChild("##LeafContent", ImVec2(0.0f, 0.0f), false,
            leaf->activeTab == PanelId::Viewport ? (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) : 0);
        DrawPanelContent(leaf->activeTab, state);
        ImGui::EndChild();

        ImGui::End();
        ImGui::PopStyleVar();
    }

    // Splitter handles rendered and dragged via ImGui invisible buttons
    for (std::size_t si = 0; si < state.windowManager.Splitters().size(); ++si) {
        const auto& sp = state.windowManager.Splitters()[si];
        if (!sp.node) continue;
        const float sx = static_cast<float>(sp.rect.left);
        const float sy = static_cast<float>(sp.rect.top);
        const float sw = static_cast<float>((std::max)(4L, sp.rect.right - sp.rect.left));
        const float sh = static_cast<float>((std::max)(4L, sp.rect.bottom - sp.rect.top));

        ImGui::SetNextWindowPos(ImVec2(sx, sy));
        ImGui::SetNextWindowSize(ImVec2(sw, sh));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.0f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, TransdersalColors::kCanvasBg);
        char spId[48]{};
        std::snprintf(spId, sizeof(spId), "##Splitter_%zu", si);
        ImGui::Begin(spId, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::InvisibleButton("##SpDrag", ImVec2(sw, sh));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
            ImGui::SetMouseCursor(sp.vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
        }
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            const ImVec2 delta = ImGui::GetIO().MouseDelta;
            const RECT& nb = sp.node->bounds;
            if (sp.vertical) {
                const float totalW = static_cast<float>((std::max)(1L, nb.right - nb.left));
                sp.node->ratio = (std::clamp)(sp.node->ratio + delta.x / totalW, 0.12f, 0.88f);
            } else {
                const float totalH = static_cast<float>((std::max)(1L, nb.bottom - nb.top));
                sp.node->ratio = (std::clamp)(sp.node->ratio + delta.y / totalH, 0.12f, 0.88f);
            }
        }
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
    }
}

void DrawFloatingPanelContent(FloatingHostWindow& host, EditorState& state, float width, float height) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("##FloatingHost", nullptr, flags);

    const auto& desc = state.windowManager.Descriptor(host.panelId);
    const std::string title = ToUtf8(desc.title);
    ImGui::TextColored(TransdersalColors::kTextSub, "%s", title.c_str());
    ImGui::SameLine(width - 90.0f * state.host.Fonts().scale);
    if (ImGui::SmallButton("Dock Back")) {
        state.windowManager.DockBackFromFloat(host.panelId, DockZone::Right);
        if (state.actions.syncAllFloatingHosts) state.actions.syncAllFloatingHosts();
    }
    ImGui::Separator();

    ImGui::BeginChild("##FloatBody", ImVec2(0.0f, 0.0f), false);
    DrawPanelContent(host.panelId, state);
    ImGui::EndChild();
    ImGui::End();
}

} // namespace Panels

class Editor {
public:
    int Run(HINSTANCE instance, int showCommand, const wchar_t* cmdLineProject = nullptr) {
        state_.instance = instance;
        if (cmdLineProject && *cmdLineProject) {
            state_.cmdLineProject = cmdLineProject;
        }
        state_.recentProjects = ProjectManager::LoadRecentProjects();
        state_.hubPreferences = ProjectManager::LoadHubPreferences();
        state_.hubViewMode = state_.hubPreferences.viewMode;
        state_.hubSortMode = state_.hubPreferences.sortMode;

        // Initialize the plugin infrastructure (discover + load plugins).
        state_.pluginManager.SetPluginDirectories(
            std::filesystem::current_path() / "Plugins",
            state_.project.rootPath.empty()
                ? std::filesystem::path{}
                : state_.project.rootPath / "Plugins");
        state_.pluginManager.DiscoverPlugins(TransdersalCoreVersion());
        state_.pluginManager.LoadAll();

        const std::filesystem::path defaultHubFolder = state_.hubPreferences.defaultProjectFolder.empty()
            ? std::filesystem::current_path() / "Projects"
            : state_.hubPreferences.defaultProjectFolder;
        std::snprintf(state_.hubFolderBuf.data(), state_.hubFolderBuf.size(), "%s",
            ToUtf8(defaultHubFolder.wstring()).c_str());
        std::snprintf(state_.hubDefaultFolderBuf.data(), state_.hubDefaultFolderBuf.size(), "%s",
            ToUtf8(defaultHubFolder.wstring()).c_str());

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.hInstance = instance;
        wc.lpfnWndProc = WindowProc;
        wc.lpszClassName = kWindowClass;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.style = CS_DBLCLKS;
        wc.hIcon = ImGuiHost::LoadEngineIcon(32);
        wc.hIconSm = ImGuiHost::LoadEngineIcon(16);
        if (!RegisterClassExW(&wc)) return 1;

        WNDCLASSEXW fwc{};
        fwc.cbSize = sizeof(fwc);
        fwc.hInstance = instance;
        fwc.lpfnWndProc = FloatingProc;
        fwc.lpszClassName = kFloatingClass;
        fwc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        fwc.hIcon = wc.hIcon;
        fwc.hIconSm = wc.hIconSm;
        RegisterClassExW(&fwc);

        RECT bounds{0, 0, 1520, 920};
        AdjustWindowRect(&bounds, WS_OVERLAPPEDWINDOW, FALSE);
        state_.window = CreateWindowExW(0, kWindowClass, L"Transdersal Engine - Project Hub",
            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
            CW_USEDEFAULT, CW_USEDEFAULT, bounds.right - bounds.left, bounds.bottom - bounds.top,
            nullptr, nullptr, instance, this);
        if (!state_.window) return 1;
        ApplyDarkTitleBar(state_.window);

        if (wc.hIcon) SendMessageW(state_.window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(wc.hIcon));
        if (wc.hIconSm) SendMessageW(state_.window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(wc.hIconSm));

        ShowWindow(state_.window, showCommand);
        UpdateWindow(state_.window);

        auto lastSimTime = std::chrono::steady_clock::now();
        MSG msg{};
        bool running = true;
        while (running) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    running = false;
                    break;
                }
                if (HandleShortcuts(msg)) continue;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (!running) break;

            if (IsIconic(state_.window)) {
                WaitMessage();
                continue;
            }

            const auto now = std::chrono::steady_clock::now();
            const float dt = std::chrono::duration<float>(now - lastSimTime).count();
            lastSimTime = now;
            if (state_.playing) {
                state_.simulation.Step(dt);
            }

            RenderMainFrame();
            RenderFloatingFrames();
        }
        return static_cast<int>(msg.wParam);
    }

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        Editor* self = reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<Editor*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->state_.window = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        return self ? self->HandleMain(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    static LRESULT CALLBACK FloatingProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        Editor* self = reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<Editor*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        return self ? self->HandleFloating(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    void InitializeActions() {
        auto& a = state_.actions;
        a.newProject = [this]() { PromptNewProject(); };
        a.openProjectDialog = [this]() { OpenProjectViaDialog(); };
        a.openProjectPath = [this](const std::filesystem::path& p) { return OpenProject(p); };
        a.createProject = [this](const std::filesystem::path& folder, const std::string& name) { return CreateNewProject(folder, name); };
        a.saveScene = [this]() { SaveCurrentScene(); };
        a.saveAll = [this]() { SaveAll(); };
        a.saveMaterial = [this]() { SaveActiveMaterial(); };
        a.undo = [this]() { PerformUndo(); };
        a.redo = [this]() { PerformRedo(); };
        a.togglePlay = [this]() { TogglePlay(); };
        a.createEntity = [this](const std::string& kind) { CreateEntityByKind(kind, 0); };
        a.createChildEntity = [this](EntityId parent, const std::string& kind) { CreateEntityByKind(kind, parent); };
        a.duplicateEntity = [this](EntityId id) { DuplicateEntity(id); };
        a.deleteEntity = [this](EntityId id) { DeleteEntity(id); };
        a.importMesh = [this]() { ImportMeshAsset(); };
        a.newMaterial = [this]() { CreateMaterialAsset(1); };
        a.newMaterialTemplate = [this](int templateIndex) { CreateMaterialAsset(templateIndex); };
        a.newScene = [this]() { CreateSceneAsset(); };
        a.openProceduralDialog = [this]() { GenerateProceduralAsset(); };
        a.exportSelectedObj = [this]() { ExportSelectedMesh(); };
        a.openMaterial = [this](const std::string& rel) { OpenMaterialForEdit(rel); };
        a.closeMaterial = [this](const std::string& rel) { return CloseMaterialDocument(rel); };
        a.openScene = [this](const std::string& rel) { SwitchScene(rel); };
        a.openProjectSettings = [this]() {
            if (state_.IsProjectOpen()) {
                state_.pendingProjectSettingsTab = true;
            } else {
                state_.PushToast(L"Open a project before editing settings.", 2);
            }
        };
        a.openScript = [this](const std::string& rel) {
            state_.PushToast(L"Opening script: " + ToWide(rel), 0);
        };
        a.openEditorPreferences = [this]() {
            auto ro = state_.viewport.RenderOptions();
            if (Dialogs::ShowEditorPreferencesDialog(state_.window, ro)) state_.viewport.SetRenderOptions(ro);
        };
        a.showAbout = [this]() {
            const std::wstring summary = L"Transdersal Engine  |  DirectX 11  |  Box3D Physics  |  Dear ImGui + ImGuizmo Editor\r\nCore Version: " +
                ToWide(TransdersalCoreVersion());
            Dialogs::ShowAboutAndLogDialog(state_.window, summary);
        };
        a.requestExit = [this]() { PostMessageW(state_.window, WM_CLOSE, 0, 0); };
        a.togglePanel = [this](PanelId pid) {
            const bool vis = state_.windowManager.Descriptor(pid).visible;
            state_.windowManager.SetPanelVisible(pid, !vis, state_.window, FloatingProc, this);
            SyncFloatingWindows();
        };
        a.floatPanel = [this](PanelId pid) {
            const auto& desc = state_.windowManager.Descriptor(pid);
            state_.windowManager.FloatPanel(pid, desc.floatRect, state_.window, FloatingProc, this);
            SyncFloatingWindows();
        };
        a.syncFloatingHost = [this](PanelId pid) { SyncFloatingWindows(); (void)pid; };
        a.syncAllFloatingHosts = [this]() { SyncFloatingWindows(); };
    }

    LRESULT HandleMain(UINT msg, WPARAM wp, LPARAM lp) {
        if (state_.host.HandleWndProc(state_.window, msg, wp, lp)) return 1;

        switch (msg) {
        case WM_CREATE: {
            const UINT dpi = GetDpiForWindow(state_.window);
            state_.dpi = dpi > 0 ? dpi : 96u;
            state_.theme.Initialize(state_.dpi);
            state_.windowManager.InitializeDefaults(LayoutPreset::Default);
            state_.windowManager.LoadLayouts(WindowManager::DefaultLayoutFilePath(), state_.window, FloatingProc, this);
            // Materials now live in workspace document tabs, so the old docked
            // material panels stay hidden to keep the layout clean.
            state_.windowManager.Descriptor(PanelId::MaterialEditor).visible = false;
            state_.windowManager.Descriptor(PanelId::MaterialGraph).visible = false;

            if (!state_.host.Initialize(state_.window, state_.dpi)) {
                Core::Log::Error("Editor", "Failed to initialize ImGuiHost D3D11.");
                return -1;
            }
            if (!state_.viewport.CreateEmbedded(state_.host.Device(), state_.host.Context(), state_.window)) {
                Core::Log::Error("Editor", "Failed to initialize embedded 3D Viewport.");
            }
            state_.materialGraphPanel = new MaterialGraphPanel(nullptr, &state_);
            InitializeActions();
            return 0;
        }
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) {
                state_.host.Resize(LOWORD(lp), HIWORD(lp));
            }
            return 0;
        case WM_DPICHANGED: {
            const UINT newDpi = HIWORD(wp);
            state_.dpi = newDpi > 0 ? newDpi : 96u;
            state_.theme.Initialize(state_.dpi);
            state_.host.UpdateDpi(state_.dpi);
            const RECT* suggested = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(state_.window, nullptr, suggested->left, suggested->top,
                suggested->right - suggested->left, suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_CLOSE:
            if (!ConfirmSaveIfDirty()) return 0;
            if (state_.playing) {
                state_.simulation.End();
                state_.playing = false;
            }
            state_.windowManager.SaveLayouts(WindowManager::DefaultLayoutFilePath());
            DestroyAllFloatingHosts();
            delete state_.materialGraphPanel;
            state_.materialGraphPanel = nullptr;
            state_.host.Shutdown();
            DestroyWindow(state_.window);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(state_.window, msg, wp, lp);
        }
    }

    LRESULT HandleFloating(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (auto it = state_.floatHosts.find(hwnd); it != state_.floatHosts.end() && it->second) {
            if (it->second->HandleWndProc(hwnd, msg, wp, lp)) return 1;
        }
        switch (msg) {
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) {
                if (auto it = state_.floatHosts.find(hwnd); it != state_.floatHosts.end() && it->second) {
                    it->second->Resize(LOWORD(lp), HIWORD(lp));
                }
            }
            return 0;
        case WM_DPICHANGED: {
            const UINT newDpi = HIWORD(wp);
            if (auto it = state_.floatHosts.find(hwnd); it != state_.floatHosts.end() && it->second) {
                it->second->UpdateDpi(newDpi);
            }
            return 0;
        }
        case WM_CLOSE:
            if (auto* fh = state_.windowManager.FindFloatingByHwnd(hwnd)) {
                state_.windowManager.SetPanelVisible(fh->panelId, false, state_.window, FloatingProc, this);
                SyncFloatingWindows();
            }
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
    }

    void RenderMainFrame() {
        if (!state_.host.IsReady()) return;
        RECT rc{};
        GetClientRect(state_.window, &rc);
        const float w = static_cast<float>((std::max)(1L, rc.right - rc.left));
        const float h = static_cast<float>((std::max)(1L, rc.bottom - rc.top));

        if (!state_.host.BeginFrame()) return;

        // Open a project passed on the command line (e.g. launched from the Hub).
        if (state_.cmdLineProject.has_value() && !state_.IsProjectOpen()) {
            OpenProject(*state_.cmdLineProject);
            state_.cmdLineProject.reset();
        }

        if (!state_.IsProjectOpen()) {
            Panels::DrawProjectHub(state_, w, h);
        } else {
            float topOff = 0.0f, botOff = 0.0f;
            Panels::DrawMainMenuAndToolbar(state_, w, topOff);
            Panels::DrawStatusBarAndToasts(state_, w, h, botOff);
            const int wsX = 2;
            const int wsY = static_cast<int>(topOff) + 2;
            const int wsW = (std::max)(200, static_cast<int>(w) - 4);
            const int wsH = (std::max)(140, static_cast<int>(h - topOff - botOff) - 4);
            Panels::DrawWorkspace(state_, wsX, wsY, wsW, wsH);
        }

        // Plugin Manager panel (standalone ImGui window, toggled from Tools menu).
        if (state_.show_plugin_manager) {
            Panels::DrawPluginManagerPanel(state_.pluginManager, &state_.show_plugin_manager);
        }

        // Project Settings panel is rendered as a document tab via
        // DrawWorkspaceDocumentTabs / DrawWorkspace, not as a standalone window.

        const bool vsync = state_.viewport.RenderOptions().renderer.vsync;
        state_.host.EndFrame(vsync);
    }

    void RenderFloatingFrames() {
        for (const auto& fh : state_.windowManager.FloatingHosts()) {
            if (!fh.hwnd || !IsWindowVisible(fh.hwnd)) continue;
            auto it = state_.floatHosts.find(fh.hwnd);
            if (it == state_.floatHosts.end() || !it->second || !it->second->IsReady()) continue;
            RECT rc{};
            GetClientRect(fh.hwnd, &rc);
            const float w = static_cast<float>((std::max)(1L, rc.right - rc.left));
            const float h = static_cast<float>((std::max)(1L, rc.bottom - rc.top));
            if (it->second->BeginFrame()) {
                auto* mutFh = state_.windowManager.FindFloatingByHwnd(fh.hwnd);
                if (mutFh) Panels::DrawFloatingPanelContent(*mutFh, state_, w, h);
                it->second->EndFrame(true);
            }
        }
    }

    void SyncFloatingWindows() {
        std::vector<HWND> activeHwnds;
        for (const auto& fh : state_.windowManager.FloatingHosts()) {
            if (!fh.hwnd) continue;
            activeHwnds.push_back(fh.hwnd);
            if (state_.floatHosts.find(fh.hwnd) == state_.floatHosts.end()) {
                auto host = std::make_unique<ImGuiHost>();
                const UINT dpi = GetDpiForWindow(fh.hwnd);
                host->Initialize(fh.hwnd, dpi > 0 ? dpi : state_.dpi);
                state_.floatHosts[fh.hwnd] = std::move(host);
            }
        }

        // Destroy any orphaned floatHosts
        for (auto it = state_.floatHosts.begin(); it != state_.floatHosts.end();) {
            HWND h = it->first;
            const bool stillUsed = std::find(activeHwnds.begin(), activeHwnds.end(), h) != activeHwnds.end();
            if (!stillUsed) {
                if (it->second) it->second->Shutdown();
                it = state_.floatHosts.erase(it);
            } else {
                ++it;
            }
        }
    }

    void DestroyAllFloatingHosts() {
        for (auto& [hwnd, host] : state_.floatHosts) {
            if (host) host->Shutdown();
            if (IsWindow(hwnd)) DestroyWindow(hwnd);
        }
        state_.floatHosts.clear();
    }

    bool HandleShortcuts(const MSG& msg) {
        if (msg.message != WM_KEYDOWN) return false;
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (ctrl && msg.wParam == 'S') {
            if (shift) SaveAll();
            else if (!state_.activeMaterialDocument.empty()) SaveActiveMaterial();
            else SaveCurrentScene();
            return true;
        }
        if (ctrl && msg.wParam == 'Z') { PerformUndo(); return true; }
        if (ctrl && msg.wParam == 'Y') { PerformRedo(); return true; }
        if (ctrl && msg.wParam == 'D' && !state_.playing && state_.selectedEntity != 0) {
            DuplicateEntity(state_.selectedEntity);
            return true;
        }

        if (state_.host.IsReady()) {
            ImGui::SetCurrentContext(state_.host.ContextImGui());
            if (ImGui::GetIO().WantTextInput) return false;
        }

        if (!state_.viewportFlyActive) {
            if (msg.wParam == 'W') { state_.viewport.SetGizmoMode(Graphics::GizmoMode::Translate); return true; }
            if (msg.wParam == 'E') { state_.viewport.SetGizmoMode(Graphics::GizmoMode::Rotate); return true; }
            if (msg.wParam == 'R') { state_.viewport.SetGizmoMode(Graphics::GizmoMode::Scale); return true; }
        }
        if (msg.wParam == 'F' && state_.selectedEntity != 0) {
            state_.viewport.FocusOnEntity(state_.selectedEntity);
            return true;
        }
        if (msg.wParam == VK_F2 && !state_.playing && state_.selectedEntity != 0) {
            if (const auto* e = state_.project.scene.Find(state_.selectedEntity)) {
                state_.renamingEntity = e->id;
                std::snprintf(state_.renameEntityBuf.data(), state_.renameEntityBuf.size(), "%s", e->name.c_str());
            }
            return true;
        }
        if (msg.wParam == VK_DELETE && !state_.playing && state_.selectedEntity != 0) {
            DeleteEntity(state_.selectedEntity);
            return true;
        }
        return false;
    }

    void SetStatus(const std::wstring& msg, bool err) {
        state_.status = msg;
        state_.statusIsError = err;
        state_.PushToast(msg, err ? 2 : 0);
    }

    void UpdateWindowTitle() {
        if (!state_.IsProjectOpen()) {
            SetWindowTextW(state_.window, L"Transdersal Engine - Project Hub");
            return;
        }
        const bool anyMaterialDirty = state_.materialDirty || std::any_of(state_.openMaterialDocuments.begin(),
            state_.openMaterialDocuments.end(), [](const OpenMaterialDocument& document) { return document.dirty; });
        const std::wstring title = L"Transdersal Engine  -  " + ToWide(state_.project.name) +
            L"  [" + ToWide(state_.project.scene.name) + L"]" +
            ((state_.sceneDirty || anyMaterialDirty) ? L" *" : L"");
        SetWindowTextW(state_.window, title.c_str());
    }

    bool ConfirmSaveIfDirty() {
        const bool anyMaterialDirty = state_.materialDirty || std::any_of(state_.openMaterialDocuments.begin(),
            state_.openMaterialDocuments.end(), [](const OpenMaterialDocument& document) { return document.dirty; });
        if (!state_.IsProjectOpen() || (!state_.sceneDirty && !anyMaterialDirty)) return true;
        const int res = MessageBoxW(state_.window, L"You have unsaved changes. Save before continuing?",
            L"Unsaved Changes", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (res == IDCANCEL) return false;
        if (res == IDYES) return SaveAll();
        return true;
    }

    void ApplyProjectGraphics() {
        const auto& g = state_.project.graphics;
        if (g.preset == "Low") state_.viewport.ApplyPreset(Graphics::QualityPreset::Low);
        else if (g.preset == "Medium") state_.viewport.ApplyPreset(Graphics::QualityPreset::Medium);
        else if (g.preset == "Ultra") state_.viewport.ApplyPreset(Graphics::QualityPreset::Ultra);
        else state_.viewport.ApplyPreset(Graphics::QualityPreset::High);

        auto opts = state_.viewport.RenderOptions();
        opts.shadows.enabled = g.shadowsEnabled;
        opts.shadows.resolution = g.shadowResolution;
        opts.shadows.cascadeCount = g.cascadeCount;
        opts.shadows.shadowDistance = g.shadowDistance;
        opts.shadows.localShadowsEnabled = g.localShadowsEnabled;
        opts.ao.enabled = g.aoEnabled;
        opts.ao.halfResolution = g.aoHalfResolution;
        opts.ao.sampleCount = g.aoSampleCount;
        opts.ao.radius = g.aoRadius;
        opts.ao.intensity = g.aoIntensity;
        opts.post.enabled = g.postEnabled;
        opts.post.bloomEnabled = g.bloomEnabled;
        opts.post.bloomIntensity = g.bloomIntensity;
        opts.post.bloomThreshold = g.bloomThreshold;
        opts.post.autoExposure = g.autoExposure;
        opts.post.exposure = g.exposure;
        opts.post.contrast = g.contrast;
        opts.post.saturation = g.saturation;
        opts.post.vignetteIntensity = g.vignetteIntensity;
        opts.post.sharpening = g.sharpening;
        opts.renderer.renderScale = g.renderScale;
        opts.renderer.vsync = g.vsync;
        state_.viewport.SetRenderOptions(opts);
    }

    // Wire Project Settings onChanged callbacks to live engine subsystems.
    // Called after a project is opened or created, once settings are registered.
    void WireProjectSettingsCallbacks() {
        auto* reg = &Transdersal::ProjectSettings::GetGlobalSettingsRegistry();
        auto& mgr = state_.project.settings;

        std::function<void()> applyGraphics;
        applyGraphics = [&]() {
            auto opts = state_.viewport.RenderOptions();
            auto gv = [&](const std::string& id) -> Transdersal::ProjectSettings::SettingValue {
                Transdersal::ProjectSettings::SettingValue v;
                mgr.Get(id, v);
                return v;
            };
            std::string preset = gv("rendering.preset").asString();
            if (preset == "Low") state_.viewport.ApplyPreset(Graphics::QualityPreset::Low);
            else if (preset == "Medium") state_.viewport.ApplyPreset(Graphics::QualityPreset::Medium);
            else if (preset == "Ultra") state_.viewport.ApplyPreset(Graphics::QualityPreset::Ultra);
            else state_.viewport.ApplyPreset(Graphics::QualityPreset::High);
            opts.shadows.enabled = gv("rendering.shadows_enabled").asBool();
            opts.shadows.resolution = gv("rendering.shadow_resolution").asInt();
            opts.shadows.cascadeCount = gv("rendering.cascade_count").asInt();
            opts.shadows.shadowDistance = gv("rendering.shadow_distance").asFloat();
            opts.ao.enabled = gv("rendering.ao_enabled").asBool();
            opts.ao.radius = gv("rendering.ao_radius").asFloat();
            opts.ao.intensity = gv("rendering.ao_intensity").asFloat();
            opts.post.enabled = gv("rendering.post_enabled").asBool();
            opts.post.bloomEnabled = gv("rendering.bloom_enabled").asBool();
            opts.post.autoExposure = gv("rendering.auto_exposure").asBool();
            opts.renderer.renderScale = gv("rendering.render_scale").asFloat();
            opts.renderer.vsync = gv("rendering.vsync").asBool();
            state_.viewport.SetRenderOptions(opts);
        };

        auto regCB = [&](const std::string& id) {
            if (auto* desc = reg->Find(id)) {
                desc->onChanged = [applyGraphics](const Transdersal::ProjectSettings::SettingValue& val) {
                    (void)val; // value already applied to mgr.currentValue by Set()
                    applyGraphics();
                };
            }
        };

        // Rendering callbacks
        for (const auto& id : {
                "rendering.preset", "rendering.vsync",
                "rendering.shadows_enabled", "rendering.shadow_resolution",
                "rendering.cascade_count", "rendering.shadow_distance",
                "rendering.ao_enabled", "rendering.ao_radius",
                "rendering.ao_intensity", "rendering.post_enabled",
                "rendering.bloom_enabled", "rendering.auto_exposure",
                "rendering.render_scale"}) {
            regCB(id);
        }

        // Physics gravity
        if (auto* desc = reg->Find("physics.gravity")) {
            desc->onChanged = [&](const Transdersal::ProjectSettings::SettingValue& val) {
                state_.simulation.SetGravity(val.asFloat());
            };
        }

        // Apply initial values from settings to subsystems
        applyGraphics();
    }

    bool OpenProject(const std::filesystem::path& manifest) {
        if (!ConfirmSaveIfDirty()) return false;
        Project loaded;
        std::string err;
        if (!ProjectManager::Open(manifest, loaded, &err)) {
            SetStatus(ToWide(err), true);
            return false;
        }
        state_.project = std::move(loaded);
        state_.recentProjects = ProjectManager::LoadRecentProjects();
        state_.history.Clear();
        state_.openMaterialDocuments.clear();
        state_.activeMaterialDocument.clear();
        state_.pendingMaterialDocumentTab.clear();
        state_.pendingLevelDocumentTab = true;
        state_.sceneDirty = false;
        state_.materialDirty = false;
        state_.hasEditingMaterial = false;
        state_.editingMaterialRelPath.clear();
        state_.selectedEntity = state_.project.scene.entities.empty() ? 0 : state_.project.scene.entities.front().id;
        state_.viewport.SetProjectRoot(state_.project.rootPath);
        state_.viewport.InvalidateAssetCaches();
        ApplyProjectGraphics();
        WireProjectSettingsCallbacks();
        UpdateWindowTitle();
        SetStatus(L"Opened project: " + ToWide(state_.project.name), false);
        return true;
    }

    bool CreateNewProject(const std::filesystem::path& folder, const std::string& name) {
        Project created;
        std::string err;
        if (!ProjectManager::Create(folder / ToWide(name), created, &err)) {
            SetStatus(ToWide(err), true);
            return false;
        }
        state_.project = std::move(created);
        state_.recentProjects = ProjectManager::LoadRecentProjects();
        state_.history.Clear();
        state_.openMaterialDocuments.clear();
        state_.activeMaterialDocument.clear();
        state_.pendingMaterialDocumentTab.clear();
        state_.pendingLevelDocumentTab = true;
        state_.sceneDirty = false;
        state_.materialDirty = false;
        state_.hasEditingMaterial = false;
        state_.editingMaterialRelPath.clear();
        state_.selectedEntity = state_.project.scene.entities.empty() ? 0 : state_.project.scene.entities.front().id;
        state_.viewport.SetProjectRoot(state_.project.rootPath);
        state_.viewport.InvalidateAssetCaches();
        ApplyProjectGraphics();
        WireProjectSettingsCallbacks();
        UpdateWindowTitle();
        SetStatus(L"Created project: " + ToWide(state_.project.name), false);
        return true;
    }

    void PromptNewProject() {
        if (!ConfirmSaveIfDirty()) return;
        std::filesystem::path folder;
        if (!Dialogs::BrowseForFolder(state_.window, folder)) return;
        std::wstring wname = L"NewGame";
        if (!Dialogs::PromptText(state_.window, L"New Project", L"Project Name:", wname) || wname.empty()) return;
        CreateNewProject(folder, ToUtf8(wname));
    }

    void OpenProjectViaDialog() {
        std::filesystem::path p;
        if (BrowseFile(state_.window, L"Transdersal Project (*.tprojects)\0*.tprojects\0", L"Open Project", false, L"tprojects", p)) {
            OpenProject(p);
        }
    }

    void SaveCurrentScene() {
        if (!state_.IsProjectOpen()) return;
        std::string err;
        if (ProjectManager::SaveActiveScene(state_.project, &err)) {
            state_.sceneDirty = false;
            UpdateWindowTitle();
            SetStatus(L"Saved scene.", false);
        } else {
            SetStatus(ToWide(err), true);
        }
    }

    void SaveActiveMaterial() {
        if (!state_.IsProjectOpen() || !state_.hasEditingMaterial) return;
        StoreActiveMaterialDocument();
        const auto key = state_.editingMaterialRelPath.lexically_normal();
        auto document = std::find_if(state_.openMaterialDocuments.begin(), state_.openMaterialDocuments.end(),
            [&](const OpenMaterialDocument& item) { return item.relativePath.lexically_normal() == key; });
        if (document == state_.openMaterialDocuments.end()) return;
        std::string err;
        if (!Assets::MaterialIO::Save(state_.project.rootPath / document->relativePath, document->material, &err)) {
            SetStatus(ToWide(err), true);
            return;
        }
        document->dirty = false;
        state_.materialDirty = false;
        UpdateWindowTitle();
        SetStatus(L"Saved material: " + ToWide(document->relativePath.filename().string()), false);
        state_.PushToast(L"Material saved.", 0);
    }

    bool SaveAll() {
        if (!state_.IsProjectOpen()) return false;
        std::string err;
        if (!ProjectManager::SaveActiveScene(state_.project, &err)) {
            SetStatus(ToWide(err), true);
            return false;
        }
        StoreActiveMaterialDocument();
        for (auto& document : state_.openMaterialDocuments) {
            if (!document.dirty) continue;
            if (!Assets::MaterialIO::Save(state_.project.rootPath / document.relativePath, document.material, &err)) {
                SetStatus(ToWide(err), true);
                return false;
            }
            document.dirty = false;
            if (state_.hasEditingMaterial && document.relativePath.lexically_normal() == state_.editingMaterialRelPath.lexically_normal())
                state_.materialDirty = false;
        }
        const auto cur = state_.viewport.RenderOptions();
        auto& g = state_.project.graphics;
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
        if (!ProjectManager::SaveManifest(state_.project, &err)) {
            SetStatus(ToWide(err), true);
            return false;
        }
        state_.sceneDirty = false;
        UpdateWindowTitle();
        SetStatus(L"Saved all changes.", false);
        return true;
    }

    void PerformUndo() {
        if (state_.playing) return;
        EditorUI::UndoKind kind{};
        EntityId sel = state_.selectedEntity;
        if (state_.history.UndoAny(state_.project.scene, sel, state_.editingMaterial, kind,
            state_.editingMaterialRelPath.generic_string())) {
            if (kind == UndoKind::Scene) {
                state_.selectedEntity = sel;
                state_.sceneDirty = true;
            } else {
                state_.materialDirty = true;
                if (state_.materialGraphPanel) state_.materialGraphPanel->SyncFromMaterial();
                state_.viewport.SetMaterialOverride(state_.editingMaterialRelPath.generic_string(), state_.editingMaterial);
                StoreActiveMaterialDocument();
            }
            UpdateWindowTitle();
        }
    }

    void PerformRedo() {
        if (state_.playing) return;
        EditorUI::UndoKind kind{};
        EntityId sel = state_.selectedEntity;
        if (state_.history.RedoAny(state_.project.scene, sel, state_.editingMaterial, kind,
            state_.editingMaterialRelPath.generic_string())) {
            if (kind == UndoKind::Scene) {
                state_.selectedEntity = sel;
                state_.sceneDirty = true;
            } else {
                state_.materialDirty = true;
                if (state_.materialGraphPanel) state_.materialGraphPanel->SyncFromMaterial();
                state_.viewport.SetMaterialOverride(state_.editingMaterialRelPath.generic_string(), state_.editingMaterial);
                StoreActiveMaterialDocument();
            }
            UpdateWindowTitle();
        }
    }

    void TogglePlay() {
        if (!state_.IsProjectOpen()) return;
        if (!state_.playing) {
            state_.simulation.Begin(state_.project.scene);
            state_.playing = true;
            SetStatus(L"Simulation started (Box3D).", false);
        } else {
            state_.simulation.End();
            state_.playing = false;
            SetStatus(L"Simulation stopped; edit scene restored.", false);
        }
    }

    void CreateEntityByKind(const std::string& kind, EntityId parentId) {
        if (state_.playing) return;
        const Gameplay::Scene before = state_.project.scene;
        const EntityId previousSelection = state_.selectedEntity;
        const std::string entityName = kind == "Empty" ? "Empty Actor"
            : kind == "DirectionalLight" ? "Directional Light"
            : kind == "PointLight" ? "Point Light"
            : kind == "SpotLight" ? "Spot Light"
            : kind == "RectLight" ? "Rect Light" : kind;
        auto& e = state_.project.scene.CreateEntity(entityName, parentId);
        e.transform.location = {0.0f, 1.0f, 0.0f};
        if (kind == "Cube" || kind == "Sphere" || kind == "Plane") {
            Gameplay::Component sm{};
            sm.type = Gameplay::ComponentType::StaticMesh;
            sm.primitive = (kind == "Sphere") ? Gameplay::PrimitiveType::Sphere
                : ((kind == "Plane") ? Gameplay::PrimitiveType::Plane : Gameplay::PrimitiveType::Cube);
            state_.project.scene.AddComponent(e.id, sm);
        } else if (kind == "PointLight" || kind == "SpotLight" || kind == "DirectionalLight" || kind == "RectLight") {
            Gameplay::Component l{};
            l.type = Gameplay::ComponentType::Light;
            l.lightType = kind == "DirectionalLight" ? Gameplay::LightType::Directional
                : kind == "SpotLight" ? Gameplay::LightType::Spot
                : kind == "RectLight" ? Gameplay::LightType::Rect : Gameplay::LightType::Point;
            l.intensity = kind == "DirectionalLight" ? 2.0f : 4.0f;
            state_.project.scene.AddComponent(e.id, l);
        } else if (kind == "Camera") {
            Gameplay::Component c{};
            c.type = Gameplay::ComponentType::Camera;
            state_.project.scene.AddComponent(e.id, c);
        }
        state_.selectedEntity = e.id;
        state_.history.RecordChange("Create " + entityName, before, previousSelection, state_.project.scene, e.id);
        state_.sceneDirty = true;
        UpdateWindowTitle();
    }

    void DuplicateEntity(EntityId id) {
        if (state_.playing || id == 0) return;
        const Gameplay::Scene before = state_.project.scene;
        const EntityId dup = state_.project.scene.DuplicateEntity(id);
        if (dup != 0) {
            state_.selectedEntity = dup;
            state_.history.RecordChange("Duplicate Entity", before, id, state_.project.scene, dup);
            state_.sceneDirty = true;
            UpdateWindowTitle();
        }
    }

    void DeleteEntity(EntityId id) {
        if (state_.playing || id == 0) return;
        const Gameplay::Scene before = state_.project.scene;
        if (state_.project.scene.DestroyEntity(id)) {
            state_.selectedEntity = 0;
            state_.history.RecordChange("Delete Entity", before, id, state_.project.scene, 0);
            state_.sceneDirty = true;
            UpdateWindowTitle();
        }
    }

    void ImportMeshAsset() {
        if (!state_.IsProjectOpen()) return;
        std::filesystem::path src;
        if (!BrowseFile(state_.window, L"3D Meshes (*.obj;*.fbx;*.gltf;*.glb)\0*.obj;*.fbx;*.gltf;*.glb\0All Files\0*.*\0",
                L"Import 3D Mesh", false, L"obj", src)) return;
        AssetRecord rec;
        std::string err;
        if (ProjectManager::ImportAsset(state_.project, src, rec, &err)) {
            state_.selectedAsset = rec.id;
            state_.viewport.InvalidateAssetCaches();
            SetStatus(L"Imported mesh: " + ToWide(rec.path.filename().string()), false);
        } else {
            SetStatus(ToWide(err), true);
        }
    }

    Assets::GraphNode AppendMaterialTemplateNode(Assets::MaterialGraph& graph, const char* typeName,
        float x, float y, const char* label = nullptr, const float* params = nullptr, int paramCount = 0) {
        Assets::GraphNode node;
        const auto* descriptor = Assets::FindNodeType(typeName);
        if (!descriptor) return node;
        node = Assets::CreateGraphNode(*descriptor, graph, {x, y});
        if (label) node.label = label;
        if (params) for (int i = 0; i < paramCount && i < 4; ++i) node.params[i] = params[i];
        graph.nodes.push_back(node);
        return node;
    }

    static std::uint64_t MaterialPinId(const Assets::GraphNode& node, const char* name, bool output) {
        const auto& pins = output ? node.outputs : node.inputs;
        for (const auto& pin : pins) {
            if (pin.name == name) return pin.id;
        }
        return 0;
    }

    MaterialData BuildMaterialTemplate(int templateIndex, const std::string& name) {
        MaterialData material;
        material.name = name;
        material.useGraph = true;
        auto& graph = material.graph;
        const Assets::GraphNode output = AppendMaterialTemplateNode(graph, "MaterialOutput", 560.0f, 80.0f);
        const auto connectToOutput = [&](const Assets::GraphNode& source, const char* sourcePin, const char* targetPin) {
            const std::uint64_t outputPin = MaterialPinId(source, sourcePin, true);
            const std::uint64_t inputPin = MaterialPinId(output, targetPin, false);
            if (outputPin == 0 || inputPin == 0) return;
            Assets::ConnectGraphPins(graph, source.id, outputPin, output.id, inputPin);
        };

        if (templateIndex == 0) {
            // Empty: only the output node, ready for the user.
            material.baseColor = {0.5f, 0.5f, 0.5f, 1.0f};
            material.metallic = 0.0f;
            material.roughness = 0.5f;
        } else if (templateIndex == 1) {
            // Default PBR: constant base color plus exposed metallic and roughness.
            const Assets::GraphNode color = AppendMaterialTemplateNode(graph, "ColorConstant", 80.0f, 40.0f);
            const float metallicValue[] = {0.0f};
            const float roughnessValue[] = {0.5f};
            const Assets::GraphNode metallic = AppendMaterialTemplateNode(graph, "ScalarParameter",
                80.0f, 190.0f, "Metallic", metallicValue, 1);
            const Assets::GraphNode roughness = AppendMaterialTemplateNode(graph, "ScalarParameter",
                80.0f, 310.0f, "Roughness", roughnessValue, 1);
            connectToOutput(color, "Color", "Base Color");
            connectToOutput(metallic, "Value", "Metallic");
            connectToOutput(roughness, "Value", "Roughness");
            material.baseColor = {0.8f, 0.8f, 0.8f, 1.0f};
            material.metallic = 0.0f;
            material.roughness = 0.5f;
        } else if (templateIndex == 2) {
            // Textured: texture sample ready to receive a texture, tint and roughness exposed.
            AppendMaterialTemplateNode(graph, "TextureSample", 80.0f, 40.0f);
            const float tintValue[] = {1.0f, 1.0f, 1.0f};
            const float roughnessValue[] = {0.5f};
            const Assets::GraphNode tint = AppendMaterialTemplateNode(graph, "VectorParameter",
                80.0f, 240.0f, "BaseTint", tintValue, 3);
            const Assets::GraphNode roughness = AppendMaterialTemplateNode(graph, "ScalarParameter",
                80.0f, 360.0f, "Roughness", roughnessValue, 1);
            connectToOutput(tint, "Value", "Base Color");
            connectToOutput(roughness, "Value", "Roughness");
            material.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
            material.metallic = 0.0f;
            material.roughness = 0.5f;
        } else {
            // Emissive: constant color drives the emissive channel.
            const float emissiveValue[] = {2.0f, 0.9f, 0.35f, 1.0f};
            const Assets::GraphNode color = AppendMaterialTemplateNode(graph, "ColorConstant",
                80.0f, 40.0f, "Emissive Color", emissiveValue, 4);
            connectToOutput(color, "Color", "Emissive");
            material.baseColor = {0.02f, 0.02f, 0.02f, 1.0f};
            material.metallic = 0.0f;
            material.roughness = 0.4f;
        }
        return material;
    }

    void CreateMaterialAsset(int templateIndex) {
        if (!state_.IsProjectOpen()) return;
        static const wchar_t* kDefaultNames[] = {L"M_NewMaterial", L"M_PBR", L"M_Textured", L"M_Emissive"};
        std::wstring wname = kDefaultNames[(std::clamp)(templateIndex, 0, 3)];
        if (!Dialogs::PromptText(state_.window, L"New Material", L"Material Name:", wname) || wname.empty()) return;
        AssetRecord rec;
        std::string err;
        MaterialData material = BuildMaterialTemplate(templateIndex, ToUtf8(wname));
        const auto templateValidation = Assets::ValidateGraph(material.graph);
        if (!templateValidation.valid) {
            const std::string reason = templateValidation.errors.empty()
                ? std::string("unknown error") : templateValidation.errors.front().message;
            SetStatus(L"Material template is invalid: " + ToWide(reason), true);
            return;
        }
        if (ProjectManager::CreateMaterialAsset(state_.project, ToUtf8(wname), material, rec, &err)) {
            state_.selectedAsset = rec.id;
            OpenMaterialForEdit(rec.path.generic_string());
            SetStatus(L"Created material: " + wname, false);
        } else {
            SetStatus(ToWide(err), true);
        }
    }

    void CreateSceneAsset() {
        if (!state_.IsProjectOpen()) return;
        std::wstring wname = L"NewLevel";
        if (!Dialogs::PromptText(state_.window, L"New Scene", L"Scene Name:", wname) || wname.empty()) return;
        AssetRecord rec;
        std::string err;
        auto starter = Gameplay::CreateStarterScene();
        if (ProjectManager::CreateSceneAsset(state_.project, ToUtf8(wname), starter, rec, &err)) {
            state_.selectedAsset = rec.id;
            SetStatus(L"Created scene: " + wname, false);
        } else {
            SetStatus(ToWide(err), true);
        }
    }

    void GenerateProceduralAsset() {
        if (!state_.IsProjectOpen()) return;
        Dialogs::ProceduralMeshRequest req;
        if (!Dialogs::ShowProceduralMeshDialog(state_.window, req)) return;
        const MeshData mesh = Dialogs::BuildRequestedProceduralMesh(req);
        AssetRecord rec;
        std::string err;
        if (ProjectManager::CreateProceduralMeshAsset(state_.project, req.assetName, mesh, rec, &err)) {
            state_.viewport.InvalidateAssetCaches();
            if (req.spawnInScene && !state_.playing) {
                const Gameplay::Scene before = state_.project.scene;
                auto& e = state_.project.scene.CreateEntity(req.assetName);
                Gameplay::Component sm{};
                sm.type = Gameplay::ComponentType::StaticMesh;
                sm.meshAsset = rec.path.generic_string();
                state_.project.scene.AddComponent(e.id, sm);
                state_.selectedEntity = e.id;
                state_.history.RecordChange("Spawn Procedural Mesh", before, state_.selectedEntity, state_.project.scene, e.id);
                state_.sceneDirty = true;
            }
            SetStatus(L"Generated procedural mesh: " + ToWide(rec.path.filename().string()), false);
        } else {
            SetStatus(ToWide(err), true);
        }
    }

    void ExportSelectedMesh() {
        const AssetRecord* rec = nullptr;
        for (const auto& a : state_.project.assets) {
            if (a.id == state_.selectedAsset) { rec = &a; break; }
        }
        if (!rec || rec->type != AssetType::Mesh) return;
        std::filesystem::path dst;
        if (!BrowseFile(state_.window, L"Wavefront OBJ (*.obj)\0*.obj\0", L"Export Mesh as OBJ", true, L"obj", dst)) return;
        MeshData mesh;
        std::string err;
        if (Assets::MeshIO::ReadTMesh(state_.project.rootPath / rec->path, mesh, &err) &&
            Assets::MeshIO::WriteObj(dst, mesh, &err)) {
            SetStatus(L"Exported OBJ: " + dst.filename().wstring(), false);
        } else {
            SetStatus(ToWide(err), true);
        }
    }

    void StoreActiveMaterialDocument() {
        if (!state_.hasEditingMaterial) return;
        const auto key = state_.editingMaterialRelPath.lexically_normal();
        auto found = std::find_if(state_.openMaterialDocuments.begin(), state_.openMaterialDocuments.end(), [&](const OpenMaterialDocument& document) {
            return document.relativePath.lexically_normal() == key;
        });
        if (found == state_.openMaterialDocuments.end()) {
            state_.openMaterialDocuments.push_back({state_.editingMaterialRelPath, state_.editingMaterial, state_.materialDirty});
        } else {
            found->material = state_.editingMaterial;
            found->dirty = state_.materialDirty;
        }
    }

    void OpenMaterialForEdit(const std::string& relPath) {
        const std::filesystem::path requested = std::filesystem::u8path(relPath).lexically_normal();
        if (state_.hasEditingMaterial && requested == state_.editingMaterialRelPath.lexically_normal()) {
            state_.activeMaterialDocument = requested.generic_string();
            state_.pendingMaterialDocumentTab = state_.activeMaterialDocument;
            state_.pendingLevelDocumentTab = false;
            if (state_.materialGraphPanel) state_.materialGraphPanel->SyncFromMaterial();
            return;
        }

        StoreActiveMaterialDocument();
        auto found = std::find_if(state_.openMaterialDocuments.begin(), state_.openMaterialDocuments.end(), [&](const OpenMaterialDocument& document) {
            return document.relativePath.lexically_normal() == requested;
        });
        if (found == state_.openMaterialDocuments.end()) {
            MaterialData material;
            std::string error;
            if (!Assets::MaterialIO::LoadResolved(state_.project.rootPath, requested, material, &error)) {
                SetStatus(ToWide(error), true);
                return;
            }
            state_.openMaterialDocuments.push_back({requested, std::move(material), false});
            found = std::prev(state_.openMaterialDocuments.end());
        }
        state_.editingMaterial = found->material;
        state_.editingMaterialRelPath = found->relativePath;
        state_.hasEditingMaterial = true;
        state_.materialDirty = found->dirty;
        state_.history.SetMaterialDocumentKey(requested.generic_string());
        state_.activeMaterialDocument = requested.generic_string();
        state_.pendingMaterialDocumentTab = state_.activeMaterialDocument;
        state_.pendingLevelDocumentTab = false;
        if (state_.materialGraphPanel) state_.materialGraphPanel->SyncFromMaterial();
        SetStatus(L"Editing material: " + ToWide(relPath), false);
    }

    bool CloseMaterialDocument(const std::string& relPath) {
        const std::filesystem::path requested = std::filesystem::u8path(relPath).lexically_normal();
        auto found = std::find_if(state_.openMaterialDocuments.begin(), state_.openMaterialDocuments.end(), [&](const OpenMaterialDocument& document) {
            return document.relativePath.lexically_normal() == requested;
        });
        if (found == state_.openMaterialDocuments.end()) return false;
        const bool active = state_.hasEditingMaterial && found->relativePath.lexically_normal() == state_.editingMaterialRelPath.lexically_normal();
        const bool dirty = active ? state_.materialDirty : found->dirty;
        MaterialData materialToClose = active ? state_.editingMaterial : found->material;
        if (dirty) {
            const int choice = MessageBoxW(state_.window,
                (L"Save changes to " + found->relativePath.filename().wstring() + L" before closing?").c_str(),
                L"Unsaved Material", MB_YESNOCANCEL | MB_ICONQUESTION);
            if (choice == IDCANCEL) return false;
            if (choice == IDYES) {
                std::string error;
                if (!Assets::MaterialIO::Save(state_.project.rootPath / found->relativePath, materialToClose, &error)) {
                    SetStatus(ToWide(error), true);
                    return false;
                }
            }
        }
        // Drop the editor's in-memory material override so a discarded
        // document cannot keep rendering unsaved data after it is closed.
        state_.viewport.ClearMaterialOverride(requested.generic_string());
        state_.history.ForgetMaterialDocument(requested.generic_string());
        state_.openMaterialDocuments.erase(found);
        if (state_.activeMaterialDocument == requested.generic_string()) {
            state_.activeMaterialDocument.clear();
            state_.pendingLevelDocumentTab = !state_.openMaterialDocuments.empty();
        }
        if (active) {
            state_.hasEditingMaterial = false;
            state_.materialDirty = false;
            state_.editingMaterialRelPath.clear();
            state_.history.SetMaterialDocumentKey({});
            if (!state_.openMaterialDocuments.empty()) {
                OpenMaterialForEdit(state_.openMaterialDocuments.back().relativePath.generic_string());
            } else if (state_.materialGraphPanel) {
                state_.materialGraphPanel->SyncFromMaterial();
            }
        }
        return true;
    }

    void SwitchScene(const std::string& relPath) {
        if (!ConfirmSaveIfDirty()) return;
        std::string err;
        if (ProjectManager::SwitchScene(state_.project, relPath, &err)) {
            state_.history.ClearSceneHistory();
            if (state_.hasEditingMaterial) state_.history.SetMaterialDocumentKey(state_.editingMaterialRelPath.generic_string());
            state_.sceneDirty = false;
            state_.selectedEntity = state_.project.scene.entities.empty() ? 0 : state_.project.scene.entities.front().id;
            UpdateWindowTitle();
            SetStatus(L"Loaded scene: " + ToWide(relPath), false);
        } else {
            SetStatus(ToWide(err), true);
        }
    }

    EditorState state_;
};

} // namespace Transdersal::EditorUI

extern "C" TD_EDITOR_API int RunTransdersalEditor(HINSTANCE instance, int showCommand,
    const wchar_t* cmdLineProject) {
    Transdersal::EditorUI::Editor editor;
    return editor.Run(instance, showCommand, cmdLineProject);
}
