#include "EditorPanels.h"
#include "ImGuiTheme.h"
#include "../Core/CoreApi.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

namespace Transdersal::EditorUI::Panels {
namespace {
std::string ToLowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
} // namespace

void DrawContentBrowserPanel(EditorState& state) {
    const float scale = state.host.Fonts().scale;

    // Top Action & Filter Toolbar
    if (AccentButton("+ Import", ImVec2(76.0f * scale, 0.0f))) {
        if (state.actions.importMesh) state.actions.importMesh();
    }
    ImGui::SameLine();
    if (ImGui::Button("+ Material")) ImGui::OpenPopup("BrowserNewMaterial");
    if (ImGui::BeginPopup("BrowserNewMaterial")) {
        if (ImGui::MenuItem("Empty Material")) { if (state.actions.newMaterialTemplate) state.actions.newMaterialTemplate(0); }
        if (ImGui::MenuItem("Default PBR Material")) { if (state.actions.newMaterialTemplate) state.actions.newMaterialTemplate(1); }
        if (ImGui::MenuItem("Textured Material")) { if (state.actions.newMaterialTemplate) state.actions.newMaterialTemplate(2); }
        if (ImGui::MenuItem("Emissive Material")) { if (state.actions.newMaterialTemplate) state.actions.newMaterialTemplate(3); }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("+ Scene")) { if (state.actions.newScene) state.actions.newScene(); }
    ImGui::SameLine();
    if (ImGui::Button("Procedural")) { if (state.actions.openProceduralDialog) state.actions.openProceduralDialog(); }
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) {
        ProjectManager::RefreshCatalog(state.project);
        state.viewport.InvalidateAssetCaches();
        state.PushToast(L"Asset catalog refreshed.", 0);
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(180.0f * scale);
    ImGui::InputTextWithHint("##AssetSearch", "Search assets...", state.assetSearchBuf.data(), state.assetSearchBuf.size());

    ImGui::SameLine();
    const char* cats[] = {"All", "Meshes", "Materials", "Textures", "Scenes", "Shaders", "Scripts"};
    ImGui::SetNextItemWidth(110.0f * scale);
    ImGui::Combo("##AssetCat", &state.selectedAssetCategory, cats, 7);

    ImGui::Separator();

    const float folderW = (std::max)(140.0f, static_cast<float>(state.browserFolderWidth) * scale);
    ImGui::BeginChild("BrowserFolders", ImVec2(folderW, 0.0f), true);
    static const char* kFolders[] = {
        "",
        "Assets",
        "Assets/Meshes",
        "Assets/Materials",
        "Assets/Textures",
        "Assets/Shaders",
        "Scenes",
        "Assets/Blueprints"
    };
    static const char* kFolderLabels[] = {
        "All Content",
        "Assets",
        "  Meshes",
        "  Materials",
        "  Textures",
        "  Shaders",
        "Scenes",
        "  Scripts"
    };
    for (int i = 0; i < 8; ++i) {
        if (ImGui::Selectable(kFolderLabels[i], state.selectedBrowserFolder == kFolders[i])) {
            state.selectedBrowserFolder = kFolders[i];
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("BrowserGrid", ImVec2(0.0f, 0.0f), true);
    const std::string filterLower = ToLowerAscii(state.assetSearchBuf.data());
    std::vector<const AssetRecord*> visible;
    for (const auto& a : state.project.assets) {
        if (state.selectedAssetCategory > 0) {
            const AssetType targetCat = static_cast<AssetType>(state.selectedAssetCategory);
            if (a.type != targetCat) continue;
        }
        if (!state.selectedBrowserFolder.empty()) {
            const std::string p = a.path.generic_string();
            if (p.rfind(state.selectedBrowserFolder, 0) != 0) continue;
        }
        const std::string fname = a.path.filename().string();
        if (!filterLower.empty()) {
            if (ToLowerAscii(fname).find(filterLower) == std::string::npos &&
                ToLowerAscii(a.path.generic_string()).find(filterLower) == std::string::npos) {
                continue;
            }
        }
        visible.push_back(&a);
    }

    if (visible.empty()) {
        ImGui::TextDisabled("No assets match the current folder or filter.");
    } else {
        const float cardW = 132.0f * scale;
        const float cardH = 104.0f * scale;
        const float avail = ImGui::GetContentRegionAvail().x;
        const int cols = (std::max)(1, static_cast<int>(avail / (cardW + 8.0f * scale)));

        int col = 0;
        for (const auto* asset : visible) {
            if (col > 0) ImGui::SameLine(0.0f, 8.0f * scale);
            ImGui::PushID(static_cast<int>(asset->id));

            const std::string assetName = asset->path.filename().string();
            const bool selected = (state.selectedAsset == asset->id);
            const ImVec4 typeCol = AssetCategoryColor(asset->type);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, selected ? ImVec4(0.10f, 0.22f, 0.19f, 1.0f) : TransdersalColors::kPanelBg);
            ImGui::PushStyleColor(ImGuiCol_Border, selected ? TransdersalColors::kAccent : TransdersalColors::kBorder);
            ImGui::BeginChild("AssetTile", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);
            ImGui::PopStyleColor(2);

            // Transdersal-style colored top/type bar
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 winPos = ImGui::GetWindowPos();
            dl->AddRectFilled(winPos, ImVec2(winPos.x + cardW, winPos.y + 4.0f * scale), ImGui::ColorConvertFloat4ToU32(typeCol));

            ImGui::SetCursorPosY(10.0f * scale);
            ImGui::TextColored(typeCol, "%s", AssetCategoryTag(asset->type));
            if (asset->missing) {
                ImGui::SameLine();
                ImGui::TextColored(TransdersalColors::kError, "[MISSING]");
            }

            ImGui::Spacing();
            ImGui::TextWrapped("%s", assetName.c_str());

            // Invisible interaction overlay for click / double-click / context menu
            ImGui::SetCursorPos(ImVec2(0.0f, 0.0f));
            if (ImGui::InvisibleButton("##TileHit", ImVec2(cardW, cardH))) {
                state.selectedAsset = asset->id;
            }
            // Assets can be dragged onto the material graph canvas.
            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
                const std::string dragPath = asset->path.generic_string();
                ImGui::SetDragDropPayload("TD_ASSET_PATH", dragPath.c_str(), dragPath.size() + 1);
                ImGui::TextColored(typeCol, "%s", AssetCategoryTag(asset->type));
                ImGui::TextUnformatted(assetName.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s\n%s", assetName.c_str(), asset->path.generic_string().c_str());
                if (ImGui::IsMouseDoubleClicked(0)) {
                    if (asset->type == AssetType::Material && state.actions.openMaterial) {
                        state.actions.openMaterial(asset->path.generic_string());
                    } else if (asset->type == AssetType::Scene && state.actions.openScene) {
                        state.actions.openScene(asset->path.generic_string());
                    }
                }
            }
            if (ImGui::BeginPopupContextItem("AssetCtx")) {
                state.selectedAsset = asset->id;
                if (asset->type == AssetType::Mesh) {
                    if (ImGui::MenuItem("Assign Mesh to Selected Actor") && !state.playing) {
                        if (auto* e = state.project.scene.Find(state.selectedEntity)) {
                            if (auto* sm = e->FindComponent(Gameplay::ComponentType::StaticMesh)) {
                                const Gameplay::Scene before = state.project.scene;
                                sm->meshAsset = asset->path.generic_string();
                                state.history.RecordChange("Assign Mesh", before, state.selectedEntity, state.project.scene, state.selectedEntity);
                                state.sceneDirty = true;
                            }
                        }
                    }
                    if (ImGui::MenuItem("Export OBJ...") && state.actions.exportSelectedObj) {
                        state.actions.exportSelectedObj();
                    }
                } else if (asset->type == AssetType::Material) {
                    if (ImGui::MenuItem("Open Material") && state.actions.openMaterial) {
                        state.actions.openMaterial(asset->path.generic_string());
                    }
                    if (ImGui::MenuItem("Assign Material to Selected Actor") && !state.playing) {
                        if (auto* e = state.project.scene.Find(state.selectedEntity)) {
                            if (auto* sm = e->FindComponent(Gameplay::ComponentType::StaticMesh)) {
                                const Gameplay::Scene before = state.project.scene;
                                sm->materialAsset = asset->path.generic_string();
                                state.history.RecordChange("Assign Material", before, state.selectedEntity, state.project.scene, state.selectedEntity);
                                state.sceneDirty = true;
                            }
                        }
                    }
                } else if (asset->type == AssetType::Scene) {
                    if (ImGui::MenuItem("Open Scene") && state.actions.openScene) {
                        state.actions.openScene(asset->path.generic_string());
                    }
                } else if (asset->type == AssetType::Script) {
                    if (ImGui::MenuItem("Open Script") && state.actions.openScript) {
                        state.actions.openScript(asset->path.generic_string());
                    }
                    if (ImGui::MenuItem("Assign Script to Selected Actor") && !state.playing) {
                        if (auto* e = state.project.scene.Find(state.selectedEntity)) {
                            if (auto* sc = e->FindComponent(Gameplay::ComponentType::ScriptInstance)) {
                                const Gameplay::Scene before = state.project.scene;
                                sc->scriptAsset = asset->path.generic_string();
                                sc->scriptEnabled = true;
                                state.history.RecordChange("Assign Script", before, state.selectedEntity, state.project.scene, state.selectedEntity);
                                state.sceneDirty = true;
                            }
                        }
                    }
                }
                ImGui::EndPopup();
            }

            ImGui::EndChild();
            ImGui::PopID();
            col = (col + 1) % cols;
        }
    }
    ImGui::EndChild();
}

} // namespace Transdersal::EditorUI::Panels
