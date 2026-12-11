#pragma once

#include "EditorTheme.h"
#include "ImGuiHost.h"
#include "UndoSystem.h"
#include "WindowManager.h"
#include "../Assets/Material.h"
#include "../Gameplay/RuntimeSimulation.h"
#include "../Graphics/Viewport.h"
#include "../Project/Project.h"
#include "../Plugin/PluginManager.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Transdersal::EditorUI {

class MaterialGraphPanel;

struct ToastItem {
    std::wstring text;
    int severity = 0; // 0=info/ok, 1=warn, 2=error
    std::chrono::steady_clock::time_point expiresAt;
};

struct EditorActions {
    std::function<void()> newProject;
    std::function<void()> openProjectDialog;
    std::function<bool(const std::filesystem::path&)> openProjectPath;
    std::function<bool(const std::filesystem::path&, const std::string&)> createProject;
    std::function<void()> saveScene;
    std::function<void()> saveAll;
    std::function<void()> saveMaterial;
    std::function<void()> undo;
    std::function<void()> redo;
    std::function<void()> togglePlay;
    std::function<void(const std::string&)> createEntity;
    std::function<void(EntityId, const std::string&)> createChildEntity;
    std::function<void(EntityId)> duplicateEntity;
    std::function<void(EntityId)> deleteEntity;
    std::function<void()> importMesh;
    std::function<void()> newMaterial;
    std::function<void(int)> newMaterialTemplate;
    std::function<void()> newScene;
    std::function<void()> openProceduralDialog;
    std::function<void()> exportSelectedObj;
    std::function<void(const std::string&)> openMaterial;
    std::function<bool(const std::string&)> closeMaterial;
    std::function<void(const std::string&)> openScene;
    std::function<void(const std::string&)> openScript;
    std::function<void()> openProjectSettings;
    std::function<void()> openEditorPreferences;
    std::function<void()> showAbout;
    std::function<void()> requestExit;
    std::function<void(PanelId)> togglePanel;
    std::function<void(PanelId)> floatPanel;
    std::function<void(PanelId)> syncFloatingHost;
    std::function<void()> syncAllFloatingHosts;
};

struct OpenMaterialDocument {
    std::filesystem::path relativePath;
    MaterialData material;
    bool dirty = false;
};

struct EditorState {
    HINSTANCE instance = nullptr;
    HWND window = nullptr;
    UINT dpi = 96;
    ThemeResources theme;
    ImGuiHost host;
    std::unordered_map<HWND, std::unique_ptr<ImGuiHost>> floatHosts;

    WindowManager windowManager;
    Plugin::PluginManager pluginManager;
    EditorActions actions;

    Project project;
    Gameplay::RuntimeSimulation simulation;
    bool playing = false;
    bool sceneDirty = false;
    bool materialDirty = false;
    Graphics::Viewport viewport;
    CommandHistory history;

    EntityId selectedEntity = 0;
    AssetId selectedAsset = 0;
    std::string selectedBrowserFolder;
    int selectedAssetCategory = 0;
    std::unordered_set<EntityId> collapsedEntities;
    std::vector<RecentProjectEntry> recentProjects;

    // Transdersal Hub state (personal, not part of the project).
    int hubSection = 0; // 0 Home, 1 Projects, 2 Templates, 3 Preferences, 4 About
    std::array<char, 96> hubSearchBuf{};
    int hubSortMode = 0;   // 0 name, 1 path, 2 recent order
    int hubViewMode = 0;   // 0 grid, 1 list
    bool hubShowMissingOnly = false;
    bool hubCreateOpen = false;
    bool hubClearRecentOpen = false;
    std::string hubSelectedPath;
    std::array<char, 512> hubDefaultFolderBuf{};
    HubPreferences hubPreferences;

    bool hasEditingMaterial = false;
    std::filesystem::path editingMaterialRelPath;
    MaterialData editingMaterial;
    std::vector<OpenMaterialDocument> openMaterialDocuments;
    MaterialGraphPanel* materialGraphPanel = nullptr;

    // Workspace document tabs: empty = Level/Viewport tab, otherwise the
    // .tmat path shown as a full document tab.
    std::string activeMaterialDocument;
    std::string pendingMaterialDocumentTab;
    bool pendingLevelDocumentTab = false;
    bool materialParametersVisible = true;

    // Layout splitter / dock drag state (managed by WindowManager)
    int browserFolderWidth = 176;
    DockSplitterHandle* activeSplitter = nullptr;
    POINT splitterDragStart{};
    float splitterOrigRatio = 0.5f;

    bool draggingPanel = false;
    bool dragMovedThreshold = false;
    PanelId dragPanelId = PanelId::Viewport;
    POINT dragStartScreen{};
    DockNode* dropPreviewLeaf = nullptr;
    DockZone dropPreviewZone = DockZone::None;
    RECT dropPreviewRect{};

    // ImGui UI buffers
    std::array<char, 128> hubNameBuf{"MyTransdersalGame"};
    std::array<char, 512> hubFolderBuf{};
    std::array<char, 128> outlinerSearchBuf{};
    std::array<char, 128> assetSearchBuf{};
    std::array<char, 192> placeActorSearchBuf{};
    std::array<char, 192> outputLogSearchBuf{};
    bool outputLogShowInfo = true;
    bool outputLogShowWarnings = true;
    bool outputLogShowErrors = true;
    EntityId renamingEntity = 0;
    std::array<char, 128> renameEntityBuf{};
    bool show_plugin_manager = false;
    bool pendingProjectSettingsTab = false;
    bool projectSettingsTabActive = false;

    // Viewport & ImGuizmo interaction state
    bool viewportHovered = false;
    bool viewportFlyActive = false;
    bool showAddComponentPopup = false;
    std::optional<Gameplay::Scene> gizmoUndoBefore;
    std::optional<Gameplay::Scene> inspectorUndoBefore;
    std::optional<MaterialData> materialUndoBefore;

    std::wstring status;
    bool statusIsError = false;
    std::vector<ToastItem> toasts;

    // When the Editor is launched from the Hub with a project path, this holds
    // the pending project to open once the window and viewport are initialized.
    std::optional<std::filesystem::path> cmdLineProject;

    void PushToast(const std::wstring& msg, int severity = 0, int durationMs = 3500) {
        const auto exp = std::chrono::steady_clock::now() + std::chrono::milliseconds(durationMs);
        toasts.push_back({msg, severity, exp});
        if (toasts.size() > 4) toasts.erase(toasts.begin());
    }

    Gameplay::Scene& ActiveScene() noexcept {
        return playing ? simulation.ActiveScene() : project.scene;
    }
    const Gameplay::Scene& ActiveScene() const noexcept {
        return playing ? simulation.ActiveScene() : project.scene;
    }
    bool IsProjectOpen() const noexcept {
        return !project.filePath.empty();
    }
};

} // namespace Transdersal::EditorUI
