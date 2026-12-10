#include "WindowManager.h"
#include "../Core/Log.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <locale>
#include <sstream>

namespace Transdersal::EditorUI {
namespace {
constexpr wchar_t kFloatWindowClass[] = L"TransdersalFloatingPanelHost";

void RemoveFromNode(std::unique_ptr<DockNode>& node, PanelId id) {
    if (!node) return;
    if (!node->isSplit) {
        auto& t = node->tabs;
        t.erase(std::remove(t.begin(), t.end(), id), t.end());
        if (!t.empty() && node->activeTab == id) {
            node->activeTab = t.front();
        }
        return;
    }
    RemoveFromNode(node->first, id);
    RemoveFromNode(node->second, id);

    auto isEmpty = [](const std::unique_ptr<DockNode>& c) {
        return !c || (!c->isSplit && c->tabs.empty());
    };
    if (isEmpty(node->first) && !isEmpty(node->second)) {
        node = std::move(node->second);
    } else if (isEmpty(node->second) && !isEmpty(node->first)) {
        node = std::move(node->first);
    }
}

DockNode* FindLeafInNode(DockNode* node, PanelId id) noexcept {
    if (!node) return nullptr;
    if (!node->isSplit) {
        for (PanelId p : node->tabs) {
            if (p == id) return node;
        }
        return nullptr;
    }
    if (DockNode* a = FindLeafInNode(node->first.get(), id)) return a;
    return FindLeafInNode(node->second.get(), id);
}

std::unique_ptr<DockNode> MakeLeaf(std::initializer_list<PanelId> tabs, PanelId active) {
    auto n = std::make_unique<DockNode>();
    n->isSplit = false;
    n->tabs.assign(tabs);
    n->activeTab = active;
    return n;
}

std::unique_ptr<DockNode> MakeSplit(bool vertical, float ratio, std::unique_ptr<DockNode> first, std::unique_ptr<DockNode> second) {
    auto n = std::make_unique<DockNode>();
    n->isSplit = true;
    n->verticalSplit = vertical;
    n->ratio = (std::clamp)(ratio, 0.12f, 0.88f);
    n->first = std::move(first);
    n->second = std::move(second);
    return n;
}

bool ContainsPanel(const DockNode* node, PanelId id) noexcept {
    if (!node) return false;
    if (!node->isSplit) {
        for (PanelId p : node->tabs) if (p == id) return true;
        return false;
    }
    return ContainsPanel(node->first.get(), id) || ContainsPanel(node->second.get(), id);
}

void WriteNodeRecursive(std::ostream& out, const DockNode* node, const std::array<EditorPanelDescriptor, static_cast<std::size_t>(PanelId::Count)>& descs) {
    if (!node) return;
    if (node->isSplit) {
        out << "S " << (node->verticalSplit ? 'V' : 'H') << ' ' << node->ratio << '\n';
        WriteNodeRecursive(out, node->first.get(), descs);
        WriteNodeRecursive(out, node->second.get(), descs);
    } else {
        const auto activeIdx = static_cast<std::size_t>(node->activeTab);
        const std::string activeKey = activeIdx < descs.size() ? descs[activeIdx].key : "Viewport";
        out << "L " << activeKey << ' ' << node->tabs.size();
        for (PanelId p : node->tabs) {
            out << ' ' << descs[static_cast<std::size_t>(p)].key;
        }
        out << '\n';
    }
}

std::unique_ptr<DockNode> ReadNodeRecursive(std::istream& in, const WindowManager& wm, int depth = 0) {
    if (depth > 32) return nullptr;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "S") {
            std::string dir;
            float ratio = 0.5f;
            if (!(ss >> dir >> ratio) || !std::isfinite(ratio)) return nullptr;
            if (dir != "V" && dir != "H") return nullptr;
            auto f = ReadNodeRecursive(in, wm, depth + 1);
            auto s = ReadNodeRecursive(in, wm, depth + 1);
            if (!f || !s) return nullptr;
            return MakeSplit(dir == "V", ratio, std::move(f), std::move(s));
        }
        if (tag == "L") {
            std::string activeKey;
            std::size_t count = 0;
            if (!(ss >> activeKey >> count) || count == 0 || count > 32) return nullptr;
            auto leaf = std::make_unique<DockNode>();
            leaf->isSplit = false;
            for (std::size_t i = 0; i < count; ++i) {
                std::string k;
                if (!(ss >> k)) return nullptr;
                const PanelId id = wm.FindPanelByKey(k);
                if (id == PanelId::Count) return nullptr;
                leaf->tabs.push_back(id);
            }
            const PanelId active = wm.FindPanelByKey(activeKey);
            leaf->activeTab = (active != PanelId::Count) ? active : leaf->tabs.front();
            return leaf;
        }
        return nullptr;
    }
    return nullptr;
}
} // namespace

std::unique_ptr<DockNode> DockNode::Clone() const {
    auto copy = std::make_unique<DockNode>();
    copy->isSplit = isSplit;
    copy->verticalSplit = verticalSplit;
    copy->ratio = ratio;
    copy->tabs = tabs;
    copy->activeTab = activeTab;
    if (first) copy->first = first->Clone();
    if (second) copy->second = second->Clone();
    return copy;
}

