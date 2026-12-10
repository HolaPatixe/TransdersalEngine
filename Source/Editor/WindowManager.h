#pragma once

#include "EditorTheme.h"
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Transdersal::EditorUI {

enum class PanelId : std::uint16_t {
    Outliner = 0,
    Viewport = 1,
    Inspector = 2,
    ContentBrowser = 3,
    MaterialEditor = 4,
    GraphicsSettings = 5,
    GraphicsDiagnostics = 6,
    MaterialGraph = 7,
    PlaceActors = 8,
    OutputLog = 9,
    Count = 10
};

enum class DockZone : std::uint8_t {
    None = 0,
    Left,
    Right,
    Top,
    Bottom,
    Center
};

enum class LayoutPreset : std::uint8_t {
    Default = 0,
    Compact = 1,
    Custom = 2
};

struct EditorPanelDescriptor {
    PanelId id = PanelId::Viewport;
    std::string key;
    std::wstring title;

    bool visible = true;
    bool canClose = true;
    bool canDock = true;
    bool canFloat = true;
    bool isPrimary = false;
    bool isFloating = false;

    int minWidth = 180;
    int minHeight = 140;
    int preferredWidth = 280;
    int preferredHeight = 240;

    RECT floatRect{140, 120, 620, 560};
    HWND hostHwnd = nullptr;
};

struct DockNode {
    bool isSplit = false;
    bool verticalSplit = true; // true = left/right, false = top/bottom
    float ratio = 0.5f;
    std::unique_ptr<DockNode> first;
    std::unique_ptr<DockNode> second;

    std::vector<PanelId> tabs;
    PanelId activeTab = PanelId::Viewport;

    // Runtime computed geometry
    RECT bounds{};
    RECT splitterRect{};
    RECT headerRect{};
    RECT contentRect{};
    RECT closeBtnRect{};
    RECT floatBtnRect{};
    std::vector<RECT> tabRects;

    std::unique_ptr<DockNode> Clone() const;
    bool HasVisiblePanel(const std::array<EditorPanelDescriptor, static_cast<std::size_t>(PanelId::Count)>& descs) const noexcept;
};

struct DockSplitterHandle {
    DockNode* node = nullptr;
    RECT rect{};
    bool vertical = true;
};

struct FloatingHostWindow {
    PanelId panelId = PanelId::Outliner;
    HWND hwnd = nullptr;
    UINT dpi = 96;
    RECT clientContentRect{};
    RECT dockBackBtnRect{};
};

class WindowManager {
public:
    WindowManager();
    ~WindowManager();
    WindowManager(const WindowManager&) = delete;
    WindowManager& operator=(const WindowManager&) = delete;

    void InitializeDefaults(LayoutPreset preset = LayoutPreset::Default);
    void ApplyPreset(LayoutPreset preset);
    LayoutPreset ActivePreset() const noexcept { return activePreset_; }

    const EditorPanelDescriptor& Descriptor(PanelId id) const noexcept;
    EditorPanelDescriptor& Descriptor(PanelId id) noexcept;
    PanelId FindPanelByKey(const std::string& key) const noexcept;

    void ComputeLayout(const RECT& workspaceRect, const ThemeMetrics& metrics);
    const std::vector<DockNode*>& VisibleLeaves() const noexcept { return visibleLeaves_; }
    const std::vector<DockSplitterHandle>& Splitters() const noexcept { return splitters_; }
    DockNode* Root() noexcept { return root_.get(); }
    const DockNode* Root() const noexcept { return root_.get(); }

    RECT PanelContentRect(PanelId id) const noexcept;
    bool IsPanelRenderedInMainWorkspace(PanelId id) const noexcept;
    DockNode* FindLeafContaining(PanelId id) noexcept;

    bool SetPanelVisible(PanelId id, bool visible, HWND mainWindow, WNDPROC floatProc, void* floatUserData);
    bool ActivatePanel(PanelId id, HWND mainWindow);
    bool DockPanel(PanelId id, DockNode* targetLeaf, DockZone zone);
    bool FloatPanel(PanelId id, RECT screenRect, HWND ownerWindow, WNDPROC floatProc, void* floatUserData);
    bool DockBackFromFloat(PanelId id, DockZone fallbackZone = DockZone::Right);
    void DockAllFloating();
    void DestroyAllFloating();

    PanelId ActiveFocusedPanel() const noexcept { return focusedPanel_; }
    void SetFocusedPanel(PanelId id) noexcept { focusedPanel_ = id; }

    FloatingHostWindow* FindFloatingByHwnd(HWND hwnd) noexcept;
    FloatingHostWindow* FindFloatingByPanel(PanelId id) noexcept;
    const std::vector<FloatingHostWindow>& FloatingHosts() const noexcept { return floatingHosts_; }

    DockSplitterHandle* HitTestSplitter(int x, int y) noexcept;
    bool EvaluateDropTarget(POINT workspacePt, DockNode*& outLeaf, DockZone& outZone, RECT& outPreviewRect) const noexcept;

    static RECT ClampRectToMonitors(const RECT& rc, int minW = 240, int minH = 180) noexcept;
    static std::filesystem::path DefaultLayoutFilePath();

    bool SaveLayouts(const std::filesystem::path& filePath, std::string* error = nullptr) const;
    bool LoadLayouts(const std::filesystem::path& filePath, HWND mainWindow, WNDPROC floatProc, void* floatUserData, std::string* error = nullptr);

private:
    std::unique_ptr<DockNode> BuildPresetTree(LayoutPreset preset);
    void RemovePanelFromTree(PanelId id);
    void CollectVisibleLeavesAndSplitters(DockNode* node, const RECT& rect, const ThemeMetrics& metrics);
    void RefreshLeafGeometry(DockNode* node, const RECT& rect, const ThemeMetrics& metrics);
    void EnsureAllPanelsAccounted();
    bool ValidateTree(const DockNode* node, std::array<bool, static_cast<std::size_t>(PanelId::Count)>& seen) const;
    void ResetPanelHostAssignments(HWND mainWindow);

    LayoutPreset activePreset_ = LayoutPreset::Default;
    PanelId focusedPanel_ = PanelId::Viewport;
    std::array<EditorPanelDescriptor, static_cast<std::size_t>(PanelId::Count)> panels_{};
    std::unique_ptr<DockNode> root_;
    std::unique_ptr<DockNode> savedCustomTree_;
    std::vector<DockNode*> visibleLeaves_;
    std::vector<DockSplitterHandle> splitters_;
    std::vector<FloatingHostWindow> floatingHosts_;
};

} // namespace Transdersal::EditorUI
