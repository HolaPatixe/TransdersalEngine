#include "EditorPanels.h"
#include "Dialogs.h"
#include "ImGuiTheme.h"
#include "../Core/CoreApi.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

namespace Transdersal::EditorUI::Panels {
namespace {
std::string ToLowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

const char* EntityTypeLabel(const Gameplay::Entity& e) {
    if (e.FindComponent(Gameplay::ComponentType::Light)) return "Light";
    if (e.FindComponent(Gameplay::ComponentType::Camera)) return "Camera";
    if (e.FindComponent(Gameplay::ComponentType::StaticMesh)) return "StaticMesh";
    if (e.FindComponent(Gameplay::ComponentType::RigidBody)) return "RigidBody";
    if (e.FindComponent(Gameplay::ComponentType::BoxCollider) || e.FindComponent(Gameplay::ComponentType::SphereCollider)) return "Collider";
    return "Actor";
}

bool HasChildren(const Gameplay::Scene& scene, EntityId id) {
    for (const auto& e : scene.entities) {
        if (e.parentId == id) return true;
    }
    return false;
}

bool MatchesFilterRecursive(const Gameplay::Scene& scene, EntityId id, const std::string& filterLower) {
    if (filterLower.empty()) return true;
    if (const auto* e = scene.Find(id)) {
        if (ToLowerAscii(e->name).find(filterLower) != std::string::npos) return true;
    }
    for (const auto& child : scene.entities) {
        if (child.parentId == id && MatchesFilterRecursive(scene, child.id, filterLower)) return true;
    }
    return false;
}

void DrawEntityRow(EditorState& state, Gameplay::Scene& scene, const Gameplay::Entity& entity, int depth, const std::string& filterLower) {
    if (!MatchesFilterRecursive(scene, entity.id, filterLower)) return;

    const bool hasKids = HasChildren(scene, entity.id);
    const bool collapsed = state.collapsedEntities.count(entity.id) > 0 && filterLower.empty();
    const bool selected = (state.selectedEntity == entity.id);

    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::PushID(static_cast<int>(entity.id));

    if (depth > 0) ImGui::Indent(depth * 14.0f);

    if (hasKids) {
        if (ImGui::SmallButton(collapsed ? ">" : "v")) {
            if (collapsed) state.collapsedEntities.erase(entity.id);
            else state.collapsedEntities.insert(entity.id);
        }
        ImGui::SameLine(0.0f, 4.0f);
    } else {
        ImGui::Dummy(ImVec2(18.0f, 0.0f));
        ImGui::SameLine(0.0f, 4.0f);
    }

    if (state.renamingEntity == entity.id) {
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::InputText("##RenameEnt", state.renameEntityBuf.data(), state.renameEntityBuf.size(),
                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll)) {
            if (!state.playing && state.renameEntityBuf[0] != '\0') {
                const Gameplay::Scene before = state.project.scene;
                if (state.project.scene.RenameEntity(entity.id, state.renameEntityBuf.data())) {
                    state.history.RecordChange("Rename Entity", before, state.selectedEntity, state.project.scene, entity.id);
                    state.sceneDirty = true;
                }
            }
            state.renamingEntity = 0;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) state.renamingEntity = 0;
    } else {
        if (ImGui::Selectable(entity.name.c_str(), selected, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
            state.selectedEntity = entity.id;
            if (ImGui::IsMouseDoubleClicked(0)) {
                state.viewport.FocusOnEntity(entity.id);
            }
        }
        if (ImGui::BeginPopupContextItem("EntityContextMenu")) {
            state.selectedEntity = entity.id;
            if (ImGui::MenuItem("Focus in Viewport", "F")) state.viewport.FocusOnEntity(entity.id);
            if (!state.playing) {
                if (ImGui::MenuItem("Create Child Empty")) {
                    if (state.actions.createChildEntity) state.actions.createChildEntity(entity.id, "Empty");
                }
                if (ImGui::MenuItem("Create Child Cube")) {
                    if (state.actions.createChildEntity) state.actions.createChildEntity(entity.id, "Cube");
                }
                if (ImGui::MenuItem("Rename", "F2")) {
                    state.renamingEntity = entity.id;
                    std::snprintf(state.renameEntityBuf.data(), state.renameEntityBuf.size(), "%s", entity.name.c_str());
                }
                if (ImGui::MenuItem("Duplicate", "Ctrl+D")) {
                    if (state.actions.duplicateEntity) state.actions.duplicateEntity(entity.id);
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Delete", "Del")) {
                    if (state.actions.deleteEntity) state.actions.deleteEntity(entity.id);
                }
            }
            ImGui::EndPopup();
        }
    }

    if (depth > 0) ImGui::Unindent(depth * 14.0f);

    ImGui::TableSetColumnIndex(1);
    ImGui::TextColored(TransdersalColors::kTextSub, "%s", EntityTypeLabel(entity));

    ImGui::TableSetColumnIndex(2);
    if (ImGui::SmallButton(entity.visible ? "O" : "-")) {
        if (!state.playing) {
            const Gameplay::Scene before = state.project.scene;
            if (auto* mut = state.project.scene.Find(entity.id)) {
                mut->visible = !mut->visible;
                state.history.RecordChange("Toggle Visibility", before, state.selectedEntity, state.project.scene, entity.id);
                state.sceneDirty = true;
            }
        }
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(entity.visible ? "Visible (click to hide)" : "Hidden (click to show)");

    ImGui::PopID();

    if (!collapsed) {
        std::vector<EntityId> kids;
        for (const auto& c : scene.entities) {
            if (c.parentId == entity.id) kids.push_back(c.id);
        }
        for (EntityId kidId : kids) {
            if (const auto* kid = scene.Find(kidId)) {
                DrawEntityRow(state, scene, *kid, depth + 1, filterLower);
            }
        }
    }
}
} // namespace

void DrawOutlinerPanel(EditorState& state) {
    auto& scene = state.ActiveScene();
    const float scale = state.host.Fonts().scale;

    // Top search + Add button
    const float addW = 68.0f * scale;
    ImGui::SetNextItemWidth((std::max)(60.0f, ImGui::GetContentRegionAvail().x - addW - 6.0f * scale));
    ImGui::InputTextWithHint("##OutlinerSearch", "Search entities...", state.outlinerSearchBuf.data(), state.outlinerSearchBuf.size());
    ImGui::SameLine();
    if (!state.playing) {
        if (AccentButton("+ Add", ImVec2(addW, 0.0f))) {
            ImGui::OpenPopup("AddEntityPopup");
        }
        if (ImGui::BeginPopup("AddEntityPopup")) {
            if (ImGui::MenuItem("Cube"))        { if (state.actions.createEntity) state.actions.createEntity("Cube"); }
            if (ImGui::MenuItem("Sphere"))      { if (state.actions.createEntity) state.actions.createEntity("Sphere"); }
            if (ImGui::MenuItem("Plane"))       { if (state.actions.createEntity) state.actions.createEntity("Plane"); }
            if (ImGui::MenuItem("Point Light")) { if (state.actions.createEntity) state.actions.createEntity("PointLight"); }
            if (ImGui::MenuItem("Spot Light"))  { if (state.actions.createEntity) state.actions.createEntity("SpotLight"); }
            if (ImGui::MenuItem("Camera"))      { if (state.actions.createEntity) state.actions.createEntity("Camera"); }
            if (ImGui::MenuItem("Empty Actor")) { if (state.actions.createEntity) state.actions.createEntity("Empty"); }
            ImGui::EndPopup();
        }
    } else {
        ImGui::TextColored(TransdersalColors::kPlayGreen, "SIM");
    }

    ImGui::Spacing();

    const float envH = 128.0f * scale;
    const float tableH = (std::max)(120.0f, ImGui::GetContentRegionAvail().y - envH);
    const std::string filterLower = ToLowerAscii(state.outlinerSearchBuf.data());

    if (ImGui::BeginTable("OutlinerTable", 3,
            ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
            ImVec2(0.0f, tableH))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Item Label", ImGuiTableColumnFlags_WidthStretch, 0.65f);
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 0.25f);
        ImGui::TableSetupColumn("Vis", ImGuiTableColumnFlags_WidthFixed, 28.0f * scale);
        ImGui::TableHeadersRow();

        std::vector<EntityId> roots;
        for (const auto& e : scene.entities) {
            if (e.parentId == 0 || !scene.Find(e.parentId)) roots.push_back(e.id);
        }
        for (EntityId id : roots) {
            if (const auto* e = scene.Find(id)) {
                DrawEntityRow(state, scene, *e, 0, filterLower);
            }
        }
        ImGui::EndTable();
    }

    if (BeginEditorCategory("World Environment", true)) {
        if (ImGui::Checkbox("Sky Atmosphere", &scene.skyEnabled)) {
            if (!state.playing) state.sceneDirty = true;
        }
        if (ImGui::Checkbox("Exponential Fog", &scene.fog.enabled)) {
            if (!state.playing) state.sceneDirty = true;
        }
        if (ImGui::SliderFloat("Fog Density", &scene.fog.density, 0.0f, 0.1f, "%.4f")) {
            if (!state.playing) state.sceneDirty = true;
        }
        float fogCol[3]{scene.fog.color.x, scene.fog.color.y, scene.fog.color.z};
        if (ImGui::ColorEdit3("Fog Color", fogCol)) {
            scene.fog.color = {fogCol[0], fogCol[1], fogCol[2]};
            if (!state.playing) state.sceneDirty = true;
        }
    }
}

} // namespace Transdersal::EditorUI::Panels