bool DockNode::HasVisiblePanel(const std::array<EditorPanelDescriptor, static_cast<std::size_t>(PanelId::Count)>& descs) const noexcept {
    if (!isSplit) {
        for (PanelId id : tabs) {
            const auto& d = descs[static_cast<std::size_t>(id)];
            if (d.visible && !d.isFloating) return true;
        }
        return false;
    }
    return (first && first->HasVisiblePanel(descs)) || (second && second->HasVisiblePanel(descs));
}

WindowManager::WindowManager() {
    InitializeDefaults(LayoutPreset::Default);
}

WindowManager::~WindowManager() {
    DestroyAllFloating();
}

void WindowManager::InitializeDefaults(LayoutPreset preset) {
    DestroyAllFloating();
    panels_[static_cast<std::size_t>(PanelId::Outliner)] = {
        PanelId::Outliner, "Outliner", L"OUTLINER", true, true, true, true, false, false, 190, 160, 268, 500, {60, 80, 360, 620}, nullptr};
    panels_[static_cast<std::size_t>(PanelId::Viewport)] = {
        PanelId::Viewport, "Viewport", L"3D VIEWPORT", true, true, true, true, true, false, 240, 180, 820, 520, {120, 90, 980, 650}, nullptr};
    panels_[static_cast<std::size_t>(PanelId::Inspector)] = {
        PanelId::Inspector, "Inspector", L"DETAILS", true, true, true, true, false, false, 230, 180, 326, 540, {960, 80, 1320, 680}, nullptr};
    panels_[static_cast<std::size_t>(PanelId::ContentBrowser)] = {
        PanelId::ContentBrowser, "ContentBrowser", L"CONTENT BROWSER", true, true, true, true, false, false, 240, 150, 740, 236, {180, 540, 980, 820}, nullptr};
    // Materials open in workspace document tabs, so these two panels start hidden.
    panels_[static_cast<std::size_t>(PanelId::MaterialEditor)] = {
        PanelId::MaterialEditor, "MaterialEditor", L"MATERIAL EDITOR", false, true, true, true, false, false, 230, 180, 326, 540, {920, 120, 1280, 640}, nullptr};
    panels_[static_cast<std::size_t>(PanelId::GraphicsSettings)] = {
        PanelId::GraphicsSettings, "GraphicsSettings", L"GRAPHICS SETTINGS", true, true, true, true, false, false, 230, 180, 326, 540, {940, 140, 1300, 680}, nullptr};
    panels_[static_cast<std::size_t>(PanelId::GraphicsDiagnostics)] = {
        PanelId::GraphicsDiagnostics, "GraphicsDiagnostics", L"RENDER DIAGNOSTICS", true, true, true, true, false, false, 240, 150, 420, 300, {240, 520, 760, 800}, nullptr};
    panels_[static_cast<std::size_t>(PanelId::MaterialGraph)] = {
        PanelId::MaterialGraph, "MaterialGraph", L"MATERIAL GRAPH", false, true, true, true, false, false, 320, 260, 620, 460, {200, 160, 880, 660}, nullptr};
    panels_[static_cast<std::size_t>(PanelId::PlaceActors)] = {
        PanelId::PlaceActors, "PlaceActors", L"PLACE ACTORS", true, true, true, true, false, false, 185, 220, 220, 480, {40, 120, 300, 700}, nullptr};
    panels_[static_cast<std::size_t>(PanelId::OutputLog)] = {
        PanelId::OutputLog, "OutputLog", L"OUTPUT LOG", true, true, true, true, false, false, 240, 150, 640, 260, {180, 540, 980, 820}, nullptr};

    activePreset_ = preset;
    root_ = BuildPresetTree(preset);
    focusedPanel_ = PanelId::Viewport;
}

