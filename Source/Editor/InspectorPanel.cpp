#include "EditorPanels.h"
#include "ImGuiTheme.h"
#include "MaterialGraphPanel.h"
#include "../Assets/MaterialIO.h"
#include "../Core/CoreApi.h"

#include <imgui.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

namespace Transdersal::EditorUI::Panels {
namespace {
void BeginSceneEdit(EditorState& state) {
    if (!state.playing && !state.inspectorUndoBefore.has_value() && ImGui::IsItemActivated()) {
        state.inspectorUndoBefore = state.project.scene;
    }
}

void CommitSceneEdit(EditorState& state, const char* desc) {
    if (!state.playing && state.inspectorUndoBefore.has_value() && ImGui::IsItemDeactivatedAfterEdit()) {
        state.history.RecordChange(desc, *state.inspectorUndoBefore, state.selectedEntity, state.project.scene, state.selectedEntity);
        state.inspectorUndoBefore.reset();
        state.sceneDirty = true;
    }
}

void ImmediateSceneRecord(EditorState& state, const Gameplay::Scene& before, const char* desc) {
    if (!state.playing) {
        state.history.RecordChange(desc, before, state.selectedEntity, state.project.scene, state.selectedEntity);
        state.sceneDirty = true;
    }
}
} // namespace

void DrawInspectorPanel(EditorState& state) {
    auto& scene = state.ActiveScene();
    auto* entity = scene.Find(state.selectedEntity);
    if (!entity) {
        ImGui::Spacing();
        ImGui::TextDisabled("Select an actor in the World Outliner or Viewport to inspect its details.");
        return;
    }

    const float scale = state.host.Fonts().scale;
    const bool readOnly = state.playing;
    if (readOnly) ImGui::BeginDisabled();

    // Header: Visibility + Name
    bool vis = entity->visible;
    if (ImGui::Checkbox("##Vis", &vis)) {
        const Gameplay::Scene before = state.project.scene;
        entity->visible = vis;
        ImmediateSceneRecord(state, before, "Toggle Visibility");
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Entity Visibility");
    ImGui::SameLine();

    std::array<char, 128> nameBuf{};
    std::snprintf(nameBuf.data(), nameBuf.size(), "%s", entity->name.c_str());
    ImGui::SetNextItemWidth((std::max)(80.0f, ImGui::GetContentRegionAvail().x - 120.0f * scale));
    if (ImGui::InputText("##EntityName", nameBuf.data(), nameBuf.size())) {
        entity->name = nameBuf.data();
    }
    BeginSceneEdit(state);
    CommitSceneEdit(state, "Rename Entity");

    ImGui::SameLine();
    if (AccentButton("+ Component", ImVec2(-1.0f, 0.0f))) {
        ImGui::OpenPopup("AddComponentPopup");
    }
    if (ImGui::BeginPopup("AddComponentPopup")) {
        auto addComp = [&](Gameplay::ComponentType type, const char* label) {
            if (entity->FindComponent(type)) return;
            if (ImGui::MenuItem(label)) {
                const Gameplay::Scene before = state.project.scene;
                Gameplay::Component c{};
                c.type = type;
                state.project.scene.AddComponent(entity->id, c);
                ImmediateSceneRecord(state, before, "Add Component");
            }
        };
        addComp(Gameplay::ComponentType::StaticMesh, "Static Mesh");
        addComp(Gameplay::ComponentType::Light, "Light");
        addComp(Gameplay::ComponentType::Camera, "Camera");
        addComp(Gameplay::ComponentType::BoxCollider, "Box Collider");
        addComp(Gameplay::ComponentType::SphereCollider, "Sphere Collider");
        addComp(Gameplay::ComponentType::RigidBody, "Rigid Body (Box3D)");
        addComp(Gameplay::ComponentType::AudioSource, "Audio Source");
        addComp(Gameplay::ComponentType::AudioListener, "Audio Listener");
        ImGui::EndPopup();
    }

    // Parent selector
    const std::string parentLabel = entity->parentId == 0
        ? "World Root"
        : (scene.Find(entity->parentId) ? scene.Find(entity->parentId)->name : "Missing");
    if (ImGui::BeginCombo("Parent", parentLabel.c_str())) {
        if (ImGui::Selectable("World Root", entity->parentId == 0)) {
            const Gameplay::Scene before = state.project.scene;
            state.project.scene.ReparentEntity(entity->id, 0, true);
            ImmediateSceneRecord(state, before, "Reparent Entity");
        }
        for (const auto& cand : scene.entities) {
            if (cand.id == entity->id || scene.IsDescendantOf(cand.id, entity->id)) continue;
            if (ImGui::Selectable(cand.name.c_str(), entity->parentId == cand.id)) {
                const Gameplay::Scene before = state.project.scene;
                state.project.scene.ReparentEntity(entity->id, cand.id, true);
                ImmediateSceneRecord(state, before, "Reparent Entity");
            }
        }
        ImGui::EndCombo();
    }

    ImGui::Spacing();

    // Transform Category (Color-coded XYZ fields)
    if (BeginEditorCategory("Transform", true)) {
        float loc[3]{entity->transform.location.x, entity->transform.location.y, entity->transform.location.z};
        ImGui::TextColored(TransdersalColors::kTextSub, "Location");
        if (DragFloat3Editor("Loc", loc, 0.05f, 0.0f, scale)) {
            entity->transform.location = {loc[0], loc[1], loc[2]};
            state.sceneDirty = true;
        }
        BeginSceneEdit(state);
        CommitSceneEdit(state, "Edit Location");

        float rot[3]{entity->transform.rotation.x, entity->transform.rotation.y, entity->transform.rotation.z};
        ImGui::TextColored(TransdersalColors::kTextSub, "Rotation");
        if (DragFloat3Editor("Rot", rot, 0.5f, 0.0f, scale)) {
            entity->transform.rotation = {rot[0], rot[1], rot[2]};
            state.sceneDirty = true;
        }
        BeginSceneEdit(state);
        CommitSceneEdit(state, "Edit Rotation");

        float scl[3]{entity->transform.scale.x, entity->transform.scale.y, entity->transform.scale.z};
        ImGui::TextColored(TransdersalColors::kTextSub, "Scale");
        if (DragFloat3Editor("Scale", scl, 0.02f, 1.0f, scale)) {
            entity->transform.scale = {scl[0], scl[1], scl[2]};
            state.sceneDirty = true;
        }
        BeginSceneEdit(state);
        CommitSceneEdit(state, "Edit Scale");
    }

    // Components
    std::optional<Gameplay::ComponentType> removeTarget;
    for (std::size_t ci = 0; ci < entity->components.size(); ++ci) {
        auto& comp = entity->components[ci];
        ImGui::PushID(static_cast<int>(comp.type));

        const char* title = "Component";
        switch (comp.type) {
        case Gameplay::ComponentType::StaticMesh:     title = "Static Mesh"; break;
        case Gameplay::ComponentType::Light:          title = "Light"; break;
        case Gameplay::ComponentType::Camera:         title = "Camera"; break;
        case Gameplay::ComponentType::BoxCollider:    title = "Box Collider"; break;
        case Gameplay::ComponentType::SphereCollider: title = "Sphere Collider"; break;
        case Gameplay::ComponentType::RigidBody:      title = "Rigid Body (Box3D)"; break;
        }

        if (BeginEditorCategory(title, true)) {
            if (comp.type == Gameplay::ComponentType::StaticMesh) {
                const char* prims[] = {"Plane", "Cube", "Sphere"};
                int primIdx = static_cast<int>(comp.primitive);
                if (ImGui::Combo("Primitive", &primIdx, prims, 3)) {
                    const Gameplay::Scene before = state.project.scene;
                    comp.primitive = static_cast<Gameplay::PrimitiveType>(primIdx);
                    comp.meshAsset.clear();
                    ImmediateSceneRecord(state, before, "Change Primitive");
                }
                const char* meshLabel = comp.meshAsset.empty() ? "<Primitive>" : comp.meshAsset.c_str();
                if (ImGui::BeginCombo("Mesh Asset", meshLabel)) {
                    if (ImGui::Selectable("<Primitive>", comp.meshAsset.empty())) {
                        const Gameplay::Scene before = state.project.scene;
                        comp.meshAsset.clear();
                        ImmediateSceneRecord(state, before, "Clear Mesh Asset");
                    }
                    for (const auto& asset : state.project.assets) {
                        if (asset.type != AssetType::Mesh) continue;
                        const std::string p = asset.path.generic_string();
                        const std::string lbl = asset.path.filename().string();
                        if (ImGui::Selectable(lbl.c_str(), comp.meshAsset == p)) {
                            const Gameplay::Scene before = state.project.scene;
                            comp.meshAsset = p;
                            ImmediateSceneRecord(state, before, "Assign Mesh Asset");
                        }
                    }
                    ImGui::EndCombo();
                }

                const char* matLabel = comp.materialAsset.empty() ? "<Default PBR>" : comp.materialAsset.c_str();
                if (ImGui::BeginCombo("Material", matLabel)) {
                    if (ImGui::Selectable("<Default PBR>", comp.materialAsset.empty())) {
                        const Gameplay::Scene before = state.project.scene;
                        comp.materialAsset.clear();
                        ImmediateSceneRecord(state, before, "Clear Material");
                    }
                    for (const auto& asset : state.project.assets) {
                        if (asset.type != AssetType::Material) continue;
                        const std::string p = asset.path.generic_string();
                        const std::string lbl = asset.path.filename().string();
                        if (ImGui::Selectable(lbl.c_str(), comp.materialAsset == p)) {
                            const Gameplay::Scene before = state.project.scene;
                            comp.materialAsset = p;
                            ImmediateSceneRecord(state, before, "Assign Material");
                        }
                    }
                    ImGui::EndCombo();
                }
                if (!comp.materialAsset.empty() && ImGui::Button("Open Material in Graph / Editor", ImVec2(-1.0f, 0.0f))) {
                    if (state.actions.openMaterial) state.actions.openMaterial(comp.materialAsset);
                }

                float col[3]{comp.color.x, comp.color.y, comp.color.z};
                if (ImGui::ColorEdit3("Tint Color", col)) {
                    comp.color = {col[0], col[1], col[2]};
                    state.sceneDirty = true;
                }
                BeginSceneEdit(state);
                CommitSceneEdit(state, "Edit Mesh Tint");
            } else if (comp.type == Gameplay::ComponentType::Light) {
                const char* types[] = {"Directional", "Point", "Spot", "Rect"};
                int lt = static_cast<int>(comp.lightType);
                if (ImGui::Combo("Light Type", &lt, types, 4)) {
                    const Gameplay::Scene before = state.project.scene;
                    comp.lightType = static_cast<Gameplay::LightType>(lt);
                    ImmediateSceneRecord(state, before, "Change Light Type");
                }
                if (ImGui::Checkbox("Enabled", &comp.enabled)) { state.sceneDirty = true; }
                ImGui::SameLine();
                if (ImGui::Checkbox("Cast Shadows", &comp.castShadows)) { state.sceneDirty = true; }
                float col[3]{comp.color.x, comp.color.y, comp.color.z};
                if (ImGui::ColorEdit3("Color", col)) { comp.color = {col[0], col[1], col[2]}; state.sceneDirty = true; }
                BeginSceneEdit(state); CommitSceneEdit(state, "Edit Light Color");
                if (ImGui::DragFloat("Intensity", &comp.intensity, 0.05f, 0.0f, 200.0f, "%.2f")) state.sceneDirty = true;
                BeginSceneEdit(state); CommitSceneEdit(state, "Edit Light Intensity");
                if (comp.lightType != Gameplay::LightType::Directional) {
                    if (ImGui::DragFloat("Range", &comp.range, 0.2f, 0.1f, 500.0f, "%.2f")) state.sceneDirty = true;
                    BeginSceneEdit(state); CommitSceneEdit(state, "Edit Light Range");
                }
                if (comp.lightType == Gameplay::LightType::Spot) {
                    if (ImGui::DragFloat("Inner Angle", &comp.spotInnerAngle, 0.5f, 1.0f, 89.0f)) state.sceneDirty = true;
                    if (ImGui::DragFloat("Outer Angle", &comp.spotOuterAngle, 0.5f, 1.0f, 89.0f)) state.sceneDirty = true;
                }
                if (comp.lightType == Gameplay::LightType::Rect) {
                    float rs[2]{comp.rectSize.x, comp.rectSize.y};
                    if (ImGui::DragFloat2("Rect Size", rs, 0.05f, 0.05f, 50.0f)) {
                        comp.rectSize = {rs[0], rs[1]};
                        state.sceneDirty = true;
                    }
                }
            } else if (comp.type == Gameplay::ComponentType::Camera) {
                if (ImGui::Checkbox("Primary Camera", &comp.isPrimary)) state.sceneDirty = true;
                const bool previewing = (state.viewport.CameraPreviewEntity() == entity->id);
                if (ImGui::Button(previewing ? "Exit Camera Preview" : "Preview Camera in Viewport", ImVec2(-1.0f, 0.0f))) {
                    state.viewport.SetCameraPreviewEntity(previewing ? 0 : entity->id);
                }
                if (ImGui::DragFloat("Field of View", &comp.fieldOfView, 0.5f, 20.0f, 120.0f, "%.1f deg")) state.sceneDirty = true;
                BeginSceneEdit(state); CommitSceneEdit(state, "Edit Camera FOV");
                if (ImGui::DragFloat("Near Clip", &comp.nearClip, 0.01f, 0.01f, 10.0f)) state.sceneDirty = true;
                if (ImGui::DragFloat("Far Clip", &comp.farClip, 1.0f, 5.0f, 5000.0f)) state.sceneDirty = true;
            } else if (comp.type == Gameplay::ComponentType::BoxCollider || comp.type == Gameplay::ComponentType::SphereCollider) {
                float sz[3]{comp.size.x, comp.size.y, comp.size.z};
                ImGui::TextColored(TransdersalColors::kTextSub, "Size XYZ");
                if (DragFloat3Editor("ColSize", sz, 0.02f, 1.0f, scale)) {
                    comp.size = {(std::max)(0.01f, sz[0]), (std::max)(0.01f, sz[1]), (std::max)(0.01f, sz[2])};
                    state.sceneDirty = true;
                }
                BeginSceneEdit(state); CommitSceneEdit(state, "Edit Collider Size");

                float off[3]{comp.offset.x, comp.offset.y, comp.offset.z};
                ImGui::TextColored(TransdersalColors::kTextSub, "Offset");
                if (DragFloat3Editor("ColOff", off, 0.02f, 0.0f, scale)) {
                    comp.offset = {off[0], off[1], off[2]};
                    state.sceneDirty = true;
                }
                BeginSceneEdit(state); CommitSceneEdit(state, "Edit Collider Offset");
                if (ImGui::Checkbox("Is Trigger (Sensor)", &comp.isTrigger)) state.sceneDirty = true;
            } else if (comp.type == Gameplay::ComponentType::RigidBody) {
                if (ImGui::Checkbox("Enabled", &comp.enabled)) state.sceneDirty = true;
                ImGui::SameLine();
                if (ImGui::Checkbox("Use Gravity", &comp.useGravity)) state.sceneDirty = true;
                if (ImGui::Checkbox("Kinematic", &comp.isKinematic)) state.sceneDirty = true;
                ImGui::SameLine();
                if (ImGui::Checkbox("CCD (Bullet)", &comp.isBullet)) state.sceneDirty = true;

                if (ImGui::DragFloat("Mass (kg)", &comp.mass, 0.1f, 0.01f, 10000.0f, "%.2f")) state.sceneDirty = true;
                BeginSceneEdit(state); CommitSceneEdit(state, "Edit Mass");
                if (ImGui::DragFloat("Friction", &comp.friction, 0.02f, 0.0f, 2.0f, "%.2f")) state.sceneDirty = true;
                BeginSceneEdit(state); CommitSceneEdit(state, "Edit Friction");
                if (ImGui::DragFloat("Restitution", &comp.restitution, 0.02f, 0.0f, 1.0f, "%.2f")) state.sceneDirty = true;
                BeginSceneEdit(state); CommitSceneEdit(state, "Edit Restitution");
                if (ImGui::DragFloat("Linear Damping", &comp.linearDamping, 0.01f, 0.0f, 10.0f, "%.3f")) state.sceneDirty = true;
                if (ImGui::DragFloat("Angular Damping", &comp.angularDamping, 0.01f, 0.0f, 10.0f, "%.3f")) state.sceneDirty = true;
            } else if (comp.type == Gameplay::ComponentType::AudioSource) {
                if (ImGui::Checkbox("Enabled", &comp.enabled)) state.sceneDirty = true;
                ImGui::SameLine();
                if (ImGui::Checkbox("Looping", &comp.audioLooping)) state.sceneDirty = true;
                ImGui::SameLine();
                if (ImGui::Checkbox("Play", &comp.audioPlaying)) state.sceneDirty = true;

                const char* clipLabel = comp.audioClip.empty() ? "<None>" : comp.audioClip.c_str();
                if (ImGui::BeginCombo("Audio Clip", clipLabel)) {
                    if (ImGui::Selectable("<None>", comp.audioClip.empty())) {
                        const Gameplay::Scene before = state.project.scene;
                        comp.audioClip.clear();
                        ImmediateSceneRecord(state, before, "Clear Audio Clip");
                    }
                    for (const auto& asset : state.project.assets) {
                        if (asset.type != AssetType::Audio) continue;
                        const std::string p = asset.path.generic_string();
                        const std::string lbl = asset.path.filename().string();
                        if (ImGui::Selectable(lbl.c_str(), comp.audioClip == p)) {
                            const Gameplay::Scene before = state.project.scene;
                            comp.audioClip = p;
                            ImmediateSceneRecord(state, before, "Assign Audio Clip");
                        }
                    }
                    ImGui::EndCombo();
                }

                if (ImGui::DragFloat("Volume", &comp.audioVolume, 0.01f, 0.0f, 4.0f, "%.2f")) state.sceneDirty = true;
                if (ImGui::DragFloat("Pitch", &comp.audioPitch, 0.01f, 0.01f, 4.0f, "%.2f")) state.sceneDirty = true;
            } else if (comp.type == Gameplay::ComponentType::AudioListener) {
                if (ImGui::Checkbox("Enabled", &comp.enabled)) state.sceneDirty = true;
                ImGui::TextDisabled("Listener follows the primary camera at runtime.");
            }

            ImGui::Spacing();
            if (ImGui::Button("Remove Component", ImVec2(-1.0f, 0.0f))) {
                removeTarget = comp.type;
            }
        }
        ImGui::PopID();
    }

    if (removeTarget.has_value() && !readOnly) {
        const Gameplay::Scene before = state.project.scene;
        state.project.scene.RemoveComponent(entity->id, *removeTarget);
        ImmediateSceneRecord(state, before, "Remove Component");
    }

    if (readOnly) ImGui::EndDisabled();
}

void DrawMaterialEditorPanel(EditorState& state) {
    if (!state.hasEditingMaterial) {
        ImGui::Spacing();
        ImGui::TextDisabled("Double-click a .tmat asset in the Content Browser to edit it.");
        return;
    }

    auto& mat = state.editingMaterial;
    ImGui::TextUnformatted(mat.name.c_str());
    ImGui::SameLine();
    ImGui::TextColored(state.materialDirty ? TransdersalColors::kWarning : TransdersalColors::kPlayGreen,
        state.materialDirty ? "(Unsaved)" : "(Saved)");

    auto syncMat = [&]() {
        state.materialDirty = true;
        state.viewport.SetMaterialOverride(state.editingMaterialRelPath.generic_string(), mat);
        if (state.materialGraphPanel) state.materialGraphPanel->RefreshMaterialPreview();
    };
    auto finishMaterialEdit = [&](const MaterialData& before, const char* label, bool changed) {
        if (ImGui::IsItemActivated() && !state.materialUndoBefore) state.materialUndoBefore = before;
        if (changed) {
            if (!state.materialUndoBefore) state.materialUndoBefore = before;
            syncMat();
        }
        if (ImGui::IsItemDeactivatedAfterEdit() && state.materialUndoBefore) {
            state.history.RecordMaterialChange(label, *state.materialUndoBefore, mat);
            state.materialUndoBefore.reset();
        }
    };

    if (!mat.isMaterialInstance && BeginEditorCategory("Surface Parameters", true)) {
        float baseCol[3]{mat.baseColor.x, mat.baseColor.y, mat.baseColor.z};
        MaterialData before = mat;
        const bool baseChanged = ImGui::ColorEdit3("Base Color", baseCol);
        if (baseChanged) {
            mat.baseColor = {baseCol[0], baseCol[1], baseCol[2]};
        }
        finishMaterialEdit(before, "Edit Material Base Color", baseChanged);
        before = mat;
        const bool metallicChanged = ImGui::SliderFloat("Metallic", &mat.metallic, 0.0f, 1.0f);
        finishMaterialEdit(before, "Edit Material Metallic", metallicChanged);
        before = mat;
        const bool roughnessChanged = ImGui::SliderFloat("Roughness", &mat.roughness, 0.02f, 1.0f);
        finishMaterialEdit(before, "Edit Material Roughness", roughnessChanged);
        before = mat;
        const bool aoChanged = ImGui::SliderFloat("Ambient Occlusion", &mat.ambientOcclusion, 0.0f, 1.0f);
        finishMaterialEdit(before, "Edit Material Ambient Occlusion", aoChanged);
        float emCol[3]{mat.emissiveColor.x, mat.emissiveColor.y, mat.emissiveColor.z};
        before = mat;
        const bool emissiveChanged = ImGui::ColorEdit3("Emissive Color", emCol);
        if (emissiveChanged) {
            mat.emissiveColor = {emCol[0], emCol[1], emCol[2]};
        }
        finishMaterialEdit(before, "Edit Material Emissive Color", emissiveChanged);
        before = mat;
        const bool emissiveIntensityChanged = ImGui::DragFloat("Emissive Intensity", &mat.emissiveIntensity, 0.05f, 0.0f, 50.0f);
        finishMaterialEdit(before, "Edit Material Emissive Intensity", emissiveIntensityChanged);
        before = mat;
        const bool opacityChanged = ImGui::SliderFloat("Opacity", &mat.opacity, 0.0f, 1.0f);
        finishMaterialEdit(before, "Edit Material Opacity", opacityChanged);
        before = mat;
        const bool twoSidedChanged = ImGui::Checkbox("Two Sided", &mat.twoSided);
        finishMaterialEdit(before, "Edit Material Two Sided", twoSidedChanged);
    }

    if (mat.useGraph && BeginEditorCategory("Exposed Graph Parameters", true)) {
        for (const auto& parameter : Assets::CollectExposedParameters(mat.graph)) {
            ImGui::PushID(static_cast<int>(parameter.id & 0x7fffffff));
            const char* label = parameter.name.c_str();
            const std::string parameterKey = std::to_string(parameter.id);
            if (parameter.type == Assets::GraphPinType::Float) {
                Vec4 value{parameter.defaultValue[0], parameter.defaultValue[1], parameter.defaultValue[2], parameter.defaultValue[3]};
                auto found = mat.graphParameterValues.find(parameterKey);
                if (found == mat.graphParameterValues.end()) found = mat.graphParameterValues.find(parameter.name);
                if (found != mat.graphParameterValues.end()) value = found->second;
                const MaterialData before = mat;
                const bool changed = ImGui::DragFloat(label, &value.x, 0.01f, 0.0f, 0.0f, "%.3f");
                if (changed) {
                    mat.graphParameterValues[parameterKey] = value;
                    if (parameter.name != parameterKey) mat.graphParameterValues.erase(parameter.name);
                    if (mat.isMaterialInstance) {
                        mat.instanceParameterOverrides[parameterKey] = value;
                        if (parameter.name != parameterKey) mat.instanceParameterOverrides.erase(parameter.name);
                    }
                }
                finishMaterialEdit(before, "Edit Exposed Scalar Parameter", changed);
            } else if (parameter.type == Assets::GraphPinType::Float3) {
                Vec4 value{parameter.defaultValue[0], parameter.defaultValue[1], parameter.defaultValue[2], parameter.defaultValue[3]};
                auto found = mat.graphParameterValues.find(parameterKey);
                if (found == mat.graphParameterValues.end()) found = mat.graphParameterValues.find(parameter.name);
                if (found != mat.graphParameterValues.end()) value = found->second;
                float xyz[3]{value.x, value.y, value.z};
                const MaterialData before = mat;
                const bool changed = ImGui::ColorEdit3(label, xyz, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
                if (changed) {
                    const Vec4 updated{xyz[0], xyz[1], xyz[2], value.w};
                    mat.graphParameterValues[parameterKey] = updated;
                    if (parameter.name != parameterKey) mat.graphParameterValues.erase(parameter.name);
                    if (mat.isMaterialInstance) {
                        mat.instanceParameterOverrides[parameterKey] = updated;
                        if (parameter.name != parameterKey) mat.instanceParameterOverrides.erase(parameter.name);
                    }
                }
                finishMaterialEdit(before, "Edit Exposed Vector Parameter", changed);
            } else if (parameter.type == Assets::GraphPinType::Texture2D) {
                const std::string key = parameterKey;
                auto found = mat.graphTextureValues.find(key);
                const auto instanceOverride = mat.instanceTextureOverrides.find(key);
                const bool hasOverride = mat.isMaterialInstance
                    ? instanceOverride != mat.instanceTextureOverrides.end() && !instanceOverride->second.empty()
                    : found != mat.graphTextureValues.end() && !found->second.empty();
                std::string current = parameter.tooltip;
                if (mat.isMaterialInstance) {
                    const auto inherited = mat.inheritedGraphTextureValues.find(key);
                    if (inherited != mat.inheritedGraphTextureValues.end()) current = inherited->second;
                }
                if (hasOverride) current = instanceOverride->second;
                else if (!mat.isMaterialInstance && found != mat.graphTextureValues.end()) current = found->second;
                const char* preview = current.empty() ? "<Use default / None>" : current.c_str();
                if (ImGui::BeginCombo(label, preview)) {
                    if (ImGui::Selectable("Use parameter default", !hasOverride)) {
                        const MaterialData before = mat;
                        mat.instanceTextureOverrides.erase(key);
                        const auto inherited = mat.inheritedGraphTextureValues.find(key);
                        if (mat.isMaterialInstance && inherited != mat.inheritedGraphTextureValues.end())
                            mat.graphTextureValues[key] = inherited->second;
                        else mat.graphTextureValues.erase(key);
                        if (!mat.isMaterialInstance) mat.graphTextureValues.erase(key);
                        state.history.RecordMaterialChange("Reset Exposed Texture Parameter", before, mat);
                        syncMat();
                    }
                    for (const auto& asset : state.project.assets) {
                        if (asset.type != AssetType::Texture) continue;
                        const std::string path = asset.path.generic_string();
                        const std::string name = asset.path.filename().string();
                        if (ImGui::Selectable(name.c_str(), hasOverride && current == path)) {
                            const MaterialData before = mat;
                            mat.graphTextureValues[key] = path;
                            if (mat.isMaterialInstance) mat.instanceTextureOverrides[key] = path;
                            state.history.RecordMaterialChange("Set Exposed Texture Parameter", before, mat);
                            syncMat();
                        }
                    }
                    ImGui::EndCombo();
                }
                if (!current.empty()) {
                    const bool exists = std::any_of(state.project.assets.begin(), state.project.assets.end(), [&](const auto& asset) {
                        return asset.type == AssetType::Texture && asset.path.generic_string() == current;
                    });
                    if (!exists) ImGui::TextColored(ImVec4(0.96f, 0.68f, 0.34f, 1.0f), "Missing texture: %s", current.c_str());
                }
            }
            ImGui::PopID();
        }
    }

    if (!mat.isMaterialInstance && BeginEditorCategory("Texture Maps", false)) {
        auto texCombo = [&](const char* label, std::string& slot) {
            const char* cur = slot.empty() ? "<None>" : slot.c_str();
            if (ImGui::BeginCombo(label, cur)) {
                if (ImGui::Selectable("<None>", slot.empty())) {
                    const MaterialData before = mat;
                    slot.clear();
                    state.history.RecordMaterialChange("Clear Material Texture Map", before, mat);
                    syncMat();
                }
                for (const auto& asset : state.project.assets) {
                    if (asset.type != AssetType::Texture) continue;
                    const std::string p = asset.path.generic_string();
                    const std::string lbl = asset.path.filename().string();
                    if (ImGui::Selectable(lbl.c_str(), slot == p)) {
                        const MaterialData before = mat;
                        slot = p;
                        state.history.RecordMaterialChange("Set Material Texture Map", before, mat);
                        syncMat();
                    }
                }
                ImGui::EndCombo();
            }
        };
        texCombo("Albedo", mat.albedoTexture);
        texCombo("Normal", mat.normalTexture);
        texCombo("Roughness", mat.roughnessTexture);
        texCombo("Metallic", mat.metallicTexture);
        texCombo("AO", mat.aoTexture);
        texCombo("Emissive", mat.emissiveTexture);
    }

    ImGui::Spacing();
    if (AccentButton("Save Material (.tmat)", ImVec2(-1.0f, 0.0f))) {
        if (state.actions.saveMaterial) state.actions.saveMaterial();
    }
    if (ImGui::Button("Assign to Selected Actor", ImVec2(-1.0f, 0.0f))) {
        if (auto* e = state.project.scene.Find(state.selectedEntity)) {
            if (auto* sm = e->FindComponent(Gameplay::ComponentType::StaticMesh)) {
                const Gameplay::Scene before = state.project.scene;
                sm->materialAsset = state.editingMaterialRelPath.generic_string();
                ImmediateSceneRecord(state, before, "Assign Material");
            }
        }
    }
    if (!mat.isMaterialInstance && mat.useGraph && AccentButton("Create Material Instance", ImVec2(-1.0f, 0.0f))) {
        if (state.materialDirty && state.actions.saveAll) state.actions.saveAll();
        if (state.materialDirty) {
            state.PushToast(L"Save the parent material before creating an instance.", 2);
        } else {
            MaterialData instance;
            instance.name = mat.name + "_Instance";
            instance.isMaterialInstance = true;
            instance.parentMaterial = state.editingMaterialRelPath.generic_string();
            AssetRecord created;
            std::string error;
            if (ProjectManager::CreateMaterialAsset(state.project, instance.name, instance, created, &error)) {
                if (state.actions.openMaterial) state.actions.openMaterial(created.path.generic_string());
                state.PushToast(L"Material instance created.", 0);
            } else {
                state.PushToast(ToWide(error), 2);
            }
        }
    }
    if (ImGui::Button("Open Material Graph Editor", ImVec2(-1.0f, 0.0f))) {
        state.activeMaterialDocument = state.editingMaterialRelPath.generic_string();
        state.pendingMaterialDocumentTab = state.activeMaterialDocument;
        state.pendingLevelDocumentTab = false;
        if (state.materialGraphPanel) state.materialGraphPanel->SyncFromMaterial();
    }
}

} // namespace Transdersal::EditorUI::Panels