std::unique_ptr<DockNode> WindowManager::BuildPresetTree(LayoutPreset preset) {
    if (preset == LayoutPreset::Compact) {
        auto tools = MakeLeaf({PanelId::PlaceActors}, PanelId::PlaceActors);
        auto viewport = MakeLeaf({PanelId::Viewport}, PanelId::Viewport);
        auto top = MakeSplit(true, 0.18f, std::move(tools), std::move(viewport));
        auto bottom = MakeLeaf({PanelId::ContentBrowser, PanelId::OutputLog}, PanelId::ContentBrowser);
        auto main = MakeSplit(false, 0.72f, std::move(top), std::move(bottom));
        auto outliner = MakeLeaf({PanelId::Outliner}, PanelId::Outliner);
        auto details = MakeLeaf({PanelId::Inspector, PanelId::MaterialEditor, PanelId::MaterialGraph, PanelId::GraphicsSettings, PanelId::GraphicsDiagnostics}, PanelId::Inspector);
        auto right = MakeSplit(false, 0.40f, std::move(outliner), std::move(details));
        return MakeSplit(true, 0.79f, std::move(main), std::move(right));
    }
    if (preset == LayoutPreset::Custom && savedCustomTree_) {
        return savedCustomTree_->Clone();
    }

    // Default layout: actor palette + viewport above a wide browser/log, with Outliner and Details on the right.
    auto placeActors = MakeLeaf({PanelId::PlaceActors}, PanelId::PlaceActors);
    auto viewport = MakeLeaf({PanelId::Viewport}, PanelId::Viewport);
    auto top = MakeSplit(true, 0.20f, std::move(placeActors), std::move(viewport));
    auto bottom = MakeLeaf({PanelId::ContentBrowser, PanelId::OutputLog}, PanelId::ContentBrowser);
    auto main = MakeSplit(false, 0.70f, std::move(top), std::move(bottom));
    auto outliner = MakeLeaf({PanelId::Outliner}, PanelId::Outliner);
    auto details = MakeLeaf({PanelId::Inspector, PanelId::MaterialEditor, PanelId::MaterialGraph, PanelId::GraphicsSettings, PanelId::GraphicsDiagnostics}, PanelId::Inspector);
    auto right = MakeSplit(false, 0.42f, std::move(outliner), std::move(details));
    return MakeSplit(true, 0.80f, std::move(main), std::move(right));
}

void WindowManager::ApplyPreset(LayoutPreset preset) {
    if (activePreset_ == LayoutPreset::Custom && root_) {
        savedCustomTree_ = root_->Clone();
    }
    DockAllFloating();
    for (auto& d : panels_) {
        d.visible = d.id != PanelId::MaterialEditor && d.id != PanelId::MaterialGraph;
        d.isFloating = false;
    }
    activePreset_ = preset;
    root_ = BuildPresetTree(preset);
    EnsureAllPanelsAccounted();
}

const EditorPanelDescriptor& WindowManager::Descriptor(PanelId id) const noexcept {
    const auto idx = static_cast<std::size_t>(id);
    return panels_[idx < panels_.size() ? idx : 1];
}

EditorPanelDescriptor& WindowManager::Descriptor(PanelId id) noexcept {
    const auto idx = static_cast<std::size_t>(id);
    return panels_[idx < panels_.size() ? idx : 1];
}

PanelId WindowManager::FindPanelByKey(const std::string& key) const noexcept {
    for (const auto& d : panels_) {
        if (d.key == key) return d.id;
    }
    return PanelId::Count;
}

void WindowManager::EnsureAllPanelsAccounted() {
    for (const auto& d : panels_) {
        if (d.isFloating) continue;
        if (!ContainsPanel(root_.get(), d.id)) {
            if (!root_) {
                root_ = MakeLeaf({d.id}, d.id);
            } else {
                DockNode* fallback = FindLeafContaining(PanelId::Inspector);
                if (!fallback) {
                    DockNode* cur = root_.get();
                    while (cur && cur->isSplit) cur = cur->second.get();
                    fallback = cur;
                }
                if (fallback && !fallback->isSplit) {
                    fallback->tabs.push_back(d.id);
                }
            }
        }
    }
}

void WindowManager::RefreshLeafGeometry(DockNode* node, const RECT& rect, const ThemeMetrics& metrics) {
    node->bounds = rect;
    node->splitterRect = {};
    const int hdrH = metrics.headerH;
    node->headerRect = {rect.left + 1, rect.top + 1, rect.right - 1, (std::min)(rect.bottom - 1, rect.top + 1 + hdrH)};
    node->contentRect = {rect.left + 1, node->headerRect.bottom, rect.right - 1, rect.bottom - 1};

    // Visible tabs inside this leaf
    std::vector<PanelId> visibleTabs;
    for (PanelId id : node->tabs) {
        const auto& d = Descriptor(id);
        if (d.visible && !d.isFloating) visibleTabs.push_back(id);
    }
    if (visibleTabs.empty()) return;

    auto activeIt = std::find(visibleTabs.begin(), visibleTabs.end(), node->activeTab);
    if (activeIt == visibleTabs.end()) {
        node->activeTab = visibleTabs.front();
    }

    const int btnSz = metrics.S(18);
    const int btnY = node->headerRect.top + (hdrH - btnSz) / 2;
    int rx = node->headerRect.right - metrics.padSm;
    const auto& activeDesc = Descriptor(node->activeTab);

    if (activeDesc.canClose) {
        node->closeBtnRect = {rx - btnSz, btnY, rx, btnY + btnSz};
        rx -= btnSz + metrics.S(3);
    } else {
        node->closeBtnRect = {};
    }
    if (activeDesc.canFloat) {
        node->floatBtnRect = {rx - btnSz, btnY, rx, btnY + btnSz};
        rx -= btnSz + metrics.S(4);
    } else {
        node->floatBtnRect = {};
    }

    node->tabRects.clear();
    const int availTabW = (std::max)(40, static_cast<int>(rx - node->headerRect.left - metrics.padSm));
    const int maxTabW = metrics.S(155);
    const int tabW = (std::max)(metrics.S(54), (std::min)(maxTabW, availTabW / static_cast<int>(visibleTabs.size())));
    int tx = node->headerRect.left + metrics.S(2);
    for (std::size_t i = 0; i < visibleTabs.size(); ++i) {
        const int rightEdge = (std::min)(rx - 2, tx + tabW);
        node->tabRects.push_back({tx, node->headerRect.top + metrics.S(2), rightEdge, node->headerRect.bottom});
        tx = rightEdge + metrics.S(2);
    }
}

void WindowManager::CollectVisibleLeavesAndSplitters(DockNode* node, const RECT& rect, const ThemeMetrics& metrics) {
    if (!node) return;
    node->bounds = rect;
    if (!node->isSplit) {
        if (!node->HasVisiblePanel(panels_)) return;
        RefreshLeafGeometry(node, rect, metrics);
        visibleLeaves_.push_back(node);
        return;
    }

    const bool hasFirst = node->first && node->first->HasVisiblePanel(panels_);
    const bool hasSecond = node->second && node->second->HasVisiblePanel(panels_);
    if (!hasFirst && !hasSecond) return;
    if (hasFirst && !hasSecond) {
        CollectVisibleLeavesAndSplitters(node->first.get(), rect, metrics);
        return;
    }
    if (!hasFirst && hasSecond) {
        CollectVisibleLeavesAndSplitters(node->second.get(), rect, metrics);
        return;
    }

    const int sp = metrics.splitterPx;
    if (node->verticalSplit) {
        const int totalW = (std::max)(1, static_cast<int>(rect.right - rect.left) - sp);
        const int minFirst = metrics.S(140);
        const int minSecond = metrics.S(140);
        int firstW = static_cast<int>(std::round(totalW * node->ratio));
        firstW = (std::clamp)(firstW, (std::min)(minFirst, totalW / 2), (std::max)(totalW / 2, totalW - minSecond));
        const RECT r1{rect.left, rect.top, rect.left + firstW, rect.bottom};
        const RECT rSp{r1.right, rect.top, r1.right + sp, rect.bottom};
        const RECT r2{rSp.right, rect.top, rect.right, rect.bottom};
        node->splitterRect = rSp;
        splitters_.push_back({node, rSp, true});
        CollectVisibleLeavesAndSplitters(node->first.get(), r1, metrics);
        CollectVisibleLeavesAndSplitters(node->second.get(), r2, metrics);
    } else {
        const int totalH = (std::max)(1, static_cast<int>(rect.bottom - rect.top) - sp);
        const int minFirst = metrics.S(110);
        const int minSecond = metrics.S(110);
        int firstH = static_cast<int>(std::round(totalH * node->ratio));
        firstH = (std::clamp)(firstH, (std::min)(minFirst, totalH / 2), (std::max)(totalH / 2, totalH - minSecond));
        const RECT r1{rect.left, rect.top, rect.right, rect.top + firstH};
        const RECT rSp{rect.left, r1.bottom, rect.right, r1.bottom + sp};
        const RECT r2{rect.left, rSp.bottom, rect.right, rect.bottom};
        node->splitterRect = rSp;
        splitters_.push_back({node, rSp, false});
        CollectVisibleLeavesAndSplitters(node->first.get(), r1, metrics);
        CollectVisibleLeavesAndSplitters(node->second.get(), r2, metrics);
    }
}

void WindowManager::ComputeLayout(const RECT& workspaceRect, const ThemeMetrics& metrics) {
    visibleLeaves_.clear();
    splitters_.clear();
    if (!root_) return;
    CollectVisibleLeavesAndSplitters(root_.get(), workspaceRect, metrics);
}

RECT WindowManager::PanelContentRect(PanelId id) const noexcept {
    const auto& d = Descriptor(id);
    if (!d.visible) return {};
    if (d.isFloating) {
        for (const auto& fh : floatingHosts_) {
            if (fh.panelId == id) return fh.clientContentRect;
        }
        return {};
    }
    for (const DockNode* leaf : visibleLeaves_) {
        if (leaf->activeTab == id) return leaf->contentRect;
    }
    return {};
}

bool WindowManager::IsPanelRenderedInMainWorkspace(PanelId id) const noexcept {
    const auto& d = Descriptor(id);
    if (!d.visible || d.isFloating) return false;
    for (const DockNode* leaf : visibleLeaves_) {
        if (leaf->activeTab == id) return true;
    }
    return false;
}

DockNode* WindowManager::FindLeafContaining(PanelId id) noexcept {
    return FindLeafInNode(root_.get(), id);
}

void WindowManager::RemovePanelFromTree(PanelId id) {
    RemoveFromNode(root_, id);
}

bool WindowManager::ActivatePanel(PanelId id, HWND mainWindow) {
    auto& d = Descriptor(id);
    d.visible = true;
    if (d.isFloating) {
        if (auto* fh = FindFloatingByPanel(id)) {
            if (IsIconic(fh->hwnd)) ShowWindow(fh->hwnd, SW_RESTORE);
            ShowWindow(fh->hwnd, SW_SHOW);
            SetForegroundWindow(fh->hwnd);
            focusedPanel_ = id;
            return true;
        }
        d.isFloating = false;
        d.hostHwnd = mainWindow;
    }
    if (!ContainsPanel(root_.get(), id)) {
        DockNode* leaf = visibleLeaves_.empty() ? nullptr : visibleLeaves_.front();
        DockPanel(id, leaf, DockZone::Center);
    }
    if (DockNode* leaf = FindLeafContaining(id)) {
        leaf->activeTab = id;
        focusedPanel_ = id;
        return true;
    }
    return false;
}

bool WindowManager::SetPanelVisible(PanelId id, bool visible, HWND mainWindow, WNDPROC floatProc, void* floatUserData) {
    auto& d = Descriptor(id);
    if (!visible) {
        d.visible = false;
        if (d.isFloating) {
            if (auto* fh = FindFloatingByPanel(id)) {
                RECT wr{};
                GetWindowRect(fh->hwnd, &wr);
                d.floatRect = wr;
                DestroyWindow(fh->hwnd);
                floatingHosts_.erase(std::remove_if(floatingHosts_.begin(), floatingHosts_.end(),
                    [id](const FloatingHostWindow& f) { return f.panelId == id; }), floatingHosts_.end());
            }
            d.hostHwnd = mainWindow;
            // Keep isFloating = false so restoring re-docks or lets user re-float cleanly
            d.isFloating = false;
            if (!ContainsPanel(root_.get(), id)) {
                DockPanel(id, visibleLeaves_.empty() ? nullptr : visibleLeaves_.front(), DockZone::Center);
            }
        }
        return true;
    }

    if (d.isFloating && floatProc) {
        return FloatPanel(id, d.floatRect, mainWindow, floatProc, floatUserData);
    }
    return ActivatePanel(id, mainWindow);
}

bool WindowManager::DockPanel(PanelId id, DockNode* targetLeaf, DockZone zone) {
    if (zone == DockZone::None) return false;
    auto& d = Descriptor(id);
    if (!d.canDock) return false;

    // Close existing floating host if panel was floating
    if (d.isFloating) {
        if (auto* fh = FindFloatingByPanel(id)) {
            RECT wr{};
            GetWindowRect(fh->hwnd, &wr);
            d.floatRect = wr;
            HWND mainOwner = GetWindow(fh->hwnd, GW_OWNER);
            d.hostHwnd = mainOwner;
            DestroyWindow(fh->hwnd);
            floatingHosts_.erase(std::remove_if(floatingHosts_.begin(), floatingHosts_.end(),
                [id](const FloatingHostWindow& f) { return f.panelId == id; }), floatingHosts_.end());
        }
        d.isFloating = false;
    }
    d.visible = true;

    if (!root_) {
        root_ = MakeLeaf({id}, id);
        activePreset_ = LayoutPreset::Custom;
        focusedPanel_ = id;
        return true;
    }

    if (!targetLeaf || targetLeaf->isSplit) {
        targetLeaf = visibleLeaves_.empty() ? FindLeafContaining(PanelId::Viewport) : visibleLeaves_.front();
        if (!targetLeaf) {
            DockNode* cur = root_.get();
            while (cur && cur->isSplit) cur = cur->first.get();
            targetLeaf = cur;
        }
    }
    if (!targetLeaf || targetLeaf->tabs.empty()) return false;
    if (targetLeaf->tabs.size() == 1 && targetLeaf->tabs.front() == id) {
        targetLeaf->activeTab = id;
        focusedPanel_ = id;
        return true;
    }

    // Resolve an anchor panel inside targetLeaf that is NOT `id` so pointer cannot dangle during removal
    PanelId anchorPanel = targetLeaf->tabs.front() == id ? targetLeaf->tabs[1] : targetLeaf->tabs.front();
    RemovePanelFromTree(id);
    DockNode* safeTarget = FindLeafContaining(anchorPanel);
    if (!safeTarget) {
        if (!root_) {
            root_ = MakeLeaf({id}, id);
        } else {
            root_ = MakeSplit(true, 0.3f, MakeLeaf({id}, id), std::move(root_));
        }
        activePreset_ = LayoutPreset::Custom;
        focusedPanel_ = id;
        return true;
    }

    if (zone == DockZone::Center) {
        safeTarget->tabs.push_back(id);
        safeTarget->activeTab = id;
    } else {
        auto existing = MakeLeaf({}, safeTarget->activeTab);
        existing->tabs = std::move(safeTarget->tabs);
        auto incoming = MakeLeaf({id}, id);

        safeTarget->isSplit = true;
        safeTarget->tabs.clear();
        if (zone == DockZone::Left) {
            safeTarget->verticalSplit = true;
            safeTarget->ratio = 0.28f;
            safeTarget->first = std::move(incoming);
            safeTarget->second = std::move(existing);
        } else if (zone == DockZone::Right) {
            safeTarget->verticalSplit = true;
            safeTarget->ratio = 0.72f;
            safeTarget->first = std::move(existing);
            safeTarget->second = std::move(incoming);
        } else if (zone == DockZone::Top) {
            safeTarget->verticalSplit = false;
            safeTarget->ratio = 0.32f;
            safeTarget->first = std::move(incoming);
            safeTarget->second = std::move(existing);
        } else { // Bottom
            safeTarget->verticalSplit = false;
            safeTarget->ratio = 0.68f;
            safeTarget->first = std::move(existing);
            safeTarget->second = std::move(incoming);
        }
    }

    activePreset_ = LayoutPreset::Custom;
    focusedPanel_ = id;
    return true;
}

RECT WindowManager::ClampRectToMonitors(const RECT& rc, int minW, int minH) noexcept {
    int w = (std::max)(minW, static_cast<int>(rc.right - rc.left));
    int h = (std::max)(minH, static_cast<int>(rc.bottom - rc.top));
    RECT probe = rc;
    HMONITOR mon = MonitorFromRect(&probe, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (mon && GetMonitorInfoW(mon, &mi)) {
        work = mi.rcWork;
    }
    const int workW = (std::max)(minW, static_cast<int>(work.right - work.left));
    const int workH = (std::max)(minH, static_cast<int>(work.bottom - work.top));
    w = (std::min)(w, workW);
    h = (std::min)(h, workH);
    const int x = (std::clamp)(static_cast<int>(rc.left), static_cast<int>(work.left), static_cast<int>(work.right) - w);
    const int y = (std::clamp)(static_cast<int>(rc.top), static_cast<int>(work.top), static_cast<int>(work.bottom) - h);
    return {x, y, x + w, y + h};
}

bool WindowManager::FloatPanel(PanelId id, RECT screenRect, HWND ownerWindow, WNDPROC floatProc, void* floatUserData) {
    auto& d = Descriptor(id);
    if (!d.canFloat) return false;
    if (auto* existing = FindFloatingByPanel(id)) {
        ShowWindow(existing->hwnd, SW_SHOW);
        if (IsIconic(existing->hwnd)) ShowWindow(existing->hwnd, SW_RESTORE);
        SetForegroundWindow(existing->hwnd);
        d.visible = true;
        d.isFloating = true;
        focusedPanel_ = id;
        return true;
    }

    if (!floatProc || !ownerWindow) return false;
    HINSTANCE inst = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(ownerWindow, GWLP_HINSTANCE));
    if (!inst) inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wcCheck{};
    wcCheck.cbSize = sizeof(wcCheck);
    if (!GetClassInfoExW(inst, kFloatWindowClass, &wcCheck)) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.hInstance = inst;
        wc.lpfnWndProc = floatProc;
        wc.lpszClassName = kFloatWindowClass;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.style = CS_DBLCLKS;
        RegisterClassExW(&wc);
    }

    const RECT safeRect = ClampRectToMonitors(screenRect, d.minWidth, d.minHeight);
    HWND floatHwnd = CreateWindowExW(WS_EX_TOOLWINDOW, kFloatWindowClass, d.title.c_str(),
        WS_OVERLAPPEDWINDOW | WS_POPUP | WS_CLIPCHILDREN,
        safeRect.left, safeRect.top, safeRect.right - safeRect.left, safeRect.bottom - safeRect.top,
        ownerWindow, nullptr, inst, floatUserData);
    if (!floatHwnd) return false;

    RemovePanelFromTree(id);
    d.visible = true;
    d.isFloating = true;
    d.floatRect = safeRect;
    d.hostHwnd = floatHwnd;

    FloatingHostWindow fh{};
    fh.panelId = id;
    fh.hwnd = floatHwnd;
    fh.dpi = GetDpiForWindow(floatHwnd);
    if (fh.dpi == 0) fh.dpi = 96;
    floatingHosts_.push_back(fh);

    ShowWindow(floatHwnd, SW_SHOW);
    UpdateWindow(floatHwnd);
    activePreset_ = LayoutPreset::Custom;
    focusedPanel_ = id;
    return true;
}

bool WindowManager::DockBackFromFloat(PanelId id, DockZone fallbackZone) {
    DockNode* target = FindLeafContaining(PanelId::Viewport);
    if (!target && !visibleLeaves_.empty()) target = visibleLeaves_.front();
    return DockPanel(id, target, fallbackZone);
}

void WindowManager::DockAllFloating() {
    auto copy = floatingHosts_;
    for (const auto& fh : copy) {
        DockBackFromFloat(fh.panelId, DockZone::Right);
    }
}

void WindowManager::DestroyAllFloating() {
    for (auto& fh : floatingHosts_) {
        if (fh.hwnd && IsWindow(fh.hwnd)) {
            RECT wr{};
            GetWindowRect(fh.hwnd, &wr);
            Descriptor(fh.panelId).floatRect = wr;
            DestroyWindow(fh.hwnd);
        }
    }
    floatingHosts_.clear();
}

FloatingHostWindow* WindowManager::FindFloatingByHwnd(HWND hwnd) noexcept {
    for (auto& fh : floatingHosts_) {
        if (fh.hwnd == hwnd) return &fh;
    }
    return nullptr;
}

FloatingHostWindow* WindowManager::FindFloatingByPanel(PanelId id) noexcept {
    for (auto& fh : floatingHosts_) {
        if (fh.panelId == id) return &fh;
    }
    return nullptr;
}

DockSplitterHandle* WindowManager::HitTestSplitter(int x, int y) noexcept {
    for (auto& s : splitters_) {
        if (PtIn(s.rect, x, y)) return &s;
    }
    return nullptr;
}

bool WindowManager::EvaluateDropTarget(POINT workspacePt, DockNode*& outLeaf, DockZone& outZone, RECT& outPreviewRect) const noexcept {
    outLeaf = nullptr;
    outZone = DockZone::None;
    outPreviewRect = {};
    for (DockNode* leaf : visibleLeaves_) {
        if (!PtIn(leaf->bounds, workspacePt)) continue;
        outLeaf = leaf;
        const RECT& b = leaf->bounds;
        const int w = (std::max)(1, static_cast<int>(b.right - b.left));
        const int h = (std::max)(1, static_cast<int>(b.bottom - b.top));
        const float nx = static_cast<float>(workspacePt.x - b.left) / w;
        const float ny = static_cast<float>(workspacePt.y - b.top) / h;

        if (nx < 0.22f) {
            outZone = DockZone::Left;
            outPreviewRect = {b.left, b.top, b.left + static_cast<int>(w * 0.35f), b.bottom};
        } else if (nx > 0.78f) {
            outZone = DockZone::Right;
            outPreviewRect = {b.right - static_cast<int>(w * 0.35f), b.top, b.right, b.bottom};
        } else if (ny < 0.22f) {
            outZone = DockZone::Top;
            outPreviewRect = {b.left, b.top, b.right, b.top + static_cast<int>(h * 0.35f)};
        } else if (ny > 0.78f) {
            outZone = DockZone::Bottom;
            outPreviewRect = {b.left, b.bottom - static_cast<int>(h * 0.35f), b.right, b.bottom};
        } else {
            outZone = DockZone::Center;
            outPreviewRect = b;
        }
        return true;
    }
    return false;
}

std::filesystem::path WindowManager::DefaultLayoutFilePath() {
    wchar_t buffer[MAX_PATH]{};
    const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return std::filesystem::path(buffer) / L"TransdersalEngine" / L"layouts.tlayout";
    }
    return std::filesystem::temp_directory_path() / L"TransdersalEngine" / L"layouts.tlayout";
}

bool WindowManager::ValidateTree(const DockNode* node, std::array<bool, static_cast<std::size_t>(PanelId::Count)>& seen) const {
    if (!node) return false;
    if (node->isSplit) {
        if (!std::isfinite(node->ratio) || node->ratio <= 0.05f || node->ratio >= 0.95f) return false;
        return ValidateTree(node->first.get(), seen) && ValidateTree(node->second.get(), seen);
    }
    if (node->tabs.empty()) return false;
    for (PanelId id : node->tabs) {
        const auto idx = static_cast<std::size_t>(id);
        if (idx >= seen.size() || seen[idx]) return false;
        seen[idx] = true;
    }
    return true;
}

void WindowManager::ResetPanelHostAssignments(HWND mainWindow) {
    for (auto& d : panels_) d.hostHwnd = mainWindow;
}

bool WindowManager::SaveLayouts(const std::filesystem::path& filePath, std::string* error) const {
    if (filePath.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(filePath.parent_path(), ec);
    if (ec) {
        if (error) *error = "Could not create layout folder: " + ec.message();
        return false;
    }

    std::filesystem::path tmp = filePath;
    tmp += L".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        out.imbue(std::locale::classic());
        if (!out) {
            if (error) *error = "Could not write layout file.";
            return false;
        }
        out << "TRANSDERSAL_LAYOUT 3\n";
        out << "preset " << static_cast<int>(activePreset_) << '\n';
        for (const auto& d : panels_) {
            RECT r = d.floatRect;
            if (d.isFloating) {
                for (const auto& fh : floatingHosts_) {
                    if (fh.panelId == d.id && fh.hwnd && IsWindow(fh.hwnd)) {
                        GetWindowRect(fh.hwnd, &r);
                        break;
                    }
                }
            }
            out << "P " << d.key << ' ' << (d.visible ? 1 : 0) << ' ' << (d.isFloating ? 1 : 0) << ' '
                << r.left << ' ' << r.top << ' ' << r.right << ' ' << r.bottom << '\n';
        }
        out << "TREE_BEGIN\n";
        WriteNodeRecursive(out, root_.get(), panels_);
        out << "TREE_END\n";
        out.flush();
        if (!out) {
            std::filesystem::remove(tmp, ec);
            if (error) *error = "Failed flushing layout file.";
            return false;
        }
    }

    std::filesystem::rename(tmp, filePath, ec);
    if (ec) {
        std::filesystem::remove(filePath, ec);
        ec.clear();
        std::filesystem::rename(tmp, filePath, ec);
        if (ec) {
            std::filesystem::remove(tmp, ec);
            if (error) *error = "Failed finalizing layout file.";
            return false;
        }
    }
    return true;
}

bool WindowManager::LoadLayouts(const std::filesystem::path& filePath, HWND mainWindow, WNDPROC floatProc, void* floatUserData, std::string* error) {
    if (!std::filesystem::exists(filePath)) return false;
    std::ifstream in(filePath);
    in.imbue(std::locale::classic());
    if (!in) return false;

    auto quarantineCorrupt = [&](const std::string& reason) {
        in.close();
        std::error_code ec;
        std::filesystem::path bak = filePath;
        bak += L".corrupt";
        std::filesystem::copy_file(filePath, bak, std::filesystem::copy_options::overwrite_existing, ec);
        Core::Log::Warning("Editor", "Invalid layout file backed up to .corrupt: " + reason);
        if (error) *error = reason;
        InitializeDefaults(LayoutPreset::Default);
        ResetPanelHostAssignments(mainWindow);
        return false;
    };

    std::string header;
    if (!std::getline(in, header)) return quarantineCorrupt("Empty layout file.");
    if (!header.empty() && header.back() == '\r') header.pop_back();
    if (header == "TRANSDERSAL_LAYOUT 2" || header == "TRANSDERSAL_LAYOUT 1") {
        // The workspace has gained a dedicated actor palette and output log. Migrate old saved trees
        // to the redesigned default once, instead of hiding the new panels in a fallback tab.
        InitializeDefaults(LayoutPreset::Default);
        ResetPanelHostAssignments(mainWindow);
        Core::Log::Info("Editor", "Migrated saved workspace to the Transdersal editor layout.");
        return false;
    }
    if (header != "TRANSDERSAL_LAYOUT 3") {
        return quarantineCorrupt("Unsupported layout version.");
    }

    std::array<EditorPanelDescriptor, static_cast<std::size_t>(PanelId::Count)> parsedDescs = panels_;
    std::array<bool, static_cast<std::size_t>(PanelId::Count)> seenPanelDecls{};
    int parsedPreset = 0;
    std::unique_ptr<DockNode> parsedTree;

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "preset") {
            if (!(ss >> parsedPreset)) return quarantineCorrupt("Invalid preset line.");
        } else if (tag == "P") {
            std::string key;
            int vis = 1, flt = 0;
            RECT rc{};
            if (!(ss >> key >> vis >> flt >> rc.left >> rc.top >> rc.right >> rc.bottom)) {
                return quarantineCorrupt("Malformed panel line.");
            }
            const PanelId id = FindPanelByKey(key);
            if (id == PanelId::Count) return quarantineCorrupt("Unknown panel key: " + key);
            const auto idx = static_cast<std::size_t>(id);
            if (seenPanelDecls[idx]) return quarantineCorrupt("Duplicate panel declaration: " + key);
            seenPanelDecls[idx] = true;
            parsedDescs[idx].visible = (vis != 0);
            parsedDescs[idx].isFloating = (flt != 0);
            parsedDescs[idx].floatRect = ClampRectToMonitors(rc, parsedDescs[idx].minWidth, parsedDescs[idx].minHeight);
        } else if (tag == "TREE_BEGIN") {
            parsedTree = ReadNodeRecursive(in, *this, 0);
            if (!parsedTree) return quarantineCorrupt("Malformed dock tree.");
            std::string endTag;
            if (!std::getline(in, endTag)) return quarantineCorrupt("Missing TREE_END.");
            if (!endTag.empty() && endTag.back() == '\r') endTag.pop_back();
            if (endTag != "TREE_END") return quarantineCorrupt("Expected TREE_END.");
        } else {
            return quarantineCorrupt("Unexpected layout token: " + tag);
        }
    }

    std::array<bool, static_cast<std::size_t>(PanelId::Count)> treeSeen{};
    if (!parsedTree || !ValidateTree(parsedTree.get(), treeSeen)) {
        return quarantineCorrupt("Invalid dock tree structure or duplicate tabs.");
    }
    for (std::size_t i = 0; i < seenPanelDecls.size(); ++i) {
        if (seenPanelDecls[i] && parsedDescs[i].isFloating && treeSeen[i]) {
            return quarantineCorrupt("Panel cannot be both docked and floating.");
        }
    }

    DestroyAllFloating();
    panels_ = parsedDescs;
    ResetPanelHostAssignments(mainWindow);
    root_ = std::move(parsedTree);
    activePreset_ = static_cast<LayoutPreset>((std::clamp)(parsedPreset, 0, 2));
    if (activePreset_ == LayoutPreset::Custom) savedCustomTree_ = root_->Clone();

    for (auto& d : panels_) {
        if (d.isFloating && d.visible) {
            if (floatProc && mainWindow) {
                FloatPanel(d.id, d.floatRect, mainWindow, floatProc, floatUserData);
            } else {
                // In headless tests without HWND, keep logical floating rect intact without dropping state
                d.isFloating = false;
            }
        }
    }
    EnsureAllPanelsAccounted();
    return true;
}

} // namespace Transdersal::EditorUI
