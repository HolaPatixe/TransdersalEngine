#include "MaterialGraphPanel.h"

#include "../Assets/MaterialGraphHlsl.h"
#include "../Editor/UndoSystem.h"

#include <d3d11.h>
#include <dxgi.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <imgui_node_editor.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <fstream>
#include <map>
#include <unordered_map>
#include <iterator>
#include <utility>

// ImGui intentionally hides this declaration in imgui_impl_win32.h to avoid
// including the Windows SDK there; applications forward-declare it locally.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
    HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

namespace Transdersal::EditorUI {
namespace {

namespace ed = ax::NodeEditor;
constexpr wchar_t kPanelClassName[] = L"TransdersalMaterialGraphPanel";
constexpr UINT_PTR kRenderTimerId = 731;
constexpr UINT kRenderTimerMs = 33;

template <typename T>
void SafeRelease(T*& value) {
    if (value) {
        value->Release();
        value = nullptr;
    }
}

std::uint64_t EditorPinId(std::uint64_t nodeId, std::uint64_t pinId) {
    // Pin ids are local to their graph node in the .tmat format. Mix both ids
    // into the editor's single 64-bit namespace without changing serialization.
    std::uint64_t value = nodeId + 0x9e3779b97f4a7c15ull;
    value ^= pinId + 0x9e3779b97f4a7c15ull + (value << 6u) + (value >> 2u);
    value ^= value >> 30u;
    value *= 0xbf58476d1ce4e5b9ull;
    value ^= value >> 27u;
    value *= 0x94d049bb133111ebull;
    value ^= value >> 31u;
    return value ? value : 1u;
}

std::uint64_t StablePathHash(const std::string& value) {
    std::uint64_t hash = 14695981039346656037ull;
    for (const unsigned char byte : value) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    return hash;
}

bool GetCompilerSourceLine(const std::string& diagnostics, std::size_t& outLine) {
    unsigned long line = 0;
    unsigned long column = 0;
    if (std::sscanf(diagnostics.c_str(), "material(%lu,%lu", &line, &column) == 2) {
        outLine = static_cast<std::size_t>(line);
        return line != 0;
    }
    const auto fileToken = diagnostics.find("material:");
    if (fileToken != std::string::npos &&
        std::sscanf(diagnostics.c_str() + fileToken, "material:%lu:%lu", &line, &column) == 2) {
        outLine = static_cast<std::size_t>(line);
        return line != 0;
    }
    return false;
}

std::uint64_t GraphNodeAtHlslLine(const std::string& hlsl, std::size_t targetLine) {
    if (targetLine == 0) return 0;
    constexpr char marker[] = "// Material Graph node ";
    std::size_t cursor = 0;
    std::uint64_t currentNode = 0;
    for (std::size_t line = 1; cursor <= hlsl.size(); ++line) {
        const auto end = hlsl.find('\n', cursor);
        const auto length = (end == std::string::npos ? hlsl.size() : end) - cursor;
        const std::string text = hlsl.substr(cursor, length);
        const auto markerAt = text.find(marker);
        if (markerAt != std::string::npos) {
            unsigned long long id = 0;
            if (std::sscanf(text.c_str() + markerAt, "// Material Graph node %llu", &id) == 1)
                currentNode = static_cast<std::uint64_t>(id);
        }
        if (line == targetLine) return currentNode;
        if (end == std::string::npos) break;
        cursor = end + 1;
    }
    return 0;
}

ImVec4 PinColor(Assets::GraphPinType type) {
    switch (type) {
    case Assets::GraphPinType::Float: return ImVec4(0.38f, 0.72f, 0.96f, 1.0f);
    case Assets::GraphPinType::Float2:
    case Assets::GraphPinType::UV: return ImVec4(0.46f, 0.82f, 0.73f, 1.0f);
    case Assets::GraphPinType::Float3: return ImVec4(0.87f, 0.73f, 0.38f, 1.0f);
    case Assets::GraphPinType::Float4:
    case Assets::GraphPinType::Color4: return ImVec4(0.88f, 0.53f, 0.72f, 1.0f);
    case Assets::GraphPinType::Texture2D: return ImVec4(0.70f, 0.56f, 0.92f, 1.0f);
    case Assets::GraphPinType::Boolean: return ImVec4(0.92f, 0.55f, 0.34f, 1.0f);
    case Assets::GraphPinType::Sampler: return ImVec4(0.74f, 0.80f, 0.88f, 1.0f);
    default: return ImVec4(0.52f, 0.59f, 0.61f, 1.0f);
    }
}

ImVec4 NodeColor(const std::string& type) {
    if (type == "MaterialOutput") return ImVec4(0.16f, 0.57f, 0.47f, 1.0f);
    if (type == "TextureSample" || type == "UVCoordinates") return ImVec4(0.42f, 0.35f, 0.69f, 1.0f);
    if (type.find("Constant") != std::string::npos || type.find("Parameter") != std::string::npos)
        return ImVec4(0.60f, 0.42f, 0.20f, 1.0f);
    return ImVec4(0.20f, 0.44f, 0.51f, 1.0f);
}

Assets::GraphNode MakeGraphNode(const Assets::GraphNodeTypeDescriptor& descriptor,
    const Assets::MaterialGraph& graph, const ImVec2& position) {
    return Assets::CreateGraphNode(descriptor, graph, {position.x, position.y});
}

bool IsLinkOnInput(const Assets::MaterialGraph& graph, std::uint64_t nodeId, std::uint64_t pinId) {
    return std::any_of(graph.links.begin(), graph.links.end(), [&](const Assets::GraphLink& link) {
        return link.inputNodeId == nodeId && link.inputPinId == pinId;
    });
}

void ApplyNodeEditorTheme() {
    ed::Style& style = ed::GetStyle();
    style.NodeRounding = 6.0f;
    style.NodePadding = ImVec4(9.0f, 8.0f, 9.0f, 8.0f);
    style.NodeBorderWidth = 1.0f;
    style.HoveredNodeBorderWidth = 1.5f;
    style.SelectedNodeBorderWidth = 2.0f;
    style.PinRounding = 1.0f;
    style.PinBorderWidth = 1.0f;
    style.LinkStrength = 70.0f;
    style.Colors[ed::StyleColor_NodeBg] = ImColor(28, 30, 32, 255);
    style.Colors[ed::StyleColor_Bg] = ImColor(21, 21, 22, 255);
    style.Colors[ed::StyleColor_Grid] = ImColor(62, 66, 70, 42);
    style.Colors[ed::StyleColor_NodeBg] = ImColor(30, 30, 32, 250);
    style.Colors[ed::StyleColor_NodeBorder] = ImColor(60, 60, 64, 220);
    style.Colors[ed::StyleColor_HovNodeBorder] = ImColor(45, 140, 235, 255);
    style.Colors[ed::StyleColor_SelNodeBorder] = ImColor(0, 112, 224, 255);
    style.Colors[ed::StyleColor_HovLinkBorder] = ImColor(45, 140, 235, 255);
    style.Colors[ed::StyleColor_SelLinkBorder] = ImColor(0, 112, 224, 255);
    style.Colors[ed::StyleColor_PinRect] = ImColor(0, 112, 224, 180);
    style.Colors[ed::StyleColor_PinRectBorder] = ImColor(45, 140, 235, 220);
}

const char* NodeCategoryForType(const std::string& type) {
    if (type == "MaterialOutput") return "Material";
    if (type == "Comment" || type == "Reroute") return "Utility";
    if (type.find("Constraint") != std::string::npos) return "Utility";
    if (type.find("Texture") != std::string::npos) return "Textures";
    if (type.find("UV") != std::string::npos) return "Coordinates";
    if (type.find("Parameter") != std::string::npos) return "Parameters";
    if (type.find("Constant") != std::string::npos) return "Constants";
    if (type.find("Vertex") != std::string::npos || type.find("World") != std::string::npos ||
        type.find("Object") != std::string::npos || type.find("Camera") != std::string::npos ||
        type.find("Pixel") != std::string::npos || type.find("View") != std::string::npos ||
        type.find("Reflection") != std::string::npos) return "Coordinates";
    return "Math";
}

const char* NodeDescriptionForType(const std::string& type) {
    if (type == "MaterialOutput") return "Final surface result. Connect color, metallic, roughness and normals here.";
    if (type == "Comment") return "Comment box for organising the graph. It never generates shader code.";
    if (type == "Reroute") return "Moves a cable without changing the result. Use it to tidy long connections.";
    if (type == "FloatConstant") return "Single scalar value written into the generated shader.";
    if (type == "Float2Constant") return "Two component vector constant.";
    if (type == "Float3Constant") return "Three component vector constant. Good for directions and colors.";
    if (type == "Float4Constant") return "Four component vector constant.";
    if (type == "ColorConstant") return "Color constant with an inline color picker.";
    if (type == "ScalarParameter") return "Exposed scalar that material instances can override.";
    if (type == "VectorParameter") return "Exposed color or vector that material instances can override.";
    if (type == "TextureParameter") return "Exposed texture reference that material instances can override.";
    if (type == "TextureSample") return "Samples a texture asset. Outputs RGBA, RGB and Alpha.";
    if (type == "UVCoordinates") return "Texture coordinates of the mesh.";
    if (type == "Multiply") return "Multiplies two values component by component.";
    if (type == "Add") return "Adds two values component by component.";
    if (type == "Lerp") return "Blends A and B by Alpha.";
    if (type == "Clamp") return "Clamps a value between Min and Max.";
    if (type == "Saturate") return "Clamps a value into the 0 to 1 range.";
    if (type == "Power") return "Raises Base to Exponent.";
    if (type == "DotProduct") return "Dot product of two vectors.";
    if (type == "Normalize") return "Returns the unit length version of a vector.";
    return "Material graph node.";
}

bool ContainsNoCase(const std::string& hay, const char* needle) {
    if (!needle || !*needle) return true;
    std::string a = hay, b = needle;
    std::transform(a.begin(), a.end(), a.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::transform(b.begin(), b.end(), b.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return a.find(b) != std::string::npos;
}



} // namespace

MaterialGraphPanel::MaterialGraphPanel(HWND host, EditorState* state)
    : host_(host), state_(state) {
    if (!host_) return;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &MaterialGraphPanel::WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kPanelClassName;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return;

    hwnd_ = CreateWindowExW(0, kPanelClassName, L"Material Graph",
        WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
        0, 0, 1, 1, host_, nullptr, wc.hInstance, this);
    if (hwnd_) SetTimer(hwnd_, kRenderTimerId, kRenderTimerMs, nullptr);
}

MaterialGraphPanel::~MaterialGraphPanel() {
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
    else ShutdownGraphics();
}

void MaterialGraphPanel::SetBounds(int x, int y, int width, int height) {
    if (!hwnd_ || width <= 0 || height <= 0) return;
    SetWindowPos(hwnd_, nullptr, x, y, width, height,
        SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOCOPYBITS);
    Invalidate();
}

void MaterialGraphPanel::Show(bool visible) {
    if (!hwnd_) return;
    ShowWindow(hwnd_, visible ? SW_SHOWNA : SW_HIDE);
    if (visible) Invalidate();
}

void MaterialGraphPanel::Invalidate() const {
    if (hwnd_ && IsWindow(hwnd_)) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MaterialGraphPanel::SyncFromMaterial() {
    if (!state_ || !state_->hasEditingMaterial) {
        if (previewInitialized_ && !previewMaterialPath_.empty())
            previewViewport_.ClearMaterialOverride(previewMaterialPath_);
        previewMaterialPath_.clear();
        materialPath_.clear();
        compileError_.clear();
        compiledHlslPreview_.clear();
        validationErrors_.clear();
        validationWarnings_.clear();
        graphValidated_ = false;
        compilePending_ = false;
        needsInitialCompile_ = false;
        selectedNodeId_ = 0;
        ResetNodeEditor();
        Invalidate();
        return;
    }

    const std::string path = state_->editingMaterialRelPath.generic_u8string();
    if (path != materialPath_) {
        if (previewInitialized_ && !previewMaterialPath_.empty() && previewMaterialPath_ != path) {
            previewViewport_.ClearMaterialOverride(previewMaterialPath_);
            previewMaterialPath_.clear();
        }
        materialPath_ = path;
        compileError_.clear();
        compiledHlslPreview_.clear();
        validationErrors_.clear();
        validationWarnings_.clear();
        graphValidated_ = false;
        compilePending_ = false;
        selectedNodeId_ = 0;
        labelEditNode_ = 0;
        textureEditNode_ = 0;
        ResetNodeEditor();
        fitGraphOnNextFrame_ = true;
    }

    auto& graph = state_->editingMaterial.graph;
    needsInitialCompile_ = state_->editingMaterial.useGraph;
    previewPrimitive_ = (std::clamp)(static_cast<int>(state_->editingMaterial.previewPrimitive), 0, 3);
    if (previewInitialized_) {
        if (auto* mesh = previewScene_.Find(previewMeshId_)) {
            if (auto* component = mesh->FindComponent(Gameplay::ComponentType::StaticMesh))
                component->primitive = static_cast<Gameplay::PrimitiveType>(previewPrimitive_);
        }
    }

    if (nodeEditor_) {
        ed::SetCurrentEditor(nodeEditor_);
        for (const auto& node : graph.nodes) {
            ed::SetNodePosition(ed::NodeId(static_cast<std::uintptr_t>(node.id)),
                ImVec2(node.position.x, node.position.y));
        }
        if (FindNode(selectedNodeId_))
            ed::SelectNode(ed::NodeId(static_cast<std::uintptr_t>(selectedNodeId_)));
    }
    Invalidate();
}

void MaterialGraphPanel::MarkDirty() {
    if (state_) state_->materialDirty = true;
    Invalidate();
    if (host_ && IsWindow(host_)) InvalidateRect(host_, nullptr, FALSE);
}

void MaterialGraphPanel::RefreshMaterialPreview() {
    ApplyMaterialPreview();
}

bool MaterialGraphPanel::CreateGraphics() {
    if (!hwnd_) return false;
    RECT client{};
    GetClientRect(hwnd_, &client);

    DXGI_SWAP_CHAIN_DESC swapDesc{};
    swapDesc.BufferDesc.Width = (std::max)(1L, client.right - client.left);
    swapDesc.BufferDesc.Height = (std::max)(1L, client.bottom - client.top);
    swapDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swapDesc.BufferDesc.RefreshRate.Numerator = 60;
    swapDesc.BufferDesc.RefreshRate.Denominator = 1;
    swapDesc.SampleDesc.Count = 1;
    swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapDesc.BufferCount = 2;
    swapDesc.OutputWindow = hwnd_;
    swapDesc.Windowed = TRUE;
    swapDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    constexpr D3D_FEATURE_LEVEL levelsWith11_1[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
    };
    constexpr D3D_FEATURE_LEVEL levelsWithout11_1[] = {
        D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
    };
    D3D_FEATURE_LEVEL obtained{};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levelsWith11_1, static_cast<UINT>(std::size(levelsWith11_1)), D3D11_SDK_VERSION,
        &swapDesc, &swapChain_, &device_, &obtained, &deviceContext_);
    if (hr == E_INVALIDARG) {
        SafeRelease(swapChain_);
        SafeRelease(deviceContext_);
        SafeRelease(device_);
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            levelsWithout11_1, static_cast<UINT>(std::size(levelsWithout11_1)), D3D11_SDK_VERSION,
            &swapDesc, &swapChain_, &device_, &obtained, &deviceContext_);
    }
    if (FAILED(hr)) {
        SafeRelease(swapChain_);
        SafeRelease(deviceContext_);
        SafeRelease(device_);
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            levelsWithout11_1, static_cast<UINT>(std::size(levelsWithout11_1)), D3D11_SDK_VERSION,
            &swapDesc, &swapChain_, &device_, &obtained, &deviceContext_);
    }
    if (FAILED(hr) || !CreateRenderTarget()) {
        compileError_ = "Could not initialize the Direct3D 11 material editor.";
        ShutdownGraphics();
        return false;
    }

    IMGUI_CHECKVERSION();
    imguiContext_ = ImGui::CreateContext();
    if (!imguiContext_) {
        ShutdownGraphics();
        return false;
    }
    ImGui::SetCurrentContext(imguiContext_);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGuiStyle& style = ImGui::GetStyle();
    ImGui::StyleColorsDark(&style);
    style.WindowPadding = ImVec2(0.0f, 0.0f);
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(8.0f, 7.0f);
    style.WindowRounding = 0.0f;
    style.ChildRounding = 3.0f;
    style.FrameRounding = 3.0f;
    style.PopupRounding = 3.0f;
    style.ScrollbarRounding = 4.0f;
    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = ImVec4(0.82f, 0.88f, 0.86f, 1.0f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.42f, 0.49f, 0.48f, 1.0f);
    colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.070f, 0.070f, 1.0f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.070f, 0.087f, 0.087f, 1.0f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.075f, 0.091f, 0.090f, 0.98f);
    colors[ImGuiCol_Border] = ImVec4(0.18f, 0.26f, 0.25f, 0.85f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.105f, 0.135f, 0.132f, 1.0f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.14f, 0.24f, 0.22f, 1.0f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.14f, 0.31f, 0.27f, 1.0f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.055f, 0.070f, 0.070f, 1.0f);
    colors[ImGuiCol_Button] = ImVec4(0.10f, 0.22f, 0.20f, 1.0f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.13f, 0.37f, 0.31f, 1.0f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.17f, 0.48f, 0.38f, 1.0f);
    colors[ImGuiCol_Header] = ImVec4(0.11f, 0.27f, 0.24f, 1.0f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.14f, 0.39f, 0.33f, 1.0f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.16f, 0.47f, 0.38f, 1.0f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.26f, 0.91f, 0.67f, 1.0f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.23f, 0.76f, 0.59f, 1.0f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.30f, 0.95f, 0.70f, 1.0f);
    colors[ImGuiCol_Separator] = ImVec4(0.18f, 0.28f, 0.26f, 1.0f);

    if (!ImGui_ImplWin32_Init(hwnd_)) {
        ShutdownGraphics();
        return false;
    }
    imguiWin32Ready_ = true;
    if (!ImGui_ImplDX11_Init(device_, deviceContext_)) {
        ShutdownGraphics();
        return false;
    }
    imguiDx11Ready_ = true;

    CreateNodeEditorContext();
    if (!nodeEditor_) {
        ShutdownGraphics();
        return false;
    }
    ed::SetCurrentEditor(nodeEditor_);
    ApplyNodeEditorTheme();
    return true;
}

bool MaterialGraphPanel::CreateRenderTarget() {
    if (!device_ || !swapChain_) return false;
    ID3D11Texture2D* backBuffer = nullptr;
    const HRESULT hr = swapChain_->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer));
    if (FAILED(hr) || !backBuffer) return false;
    const HRESULT targetResult = device_->CreateRenderTargetView(backBuffer, nullptr, &renderTarget_);
    SafeRelease(backBuffer);
    return SUCCEEDED(targetResult);
}

void MaterialGraphPanel::ResizeGraphics(UINT width, UINT height) {
    if (!swapChain_ || width == 0 || height == 0) return;
    if (deviceContext_) deviceContext_->OMSetRenderTargets(0, nullptr, nullptr);
    SafeRelease(renderTarget_);
    const HRESULT hr = swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    if (SUCCEEDED(hr)) CreateRenderTarget();
}

void MaterialGraphPanel::ShutdownGraphics() {
    if (imguiContext_) ImGui::SetCurrentContext(imguiContext_);
    if (nodeEditor_) {
        ed::DestroyEditor(nodeEditor_);
        nodeEditor_ = nullptr;
    }
    if (imguiContext_) {
        ImGui::SetCurrentContext(imguiContext_);
        if (imguiDx11Ready_) ImGui_ImplDX11_Shutdown();
        if (imguiWin32Ready_) ImGui_ImplWin32_Shutdown();
        imguiDx11Ready_ = false;
        imguiWin32Ready_ = false;
        ImGui::DestroyContext(imguiContext_);
        imguiContext_ = nullptr;
    }
    SafeRelease(renderTarget_);
    if (deviceContext_) deviceContext_->ClearState();
    SafeRelease(swapChain_);
    SafeRelease(deviceContext_);
    SafeRelease(device_);
}

void MaterialGraphPanel::ResetNodeEditor() {
    if (!imguiContext_ || !device_) return;
    ImGui::SetCurrentContext(imguiContext_);
    if (nodeEditor_) ed::DestroyEditor(nodeEditor_);
    nodeEditor_ = nullptr;
    UpdateNodeEditorSettingsPath();
    CreateNodeEditorContext();
    if (!nodeEditor_) return;
    ed::SetCurrentEditor(nodeEditor_);
    if (!state_ || !state_->hasEditingMaterial) return;
    for (const auto& node : state_->editingMaterial.graph.nodes) {
        ed::SetNodePosition(ed::NodeId(static_cast<std::uintptr_t>(node.id)),
            ImVec2(node.position.x, node.position.y));
    }
}

void MaterialGraphPanel::UpdateNodeEditorSettingsPath() {
    if (!state_ || materialPath_.empty() || state_->project.rootPath.empty()) {
        nodeSettingsPath_.clear();
        return;
    }
    const auto hash = StablePathHash(materialPath_);
    nodeSettingsPath_ = state_->project.rootPath / "Saved" / "Editor" / "MaterialGraphs" /
        (std::to_string(hash) + ".json");
}

void MaterialGraphPanel::CreateNodeEditorContext() {
    if (nodeSettingsPath_.empty()) UpdateNodeEditorSettingsPath();
    ed::Config config;
    config.SettingsFile = nullptr;
    config.SaveSettings = &MaterialGraphPanel::SaveNodeEditorSettings;
    config.LoadSettings = &MaterialGraphPanel::LoadNodeEditorSettings;
    config.UserPointer = this;
    config.NavigateButtonIndex = 2; // middle mouse pans the graph
    config.ContextMenuButtonIndex = 1;
    config.EnableSmoothZoom = true;
    config.SmoothZoomPower = 1.12f;
    config.CustomZoomLevels.push_back(0.40f);
    config.CustomZoomLevels.push_back(0.55f);
    config.CustomZoomLevels.push_back(0.70f);
    config.CustomZoomLevels.push_back(0.85f);
    config.CustomZoomLevels.push_back(1.00f);
    config.CustomZoomLevels.push_back(1.20f);
    config.CustomZoomLevels.push_back(1.50f);
    nodeEditor_ = ed::CreateEditor(&config);
    if (nodeEditor_) {
        ed::SetCurrentEditor(nodeEditor_);
        ApplyNodeEditorTheme();
        ed::EnableShortcuts(true);
    }
}

bool MaterialGraphPanel::SaveNodeEditorSettings(const char* data, std::size_t size,
    ed::SaveReasonFlags, void* userPointer) {
    auto* panel = static_cast<MaterialGraphPanel*>(userPointer);
    if (!panel || panel->nodeSettingsPath_.empty() || (!data && size != 0)) return false;
    std::error_code error;
    std::filesystem::create_directories(panel->nodeSettingsPath_.parent_path(), error);
    if (error) return false;
    std::ofstream file(panel->nodeSettingsPath_, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    if (size != 0) file.write(data, static_cast<std::streamsize>(size));
    return file.good();
}

std::size_t MaterialGraphPanel::LoadNodeEditorSettings(char* data, void* userPointer) {
    auto* panel = static_cast<MaterialGraphPanel*>(userPointer);
    if (!panel || panel->nodeSettingsPath_.empty()) return 0;
    std::ifstream file(panel->nodeSettingsPath_, std::ios::binary);
    if (!file) return 0;
    file.seekg(0, std::ios::end);
    const auto end = file.tellg();
    if (end <= 0) return 0;
    const auto size = static_cast<std::size_t>(end);
    if (!data) return size;
    file.seekg(0, std::ios::beg);
    file.read(data, static_cast<std::streamsize>(size));
    return file ? size : 0;
}

void MaterialGraphPanel::RenderFrame() {
    if (!imguiContext_ || !deviceContext_ || !renderTarget_ || !swapChain_) return;
    ImGui::SetCurrentContext(imguiContext_);
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    DrawInterface();
    ImGui::Render();

    const float clearColor[4] = {0.055f, 0.070f, 0.070f, 1.0f};
    deviceContext_->OMSetRenderTargets(1, &renderTarget_, nullptr);
    deviceContext_->ClearRenderTargetView(renderTarget_, clearColor);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    const HRESULT hr = swapChain_->Present(1, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        compileError_ = "Direct3D device was reset. Reopen the Material Graph panel.";
    }
}

void MaterialGraphPanel::DrawEmbedded() {
    if (!nodeEditor_) {
        CreateNodeEditorContext();
        SyncFromMaterial();
    }
    DrawInterface();
}

void MaterialGraphPanel::DrawInterface() {
    ImGuiIO& io = ImGui::GetIO();
    std::string pendingAddType;
    if (state_ && state_->hasEditingMaterial) {
        const auto key = state_->editingMaterialRelPath.lexically_normal();
        auto document = std::find_if(state_->openMaterialDocuments.begin(), state_->openMaterialDocuments.end(), [&](const OpenMaterialDocument& item) {
            return item.relativePath.lexically_normal() == key;
        });
        if (document == state_->openMaterialDocuments.end()) {
            state_->openMaterialDocuments.push_back({state_->editingMaterialRelPath, state_->editingMaterial, state_->materialDirty});
        } else if (state_->materialDirty || document->dirty != state_->materialDirty) {
            document->material = state_->editingMaterial;
            document->dirty = state_->materialDirty;
        }
    }
    if (state_ && state_->hasEditingMaterial && needsInitialCompile_) {
        needsInitialCompile_ = false;
        ValidateAndCacheShader();
    } else if (compilePending_ && state_ && state_->hasEditingMaterial) {
        ValidateAndCacheShader();
    }
    if (hwnd_) {
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(io.DisplaySize);
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
            ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoScrollbar;
        ImGui::Begin("Material Graph Workspace", nullptr, flags);
    } else {
        ImGui::BeginChild("MaterialGraphWorkspaceEmbedded", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_NoScrollbar);
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 12.0f));
    ImGui::BeginChild("MaterialHeader", ImVec2(0.0f, 108.0f), false);
    ImGui::TextColored(ImVec4(0.24f, 0.91f, 0.69f, 1.0f), "TRANSDERSAL  /  MATERIAL LAB");
    ImGui::SameLine(0.0f, 18.0f);
    if (state_ && state_->hasEditingMaterial) {
        ImGui::TextUnformatted(state_->editingMaterial.name.c_str());
        ImGui::SameLine(0.0f, 8.0f);
        if (!materialPath_.empty()) ImGui::TextDisabled("%s", materialPath_.c_str());
        ImGui::SameLine(0.0f, 12.0f);
        ImGui::TextColored(state_->materialDirty ? ImVec4(0.95f, 0.72f, 0.35f, 1.0f)
            : ImVec4(0.43f, 0.64f, 0.57f, 1.0f), state_->materialDirty ? "UNSAVED" : "SAVED");
        ImGui::SameLine(0.0f, 12.0f);
        if (!compileError_.empty()) {
            ImGui::TextColored(ImVec4(0.95f, 0.36f, 0.33f, 1.0f), "COMPILE ERROR");
        } else if (compilePending_) {
            ImGui::TextColored(ImVec4(0.91f, 0.78f, 0.42f, 1.0f), "COMPILING");
        } else if (graphValidated_) {
            ImGui::TextColored(ImVec4(0.36f, 0.87f, 0.64f, 1.0f), "SHADER OK");
        } else {
            ImGui::TextDisabled("NOT COMPILED");
        }
        ImGui::SameLine(0.0f, 14.0f);
        if (ImGui::Button("Save") && state_->actions.saveMaterial) state_->actions.saveMaterial();
        const std::string activeMaterialKey = state_->editingMaterialRelPath.generic_u8string();
        const bool canUndoMaterial = state_->history.CanUndo(activeMaterialKey);
        const bool canRedoMaterial = state_->history.CanRedo(activeMaterialKey);
        ImGui::SameLine();
        if (!canUndoMaterial) ImGui::BeginDisabled();
        if (ImGui::Button("Undo") && state_->actions.undo) state_->actions.undo();
        if (!canUndoMaterial) ImGui::EndDisabled();
        ImGui::SameLine();
        if (!canRedoMaterial) ImGui::BeginDisabled();
        if (ImGui::Button("Redo") && state_->actions.redo) state_->actions.redo();
        if (!canRedoMaterial) ImGui::EndDisabled();
    } else {
        ImGui::TextDisabled("No material selected");
    }

    ImGui::Spacing();
    ImGui::Separator();
    if (state_ && state_->hasEditingMaterial) {
        ImGui::AlignTextToFramePadding();
        bool useGraph = state_->editingMaterial.useGraph;
        if (state_->editingMaterial.isMaterialInstance) ImGui::BeginDisabled();
        if (ImGui::Checkbox("Use material graph", &useGraph)) ToggleUseGraph();
        ImGui::SameLine();
        DrawNodePicker("AddMaterialNode", pendingAddType);
        if (state_->editingMaterial.isMaterialInstance) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Validate graph")) ValidateAndCacheShader();
        ImGui::SameLine();
        if (ImGui::Button("Compile DX11")) ValidateAndCacheShader();
        ImGui::SameLine();
        if (ImGui::Button(showShaderPreview_ ? "Hide HLSL" : "View HLSL")) {
            showShaderPreview_ = !showShaderPreview_;
            if (showShaderPreview_ && !graphValidated_) ValidateAndCacheShader();
        }
        ImGui::SameLine();
        if (ImGui::Button("Fit Graph")) fitGraphOnNextFrame_ = true;
        ImGui::SameLine();
        if (ImGui::Button(showPreviewPanel_ ? "Preview On" : "Preview Off")) showPreviewPanel_ = !showPreviewPanel_;
        ImGui::SameLine();
        if (ImGui::Button(showInspectorPanel_ ? "Details On" : "Details Off")) showInspectorPanel_ = !showInspectorPanel_;
        ImGui::SameLine();
        ImGui::TextDisabled("%zu nodes  /  %zu links", state_->editingMaterial.graph.nodes.size(),
            state_->editingMaterial.graph.links.size());
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    if (!state_ || !state_->hasEditingMaterial) {
        ImGui::SetCursorPos(ImVec2(28.0f, 132.0f));
        ImGui::TextColored(ImVec4(0.50f, 0.72f, 0.66f, 1.0f),
            "Select or create a .tmat asset to edit its material graph.");
        // Embedded mode opened a child window, so close it with EndChild.
        if (hwnd_) ImGui::End();
        else ImGui::EndChild();
        return;
    }

    const float footerHeight = showShaderPreview_ ? 182.0f : 0.0f;
    const float contentHeight = (std::max)(80.0f, ImGui::GetContentRegionAvail().y - footerHeight);
    const float availableWidth = ImGui::GetContentRegionAvail().x;
    constexpr float splitterWidth = 6.0f;
    constexpr float panelGap = 4.0f;
    constexpr float minimumCanvasWidth = 180.0f;
    const float sideBudget = (std::max)(0.0f, availableWidth - minimumCanvasWidth - 2.0f * (splitterWidth + panelGap));
    float previewWidth = showPreviewPanel_ ? (std::clamp)(previewPanelWidth_, 180.0f, 380.0f) : 0.0f;
    float inspectorWidth = showInspectorPanel_ ? (std::clamp)(inspectorPanelWidth_, 230.0f, 420.0f) : 0.0f;
    previewWidth = (std::min)(previewWidth, sideBudget * 0.42f);
    inspectorWidth = (std::min)(inspectorWidth, sideBudget - previewWidth);
    const float sideSplitters = (showPreviewPanel_ ? splitterWidth + panelGap : 0.0f) +
        (showInspectorPanel_ ? splitterWidth + panelGap : 0.0f);
    float canvasWidth = (std::max)(minimumCanvasWidth,
        availableWidth - previewWidth - inspectorWidth - sideSplitters);
    if (showPreviewPanel_) {
    ImGui::BeginChild("MaterialPreview", ImVec2(previewWidth, contentHeight), true);
    DrawPreviewViewport();
    ImGui::EndChild();
    ImGui::SameLine(0.0f, panelGap);
    ImGui::InvisibleButton("##PreviewCanvasSplitter", ImVec2(splitterWidth, contentHeight));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if (ImGui::IsItemActive())
        previewPanelWidth_ = (std::clamp)(previewPanelWidth_ + io.MouseDelta.x, 180.0f, 380.0f);
    ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
        ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_ButtonActive : ImGuiCol_Border), 2.0f);
    ImGui::SameLine(0.0f, panelGap);
    }
    ImGui::BeginChild("GraphCanvas", ImVec2(canvasWidth, contentHeight), true,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (nodeEditor_) {
        ed::SetCurrentEditor(nodeEditor_);
        ed::PushStyleColor(ed::StyleColor_Bg, ImVec4(0.045f, 0.057f, 0.057f, 1.0f));

        // Unreal-style navigation: a left drag on the empty canvas pans the view.
        const bool hoveringNode = ed::GetHoveredNode() ? true : false;
        const bool hoveringPin = ed::GetHoveredPin() ? true : false;
        if (!panningCanvas_ && !hoveringNode && !hoveringPin && ImGui::IsWindowHovered() &&
            ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            panningCanvas_ = true;
            canvasPanStartX_ = io.MousePos.x;
            canvasPanStartY_ = io.MousePos.y;
        }
        if (panningCanvas_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) panningCanvas_ = false;
        const bool injectedPan = panningCanvas_ && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f);
        if (injectedPan) {
            io.MouseDown[ImGuiMouseButton_Middle] = true;
            io.MouseClickedPos[ImGuiMouseButton_Middle] = ImVec2(canvasPanStartX_, canvasPanStartY_);
        }

        ed::Begin("MaterialGraphCanvas", ImGui::GetContentRegionAvail());

        if (!pendingAddType.empty()) {
            const ImVec2 canvasTopLeft = ImGui::GetWindowPos();
            const ImVec2 canvasSize = ImGui::GetWindowSize();
            const ImVec2 canvasCenter(canvasTopLeft.x + canvasSize.x * 0.45f,
                canvasTopLeft.y + canvasSize.y * 0.45f);
            const ImVec2 at = ed::ScreenToCanvas(canvasCenter);
            AddNode(pendingAddType, at);
            pendingAddType.clear();
        }

        // Drop assets dragged from the Content Browser onto the canvas.
        {
            const ImVec2 canvasMin = ImGui::GetWindowPos();
            const ImVec2 canvasMax(canvasMin.x + ImGui::GetWindowSize().x,
                canvasMin.y + ImGui::GetWindowSize().y);
            if (!state_->editingMaterial.isMaterialInstance &&
                ImGui::BeginDragDropTargetCustom(ImRect(canvasMin, canvasMax), ImGui::GetID("##MaterialGraphAssetDrop"))) {
                const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("TD_ASSET_PATH",
                    ImGuiDragDropFlags_AcceptBeforeDelivery);
                if (payload && payload->Data) {
                    ImGui::GetWindowDrawList()->AddRect(canvasMin, canvasMax,
                        IM_COL32(86, 156, 255, 255), 3.0f, 0, 2.0f);
                    if (payload->IsDelivery()) {
                        const std::string droppedPath(static_cast<const char*>(payload->Data));
                        HandleAssetDrop(droppedPath, ed::ScreenToCanvas(ImGui::GetIO().MousePos));
                    }
                }
                ImGui::EndDragDropTarget();
            }
        }

        // Dragging a cable from a pin into empty space opens the node menu,
        // then the new node connects to that pin automatically.
        if (!state_->editingMaterial.isMaterialInstance && !ImGui::IsPopupOpen("##CreateMaterialNode")) {
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                const auto hoveredPin = ed::GetHoveredPin();
                const PinRef source = hoveredPin
                    ? FindEditorPin(static_cast<std::uint64_t>(hoveredPin.Get())) : PinRef{};
                pendingPinNode_ = source.nodeId;
                pendingPinId_ = source.pinId;
                pendingPinIsOutput_ = source.isOutput;
                pendingPinType_ = source.type;
            }
            if (pendingPinNode_ != 0 && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                const auto& links = state_->editingMaterial.graph.links;
                const bool alreadyLinked = std::any_of(links.begin(), links.end(), [&](const Assets::GraphLink& link) {
                    return pendingPinIsOutput_
                        ? (link.outputNodeId == pendingPinNode_ && link.outputPinId == pendingPinId_)
                        : (link.inputNodeId == pendingPinNode_ && link.inputPinId == pendingPinId_);
                });
                if (alreadyLinked) {
                    pendingPinNode_ = 0;
                } else {
                    const ImVec2 at = ed::ScreenToCanvas(io.MousePos);
                    createNodeAtX_ = at.x;
                    createNodeAtY_ = at.y;
                    ImGui::OpenPopup("##CreateMaterialNode");
                }
            }
        }

        const auto& graph = state_->editingMaterial.graph;
        for (const auto& node : graph.nodes) DrawGraphNode(node);
        for (const auto& link : graph.links) {
            const auto* pin = FindPin(link.outputNodeId, link.outputPinId, true);
            ed::Link(ed::LinkId(static_cast<std::uintptr_t>(link.id)),
                ed::PinId(static_cast<std::uintptr_t>(EditorPinId(link.outputNodeId, link.outputPinId))),
                ed::PinId(static_cast<std::uintptr_t>(EditorPinId(link.inputNodeId, link.inputPinId))),
                pin ? PinColor(pin->type) : ImVec4(0.24f, 0.75f, 0.58f, 1.0f), 2.0f);
        }

        // Frame the whole graph once so a newly opened material is never off screen.
        if (fitGraphOnNextFrame_ && !graph.nodes.empty()) {
            ed::NavigateToContent(0.0f);
            fitGraphOnNextFrame_ = false;
        }

        if (!state_->editingMaterial.isMaterialInstance && ed::BeginCreate(ImVec4(0.30f, 0.92f, 0.70f, 1.0f), 2.0f)) {
            ed::PinId startId, endId;
            if (ed::QueryNewLink(&startId, &endId)) {
                PinRef start = FindEditorPin(static_cast<std::uint64_t>(startId.Get()));
                PinRef end = FindEditorPin(static_cast<std::uint64_t>(endId.Get()));
                if (start.nodeId && end.nodeId && start.isOutput != end.isOutput &&
                    Assets::GraphPinIsCompatible(start.type, end.type)) {
                    const PinRef output = start.isOutput ? start : end;
                    const PinRef input = start.isOutput ? end : start;
                    if (ed::AcceptNewItem(ImVec4(0.30f, 0.92f, 0.70f, 1.0f), 2.0f)) {
                        Connect(output.nodeId, output.pinId, input.nodeId, input.pinId);
                    }
                } else {
                    ed::RejectNewItem(ImVec4(0.95f, 0.36f, 0.33f, 1.0f), 2.0f);
                }
            }
            ed::EndCreate();
        }

        std::vector<std::uint64_t> linksToDelete;
        std::vector<std::uint64_t> nodesToDelete;
        if (!state_->editingMaterial.isMaterialInstance && ed::BeginDelete()) {
            ed::LinkId linkId;
            while (ed::QueryDeletedLink(&linkId)) {
                if (ed::AcceptDeletedItem()) linksToDelete.push_back(static_cast<std::uint64_t>(linkId.Get()));
            }
            ed::NodeId nodeId;
            while (ed::QueryDeletedNode(&nodeId)) {
                if (ed::AcceptDeletedItem()) nodesToDelete.push_back(static_cast<std::uint64_t>(nodeId.Get()));
            }
            ed::EndDelete();
        }

        if (ed::HasSelectionChanged() || selectedNodeId_ != 0) {
            selectedNodeId_ = 0;
            const int selectedCount = ed::GetSelectedObjectCount();
            if (selectedCount > 0) {
                std::vector<ed::NodeId> selectedNodes(static_cast<std::size_t>(selectedCount));
                const int nodeCount = ed::GetSelectedNodes(selectedNodes.data(), selectedCount);
                if (nodeCount > 0) selectedNodeId_ = static_cast<std::uint64_t>(selectedNodes[0].Get());
            }
        }

        auto& editableGraph = state_->editingMaterial.graph;
        bool movedAny = false;
        if (!state_->editingMaterial.isMaterialInstance) for (auto& node : editableGraph.nodes) {
            const ImVec2 p = ed::GetNodePosition(ed::NodeId(static_cast<std::uintptr_t>(node.id)));
            if (std::abs(p.x - node.position.x) > 0.25f || std::abs(p.y - node.position.y) > 0.25f) {
                if (!nodeMoveBefore_) nodeMoveBefore_ = state_->editingMaterial;
                node.position = {p.x, p.y};
                movedAny = true;
            }
        }
        if (movedAny) MarkDirty();
        if (nodeMoveBefore_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            state_->history.RecordMaterialChange("Move Material Nodes", *nodeMoveBefore_, state_->editingMaterial);
            nodeMoveBefore_.reset();
            MarkDirty();
        }

        // Right click on the canvas opens the node search, like Unreal.
        if (!state_->editingMaterial.isMaterialInstance && ed::ShowBackgroundContextMenu()) {
            const ImVec2 at = ed::ScreenToCanvas(ImGui::GetIO().MousePos);
            createNodeAtX_ = at.x;
            createNodeAtY_ = at.y;
            pendingPinNode_ = 0;
            ImGui::OpenPopup("##CreateMaterialNode");
        }
        const bool nodeMenuOpen = ImGui::IsPopupOpen("##CreateMaterialNode");
        if (nodeMenuOpen) ed::Suspend();
        if (ImGui::BeginPopup("##CreateMaterialNode")) {
            ImGui::TextColored(ImVec4(0.25f, 0.89f, 0.67f, 1.0f), "ADD NODE");
            ImGui::Separator();
            std::string chosenType;
            DrawNodeSearchList(chosenType);
            if (!chosenType.empty()) {
                AddNode(chosenType, ImVec2(createNodeAtX_, createNodeAtY_));
                if (pendingPinNode_ != 0) ConnectPendingPinToNewNode();
                pendingPinNode_ = 0;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (nodeMenuOpen) ed::Resume();
        if (!ImGui::IsPopupOpen("##CreateMaterialNode")) pendingPinNode_ = 0;

        // Framing shortcuts, like Unreal (F selection, Home whole graph).
        if (ImGui::IsWindowHovered() && !io.WantTextInput) {
            if (ImGui::IsKeyPressed(ImGuiKey_F)) ed::NavigateToSelection(true);
            if (ImGui::IsKeyPressed(ImGuiKey_Home)) ed::NavigateToContent(0.0f);
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C)) CopySelectedNodes(false);
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_X)) CopySelectedNodes(true);
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V)) PasteNodes();
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D)) DuplicateSelectedNodes();
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A)) {
                ed::ClearSelection();
                for (const auto& node : graph.nodes) ed::SelectNode(ed::NodeId(static_cast<std::uintptr_t>(node.id)), true);
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ed::ClearSelection();
        }

        ed::End();
        ed::PopStyleColor();
        if (injectedPan) io.MouseDown[ImGuiMouseButton_Middle] = false;

        for (const auto id : linksToDelete) DisconnectLink(id);
        for (const auto id : nodesToDelete) RemoveNode(id);
    } else {
        ImGui::TextDisabled("The graph editor could not initialize.");
    }
    ImGui::EndChild();

    if (showInspectorPanel_) {
    ImGui::SameLine(0.0f, panelGap);
    ImGui::InvisibleButton("##CanvasInspectorSplitter", ImVec2(splitterWidth, contentHeight));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if (ImGui::IsItemActive())
        inspectorPanelWidth_ = (std::clamp)(inspectorPanelWidth_ - io.MouseDelta.x, 230.0f, 420.0f);
    ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
        ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_ButtonActive : ImGuiCol_Border), 2.0f);
    ImGui::SameLine(0.0f, panelGap);
    ImGui::BeginChild("MaterialInspector", ImVec2(inspectorWidth, contentHeight), true);
    DrawInspector();
    ImGui::EndChild();
    }

    if (showShaderPreview_) {
        ImGui::Spacing();
        ImGui::Separator();
        DrawShaderPreview();
    }
    if (hwnd_) ImGui::End();
    else ImGui::EndChild();
}

void MaterialGraphPanel::DrawNodePicker(const char* popupId, std::string& selectedType) {
    if (ImGui::Button("+ Add Node")) ImGui::OpenPopup(popupId);
    if (!ImGui::BeginPopup(popupId)) return;
    DrawNodeSearchList(selectedType);
    if (!selectedType.empty()) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

bool MaterialGraphPanel::DrawNodeSearchList(std::string& selectedType) {
    static char search[96]{};
    static std::vector<std::string> recentTypes;

    ImGui::SetNextItemWidth(300.0f);
    ImGui::InputTextWithHint("##NodeSearch", "Search nodes...", search, sizeof(search));
    ImGui::Separator();

    const auto& types = Assets::GetBuiltInNodeTypes();
    const auto findType = [&](const std::string& name) -> const Assets::GraphNodeTypeDescriptor* {
        for (const auto& descriptor : types) if (descriptor.typeName == name) return &descriptor;
        return nullptr;
    };
    bool picked = false;
    const auto pick = [&](const Assets::GraphNodeTypeDescriptor& descriptor, std::string& out) {
        out = descriptor.typeName;
        search[0] = '\0';
        picked = true;
        recentTypes.erase(std::remove(recentTypes.begin(), recentTypes.end(), descriptor.typeName), recentTypes.end());
        recentTypes.insert(recentTypes.begin(), descriptor.typeName);
        if (recentTypes.size() > 5) recentTypes.resize(5);
    };

    ImGui::BeginChild("##NodeCatalog", ImVec2(300.0f, 340.0f));
    if (search[0] == '\0' && !recentTypes.empty()) {
        ImGui::TextDisabled("RECENT");
        for (const auto& name : recentTypes) {
            const auto* descriptor = findType(name);
            if (!descriptor) continue;
            ImGui::PushID(descriptor->typeName.c_str());
            if (ImGui::Selectable(descriptor->label.c_str())) pick(*descriptor, selectedType);
            ImGui::SetItemTooltip("%s", NodeDescriptionForType(descriptor->typeName));
            ImGui::PopID();
        }
        ImGui::Separator();
    }

    static const char* kCategories[] = {"Material", "Constants", "Parameters", "Textures", "Coordinates", "Math", "Utility"};
    bool anyMatch = false;
    for (const char* category : kCategories) {
        bool headerShown = false;
        for (const auto& descriptor : types) {
            if (std::strcmp(NodeCategoryForType(descriptor.typeName), category) != 0) continue;
            const bool matches = search[0] == '\0' || ContainsNoCase(descriptor.label, search) ||
                ContainsNoCase(descriptor.typeName, search) ||
                ContainsNoCase(NodeDescriptionForType(descriptor.typeName), search) ||
                ContainsNoCase(category, search);
            if (!matches) continue;
            if (!headerShown) {
                ImGui::TextDisabled("%s", category);
                headerShown = true;
                anyMatch = true;
            }
            ImGui::PushID(descriptor.typeName.c_str());
            if (ImGui::Selectable(descriptor.label.c_str())) pick(descriptor, selectedType);
            ImGui::SetItemTooltip("%s", NodeDescriptionForType(descriptor.typeName));
            ImGui::PopID();
        }
    }
    if (!anyMatch && search[0] != '\0') ImGui::TextDisabled("No node matches \"%s\".", search);
    ImGui::EndChild();
    return picked;
}

void MaterialGraphPanel::DrawGraphNode(const Assets::GraphNode& node) {
    // Reroute nodes are small dots with one input and one output.
    if (node.type == "Reroute") {
        ed::BeginNode(ed::NodeId(static_cast<std::uintptr_t>(node.id)));
        ImGui::TextColored(ImVec4(0.55f, 0.68f, 0.66f, 1.0f), "Reroute");
        if (ImGui::BeginTable("##ReroutePins", 2, ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            for (const auto& pin : node.inputs) {
                ed::BeginPin(ed::PinId(static_cast<std::uintptr_t>(EditorPinId(node.id, pin.id))), ed::PinKind::Input);
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddCircleFilled(
                    ImVec2(pos.x + 5.0f, pos.y + ImGui::GetTextLineHeight() * 0.5f), 4.5f,
                    ImGui::ColorConvertFloat4ToU32(PinColor(pin.type)));
                ImGui::Dummy(ImVec2(14.0f, ImGui::GetTextLineHeight()));
                ed::EndPin();
            }
            ImGui::TableSetColumnIndex(1);
            for (const auto& pin : node.outputs) {
                ed::BeginPin(ed::PinId(static_cast<std::uintptr_t>(EditorPinId(node.id, pin.id))), ed::PinKind::Output);
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddCircleFilled(
                    ImVec2(pos.x + 5.0f, pos.y + ImGui::GetTextLineHeight() * 0.5f), 4.5f,
                    ImGui::ColorConvertFloat4ToU32(PinColor(pin.type)));
                ImGui::Dummy(ImVec2(14.0f, ImGui::GetTextLineHeight()));
                ed::EndPin();
            }
            ImGui::EndTable();
        }
        ed::EndNode();
        return;
    }

    // Comment nodes are drawn as resizable group boxes behind the graph.
    if (node.type == "Comment") {
        ed::PushStyleColor(ed::StyleColor_NodeBg, ImVec4(0.10f, 0.20f, 0.30f, 0.45f));
        ed::PushStyleColor(ed::StyleColor_NodeBorder, ImVec4(0.30f, 0.55f, 0.85f, 0.85f));
        ed::BeginNode(ed::NodeId(static_cast<std::uintptr_t>(node.id)));
        ImGui::TextColored(ImVec4(0.82f, 0.91f, 1.0f, 1.0f), "%s",
            node.label.empty() ? "Comment" : node.label.c_str());
        ed::Group(ImVec2(360.0f, 220.0f));
        ed::EndNode();
        ed::PopStyleColor(2);
        return;
    }

    ed::BeginNode(ed::NodeId(static_cast<std::uintptr_t>(node.id)));
    const ImVec4 accent = NodeColor(node.type);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.93f, 0.97f, 0.95f, 1.0f));
    ImGui::TextUnformatted(node.label.empty() ? node.type.c_str() : node.label.c_str());
    ImGui::PopStyleColor();
    ImGui::TextColored(ImVec4(accent.x, accent.y, accent.z, 0.92f), "%s", node.type.c_str());
    if ((node.type == "TextureSample" || node.type == "TextureParameter") && !node.stringParam.empty()) {
        const std::string textureName = std::filesystem::path(node.stringParam).filename().string();
        ImGui::TextColored(ImVec4(0.60f, 0.72f, 0.69f, 1.0f), "%s", textureName.c_str());
    }
    ImGui::Separator();

    // Value widgets inside the node, like Unreal's constant nodes.
    Assets::GraphNode* editableNode = nullptr;
    if (state_ && state_->hasEditingMaterial && !state_->editingMaterial.isMaterialInstance &&
        !state_->playing) {
        editableNode = FindNode(node.id);
    }
    if (editableNode) {
        const auto drawValue = [&](int count, bool color) {
            const MaterialData before = state_->editingMaterial;
            ImGui::PushID(static_cast<int>(node.id & 0x7fffffff));
            ImGui::SetNextItemWidth(180.0f);
            bool changed = false;
            if (color) {
                changed = ImGui::ColorEdit3("##NodeValue", editableNode->params,
                    ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            } else if (count == 1) {
                changed = ImGui::DragFloat("##NodeValue", editableNode->params, 0.01f, 0.0f, 0.0f, "%.3f");
            } else if (count == 2) {
                changed = ImGui::DragFloat2("##NodeValue", editableNode->params, 0.01f, 0.0f, 0.0f, "%.3f");
            } else if (count == 3) {
                changed = ImGui::DragFloat3("##NodeValue", editableNode->params, 0.01f, 0.0f, 0.0f, "%.3f");
            } else {
                changed = ImGui::DragFloat4("##NodeValue", editableNode->params, 0.01f, 0.0f, 0.0f, "%.3f");
            }
            if (ImGui::IsItemActivated()) BeginUiEdit(before, "Edit Material Node Value");
            if (changed) {
                activeEditChanged_ = true;
                MarkDirty();
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                FinishUiEdit();
                ValidateAndCacheShader();
            }
            ImGui::PopID();
        };
        if (node.type == "FloatConstant") drawValue(1, false);
        else if (node.type == "Float2Constant") drawValue(2, false);
        else if (node.type == "Float3Constant") drawValue(3, false);
        else if (node.type == "Float4Constant") drawValue(4, false);
        else if (node.type == "ColorConstant") drawValue(4, true);
        else if (node.type == "ScalarParameter") drawValue(1, false);
        else if (node.type == "VectorParameter") drawValue(3, true);
    }

    const float lineHeight = ImGui::GetTextLineHeight();
    const float rowLeft = ImGui::GetCursorPosX();
    constexpr float kNodeContentWidth = 208.0f;
    const std::size_t rows = (std::max)(node.inputs.size(), node.outputs.size());
    for (std::size_t row = 0; row < rows; ++row) {
        if (row < node.inputs.size()) {
            const auto& pin = node.inputs[row];
            ed::BeginPin(ed::PinId(static_cast<std::uintptr_t>(EditorPinId(node.id, pin.id))), ed::PinKind::Input);
            const ImVec2 pinPos = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddCircleFilled(
                ImVec2(pinPos.x + 5.0f, pinPos.y + lineHeight * 0.5f), 4.5f,
                ImGui::ColorConvertFloat4ToU32(PinColor(pin.type)));
            ImGui::Dummy(ImVec2(13.0f, lineHeight));
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s  (%s)\nDrag to a compatible pin to connect.", pin.name.c_str(),
                    Assets::GraphPinTypeName(pin.type));
            }
            ImGui::SameLine(0.0f, 3.0f);
            ImGui::TextUnformatted(pin.name.c_str());
            ed::EndPin();
        }
        if (row < node.outputs.size()) {
            const auto& pin = node.outputs[row];
            ed::BeginPin(ed::PinId(static_cast<std::uintptr_t>(EditorPinId(node.id, pin.id))), ed::PinKind::Output);
            const float labelWidth = ImGui::CalcTextSize(pin.name.c_str()).x;
            const float targetX = rowLeft + kNodeContentWidth - labelWidth - 15.0f;
            ImGui::SetCursorPosX((std::max)(ImGui::GetCursorPosX(), targetX));
            ImGui::TextUnformatted(pin.name.c_str());
            ImGui::SameLine(0.0f, 3.0f);
            const ImVec2 pinPos = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddCircleFilled(
                ImVec2(pinPos.x + 4.5f, pinPos.y + lineHeight * 0.5f), 4.5f,
                ImGui::ColorConvertFloat4ToU32(PinColor(pin.type)));
            ImGui::Dummy(ImVec2(12.0f, lineHeight));
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s  (%s)\nDrag to a compatible pin to connect.", pin.name.c_str(),
                    Assets::GraphPinTypeName(pin.type));
            }
            ed::EndPin();
        }
    }
    // Keeps every node at a readable minimum width, but never stretches it.
    ImGui::Dummy(ImVec2(kNodeContentWidth, 1.0f));
    ed::EndNode();

    if (ImDrawList* bg = ed::GetNodeBackgroundDrawList(ed::NodeId(static_cast<std::uintptr_t>(node.id)))) {
        // The canvas owns the node bounds. Use its background draw list so this
        // narrow category strip stays behind the node's content and pins.
        const ImVec2 min = ed::CanvasToScreen(ed::GetNodePosition(ed::NodeId(static_cast<std::uintptr_t>(node.id))));
        const ImVec2 size = ed::GetNodeSize(ed::NodeId(static_cast<std::uintptr_t>(node.id)));
        if (size.x > 0.0f && size.y > 0.0f) {
            bg->AddRectFilled(min, ImVec2(min.x + size.x, min.y + 5.0f),
                ImGui::ColorConvertFloat4ToU32(accent), 4.0f, ImDrawFlags_RoundCornersTop);
        }
    }
}

void MaterialGraphPanel::DrawInspector() {
    ImGui::TextColored(ImVec4(0.25f, 0.89f, 0.67f, 1.0f), "DETAILS");
    ImGui::Separator();
    Assets::GraphNode* node = FindNode(selectedNodeId_);
    if (!node) {
        const auto& material = state_->editingMaterial;
        static const char* previewNames[] = {"Plane", "Cube", "Sphere", "Cylinder"};
        ImGui::TextColored(ImVec4(0.75f, 0.86f, 0.82f, 1.0f), "MATERIAL RESOURCE");
        ImGui::TextWrapped("%s", material.name.c_str());
        ImGui::TextDisabled("%s", materialPath_.c_str());
        ImGui::Spacing();
        ImGui::Text("Surface model: %s", material.useGraph ? "Graph PBR / DX11" : "Standard PBR");
        ImGui::Text("Preview geometry: %s", previewNames[(std::clamp)(previewPrimitive_, 0, 3)]);
        ImGui::Text("Graph format: %u  /  %zu nodes  /  %zu links",
            material.graph.version, material.graph.nodes.size(), material.graph.links.size());
        ImGui::Text("Exposed parameters: %zu", Assets::CollectExposedParameters(material.graph).size());
        ImGui::SeparatorText("GRAPH STATISTICS");
        const auto usedNodes = Assets::GetMaterialOutputDependencies(material.graph);
        std::size_t textureCount = 0;
        for (const auto nodeId : usedNodes) {
            const auto* node = FindNode(nodeId);
            if (node && node->type == "TextureSample") ++textureCount;
        }
        std::size_t hlslLines = 0;
        for (const char c : compiledHlslPreview_) if (c == '\n') ++hlslLines;
        ImGui::Text("Nodes used by output: %zu of %zu", usedNodes.size(), material.graph.nodes.size());
        ImGui::Text("Texture samples in use: %zu", textureCount);
        ImGui::Text("Generated HLSL: %zu lines", hlslLines);
        ImGui::Text("State: %s", !compileError_.empty() ? "compile error"
            : (compilePending_ ? "compiling" : (graphValidated_ ? "compiled" : "not compiled")));
        ImGui::Spacing();
        if (!material.useGraph) {
            ImGui::TextDisabled("Fallback surface values");
            ImGui::ColorButton("Base Color", ImVec4(material.baseColor.x, material.baseColor.y,
                material.baseColor.z, material.baseColor.w), ImGuiColorEditFlags_NoTooltip, ImVec2(24.0f, 18.0f));
            ImGui::SameLine();
            ImGui::Text("Metallic %.2f  /  Roughness %.2f", material.metallic, material.roughness);
        } else {
            ImGui::TextWrapped("Material Output drives the surface. Edit exposed values in the Material Inspector.");
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextDisabled("Select a node to edit its values.");
        ImGui::Spacing();
        ImGui::TextWrapped("Drag from a pin to a compatible pin to connect. Left drag on empty space pans the graph; wheel zooms; Delete removes the selected nodes or links.");
        ImGui::Spacing();
        if (ImGui::Button("Validate material graph", ImVec2(-1.0f, 34.0f))) ValidateAndCacheShader();
        DrawValidationStatus();
        return;
    }

    ImGui::TextColored(NodeColor(node->type), "%s", node->type.c_str());
    ImGui::TextDisabled("Node %llu", static_cast<unsigned long long>(node->id));
    ImGui::Spacing();

    if (state_->editingMaterial.isMaterialInstance) {
        ImGui::TextWrapped("This material instance inherits its graph from %s. The graph is read-only here; change exposed values in the Material Inspector.",
            state_->editingMaterial.parentMaterial.c_str());
        DrawValidationStatus();
        return;
    }

    if (labelEditNode_ != node->id) {
        labelEditNode_ = node->id;
        std::snprintf(labelBuffer_.data(), labelBuffer_.size(), "%s", node->label.c_str());
    }
    MaterialData beforeLabel = state_->editingMaterial;
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputText("Label", labelBuffer_.data(), labelBuffer_.size())) {
        BeginUiEdit(beforeLabel, "Rename Material Node");
        const std::string previousLabel = node->label;
        node->label = labelBuffer_.data();
        if (node->type == "ScalarParameter" || node->type == "VectorParameter") {
            const std::string stableKey = std::to_string(node->id);
            auto value = state_->editingMaterial.graphParameterValues.find(previousLabel);
            if (value != state_->editingMaterial.graphParameterValues.end() && previousLabel != stableKey) {
                state_->editingMaterial.graphParameterValues.emplace(stableKey, value->second);
                state_->editingMaterial.graphParameterValues.erase(value);
            }
            auto instanceValue = state_->editingMaterial.instanceParameterOverrides.find(previousLabel);
            if (instanceValue != state_->editingMaterial.instanceParameterOverrides.end() && previousLabel != stableKey) {
                state_->editingMaterial.instanceParameterOverrides.emplace(stableKey, instanceValue->second);
                state_->editingMaterial.instanceParameterOverrides.erase(instanceValue);
            }
        }
        activeEditChanged_ = true;
        MarkDirty();
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) FinishUiEdit();

    ImGui::Spacing();
    ImGui::SeparatorText("NODE VALUES");
    auto editFloat = [&](const char* label, float* values, int count) {
        MaterialData before = state_->editingMaterial;
        bool changed = false;
        if (count == 1) changed = ImGui::DragFloat(label, values, 0.01f, 0.0f, 0.0f, "%.3f");
        else if (count == 2) changed = ImGui::DragFloat2(label, values, 0.01f, 0.0f, 0.0f, "%.3f");
        else if (count == 3) changed = ImGui::DragFloat3(label, values, 0.01f, 0.0f, 0.0f, "%.3f");
        else changed = ImGui::ColorEdit4(label, values, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
        if (changed) {
            BeginUiEdit(before, "Edit Material Node Value");
            activeEditChanged_ = true;
            MarkDirty();
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) FinishUiEdit();
    };

    if (node->type == "FloatConstant") editFloat("Value", node->params, 1);
    else if (node->type == "Float2Constant") editFloat("Value", node->params, 2);
    else if (node->type == "Float3Constant" || node->type == "VectorParameter") editFloat("Value", node->params, 3);
    else if (node->type == "Float4Constant" || node->type == "ColorConstant") editFloat("Value", node->params, 4);
    else if (node->type == "ScalarParameter") editFloat("Default", node->params, 1);
    else if (node->type == "TextureSample" || node->type == "TextureParameter") {
        const bool hasTextureInputLink = std::any_of(node->inputs.begin(), node->inputs.end(), [&](const Assets::GraphPin& pin) {
            if (pin.name != "Texture") return false;
            return IsLinkOnInput(state_->editingMaterial.graph, node->id, pin.id);
        });
        if (node->type == "TextureSample" && hasTextureInputLink) {
            ImGui::TextDisabled("Texture is supplied by the connected Texture Parameter node.");
        } else {
            auto texturePicker = [&](const char* label, std::string& path, const char* undoLabel) {
                const std::string preview = path.empty() ? "<None>" : path;
                if (ImGui::BeginCombo(label, preview.c_str())) {
                    if (ImGui::Selectable("<None>", path.empty())) {
                        const MaterialData before = state_->editingMaterial;
                        path.clear();
                        PushUndo(before, undoLabel);
                    }
                    for (const auto& asset : state_->project.assets) {
                        if (asset.type != AssetType::Texture) continue;
                        const std::string assetPath = asset.path.generic_string();
                        const std::string assetLabel = asset.path.filename().string();
                        if (ImGui::Selectable(assetLabel.c_str(), path == assetPath)) {
                            const MaterialData before = state_->editingMaterial;
                            path = assetPath;
                            PushUndo(before, undoLabel);
                        }
                    }
                    ImGui::EndCombo();
                }
                if (!path.empty()) {
                    const bool exists = std::any_of(state_->project.assets.begin(), state_->project.assets.end(), [&](const auto& asset) {
                        return asset.type == AssetType::Texture && asset.path.generic_string() == path;
                    });
                    if (!exists) ImGui::TextColored(ImVec4(0.96f, 0.68f, 0.34f, 1.0f), "Missing texture asset: %s", path.c_str());
                }
            };
            texturePicker(node->type == "TextureParameter" ? "Default Texture" : "Texture", node->stringParam,
                node->type == "TextureParameter" ? "Edit Texture Parameter Default" : "Edit Texture Sample Path");
            if (node->type == "TextureParameter") ImGui::TextDisabled("Exposed to the material instance properties.");
        }
    }

    ImGui::Spacing();
    ImGui::SeparatorText("INPUT DEFAULTS");
    for (auto& pin : node->inputs) {
        if (IsLinkOnInput(state_->editingMaterial.graph, node->id, pin.id)) continue;
        if (pin.type == Assets::GraphPinType::Texture2D || pin.type == Assets::GraphPinType::Sampler ||
            pin.type == Assets::GraphPinType::Invalid) continue;
        const std::string id = pin.name + "##pin_" + std::to_string(pin.id);
        if (pin.type == Assets::GraphPinType::Boolean) {
            bool value = pin.defaultValue[0] != 0.0f;
            const MaterialData before = state_->editingMaterial;
            if (ImGui::Checkbox(id.c_str(), &value)) {
                BeginUiEdit(before, "Edit Boolean Material Input");
                pin.defaultValue[0] = value ? 1.0f : 0.0f;
                activeEditChanged_ = true;
                MarkDirty();
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) FinishUiEdit();
            continue;
        }
        const int count = static_cast<int>((std::max)(std::size_t{1}, Assets::GraphPinComponentCount(pin.type)));
        editFloat(id.c_str(), pin.defaultValue, count);
    }

    ImGui::Spacing();
    if (ImGui::Button("Delete node", ImVec2(-1.0f, 32.0f))) RemoveNode(node->id);
    ImGui::Spacing();
    DrawValidationStatus();
}

void MaterialGraphPanel::DrawValidationStatus() {
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.25f, 0.89f, 0.67f, 1.0f), "SHADER STATUS");
    if (!compileError_.empty()) {
        ImGui::TextWrapped("%s", compileError_.c_str());
    } else if (compilePending_) {
        ImGui::TextColored(ImVec4(0.91f, 0.78f, 0.42f, 1.0f),
            "Compiling HLSL in the background; a previous valid shader stays active when available.");
    } else if (graphValidated_) {
        ImGui::TextColored(ImVec4(0.36f, 0.87f, 0.64f, 1.0f), "Graph validated and compiled for DX11.");
    } else {
        ImGui::TextDisabled("Graph has not been validated yet.");
    }
    if (!validationErrors_.empty()) {
        ImGui::BeginChild("ValidationErrors", ImVec2(0.0f, 120.0f), true);
        for (const auto& error : validationErrors_) {
            ImGui::PushID(static_cast<int>(error.nodeId & 0x7fffffff) * 31 + static_cast<int>(error.pinId & 0x7f));
            const std::string line = "Node " + std::to_string(error.nodeId) + ": " + error.message;
            if (ImGui::Selectable(line.c_str())) {
                if (error.nodeId != 0 && nodeEditor_ && state_ && state_->hasEditingMaterial) {
                    ed::SetCurrentEditor(nodeEditor_);
                    ed::ClearSelection();
                    ed::SelectNode(ed::NodeId(static_cast<std::uintptr_t>(error.nodeId)));
                    ed::NavigateToSelection(true);
                    selectedNodeId_ = error.nodeId;
                }
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Click to select this node in the graph.");
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    if (!validationWarnings_.empty()) {
        ImGui::BeginChild("ValidationWarnings", ImVec2(0.0f, 86.0f), true);
        for (const auto& warning : validationWarnings_)
            ImGui::TextWrapped("Warning · Node %llu: %s", static_cast<unsigned long long>(warning.nodeId), warning.message.c_str());
        ImGui::EndChild();
    }
}

void MaterialGraphPanel::DrawShaderPreview() {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 2.0f);
    ImGui::TextColored(ImVec4(0.25f, 0.89f, 0.67f, 1.0f), "GENERATED HLSL");
    ImGui::BeginChild("GeneratedHlsl", ImVec2(0.0f, 144.0f), true,
        ImGuiWindowFlags_HorizontalScrollbar);
    if (compiledHlslPreview_.empty()) {
        ImGui::TextDisabled("Validate the graph to generate the shader preview.");
    } else {
        ImGui::TextUnformatted(compiledHlslPreview_.c_str());
    }
    ImGui::EndChild();
}

bool MaterialGraphPanel::EnsurePreviewViewport() {
    if (!state_ || !state_->host.Device() || !state_->host.Context()) return false;
    if (!previewInitialized_) {
        if (!previewViewport_.CreateEmbedded(state_->host.Device(), state_->host.Context(), state_->window)) return false;
        previewScene_ = Gameplay::Scene{};
        previewScene_.name = "Material Preview";
        previewScene_.skyEnabled = true;
        previewScene_.fog.enabled = false;
        auto& mesh = previewScene_.CreateEntity("Preview Mesh");
        mesh.transform.scale = {1.8f, 1.8f, 1.8f};
        Gameplay::Component meshComponent;
        meshComponent.type = Gameplay::ComponentType::StaticMesh;
        meshComponent.primitive = static_cast<Gameplay::PrimitiveType>(previewPrimitive_);
        mesh.components.push_back(meshComponent);
        previewMeshId_ = mesh.id;

        auto& light = previewScene_.CreateEntity("Preview Key Light");
        light.transform.location = {0.0f, 4.0f, -3.0f};
        light.transform.rotation = {38.0f, -28.0f, 0.0f};
        Gameplay::Component lightComponent;
        lightComponent.type = Gameplay::ComponentType::Light;
        lightComponent.lightType = Gameplay::LightType::Directional;
        lightComponent.color = {1.0f, 0.94f, 0.82f};
        lightComponent.intensity = 2.4f;
        lightComponent.castShadows = false;
        light.components.push_back(lightComponent);
        previewViewport_.SetShowBuiltinGizmo(false);
        previewViewport_.SetScene(&previewScene_, previewMeshId_);
        previewInitialized_ = true;
    }
    previewViewport_.SetProjectRoot(state_->project.rootPath);
    if (auto* mesh = previewScene_.Find(previewMeshId_)) {
        if (auto* component = mesh->FindComponent(Gameplay::ComponentType::StaticMesh)) {
            component->materialAsset = state_->editingMaterialRelPath.generic_string();
            component->meshAsset = previewMeshAsset_;
        }
    }
    const std::string path = state_->editingMaterialRelPath.generic_u8string();
    if (path != previewMaterialPath_) {
        previewMaterialPath_ = path;
        previewViewport_.SetMaterialOverride(path, state_->editingMaterial);
    }
    return true;
}

void MaterialGraphPanel::DrawPreviewViewport() {
    ImGui::TextColored(ImVec4(0.25f, 0.89f, 0.67f, 1.0f), "PREVIEW");
    ImGui::Separator();
    if (!state_ || !state_->hasEditingMaterial) return;
    if (hwnd_) {
        ImGui::TextWrapped("The live preview appears in the docked Material Editor, where it shares the editor's Direct3D device.");
        return;
    }
    if (!EnsurePreviewViewport()) {
        ImGui::TextWrapped("The preview viewport is waiting for the editor's Direct3D device.");
        return;
    }

    const char* primitiveNames[] = {"Plane", "Cube", "Sphere", "Cylinder"};
    std::vector<std::string> previewMeshAssets;
    for (const auto& asset : state_->project.assets) {
        if (asset.type == AssetType::Mesh) previewMeshAssets.push_back(asset.path.generic_string());
    }
    const std::string geometryLabel = previewMeshAsset_.empty()
        ? std::string(primitiveNames[(std::clamp)(previewPrimitive_, 0, 3)])
        : std::filesystem::path(previewMeshAsset_).filename().string();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##PreviewGeometry", geometryLabel.c_str())) {
        for (int option = 0; option < 4; ++option) {
            if (ImGui::Selectable(primitiveNames[option], previewMeshAsset_.empty() && previewPrimitive_ == option)) {
                const MaterialData before = state_->editingMaterial;
                previewMeshAsset_.clear();
                previewPrimitive_ = option;
                state_->editingMaterial.previewPrimitive = static_cast<std::uint8_t>(option);
                if (auto* mesh = previewScene_.Find(previewMeshId_)) {
                    if (auto* component = mesh->FindComponent(Gameplay::ComponentType::StaticMesh)) {
                        component->primitive = static_cast<Gameplay::PrimitiveType>(option);
                        component->meshAsset.clear();
                    }
                }
                previewViewport_.InvalidateAssetCaches();
                BeginUiEdit(before, "Change Preview Geometry");
                activeEditChanged_ = true;
                FinishUiEdit();
            }
        }
        if (!previewMeshAssets.empty()) {
            ImGui::Separator();
            ImGui::TextDisabled("PROJECT MESHES");
            for (const auto& assetPath : previewMeshAssets) {
                const std::string label = std::filesystem::path(assetPath).filename().string();
                if (ImGui::Selectable(label.c_str(), previewMeshAsset_ == assetPath)) {
                    previewMeshAsset_ = assetPath;
                    if (auto* mesh = previewScene_.Find(previewMeshId_)) {
                        if (auto* component = mesh->FindComponent(Gameplay::ComponentType::StaticMesh))
                            component->meshAsset = previewMeshAsset_;
                    }
                    previewViewport_.InvalidateAssetCaches();
                }
            }
        }
        ImGui::EndCombo();
    }

    ImGui::Checkbox("Auto Rotate", &previewAutoRotate_);
    ImGui::SameLine();
    float previewExposure = previewViewport_.RenderOptions().post.exposure;
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::SliderFloat("##PreviewExposure", &previewExposure, 0.1f, 4.0f, "Exposure %.2f")) {
        auto previewOptions = previewViewport_.RenderOptions();
        previewOptions.post.exposure = previewExposure;
        previewViewport_.SetRenderOptions(previewOptions);
    }
    if (previewAutoRotate_) {
        if (auto* previewMesh = previewScene_.Find(previewMeshId_)) {
            previewMesh->transform.rotation.y += ImGui::GetIO().DeltaTime * 35.0f;
        }
    }

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float imageHeight = (std::max)(140.0f, avail.y - 34.0f);
    if (avail.x > 2.0f && imageHeight > 2.0f) {
        previewViewport_.RenderEmbedded(static_cast<int>(avail.x), static_cast<int>(imageHeight));
        if (auto* srv = previewViewport_.OutputTexture()) {
            ImGui::Image(reinterpret_cast<ImTextureID>(srv), ImVec2(avail.x, imageHeight));
            if (ImGui::IsItemHovered()) {
                ImGuiIO& io = ImGui::GetIO();
                if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f)) {
                    previewViewport_.StepFreeCamera(0.0f, 0.0f, 0.0f,
                        -io.MouseDelta.x * 0.005f, io.MouseDelta.y * 0.005f, io.DeltaTime);
                }
                if (io.MouseWheel != 0.0f) previewViewport_.DollyCamera(io.MouseWheel);
            }
        }
    }
    ImGui::TextDisabled("Right drag: orbit  ·  Wheel: zoom  ·  Left drag: pan");
}

Assets::GraphNode* MaterialGraphPanel::FindNode(std::uint64_t nodeId) {
    if (!state_ || !state_->hasEditingMaterial || nodeId == 0) return nullptr;
    auto& nodes = state_->editingMaterial.graph.nodes;
    const auto found = std::find_if(nodes.begin(), nodes.end(), [nodeId](const Assets::GraphNode& node) {
        return node.id == nodeId;
    });
    return found == nodes.end() ? nullptr : &*found;
}

const Assets::GraphNode* MaterialGraphPanel::FindNode(std::uint64_t nodeId) const {
    if (!state_ || !state_->hasEditingMaterial || nodeId == 0) return nullptr;
    const auto& nodes = state_->editingMaterial.graph.nodes;
    const auto found = std::find_if(nodes.begin(), nodes.end(), [nodeId](const Assets::GraphNode& node) {
        return node.id == nodeId;
    });
    return found == nodes.end() ? nullptr : &*found;
}

const Assets::GraphPin* MaterialGraphPanel::FindPin(std::uint64_t nodeId, std::uint64_t pinId, bool isOutput) const {
    const auto* node = FindNode(nodeId);
    if (!node) return nullptr;
    const auto& pins = isOutput ? node->outputs : node->inputs;
    const auto found = std::find_if(pins.begin(), pins.end(), [pinId](const Assets::GraphPin& pin) {
        return pin.id == pinId;
    });
    return found == pins.end() ? nullptr : &*found;
}

MaterialGraphPanel::PinRef MaterialGraphPanel::FindEditorPin(std::uint64_t editorPinId) const {
    if (!state_ || !state_->hasEditingMaterial) return {};
    for (const auto& node : state_->editingMaterial.graph.nodes) {
        for (const auto& pin : node.inputs) {
            if (EditorPinId(node.id, pin.id) == editorPinId) return {node.id, pin.id, pin.type, false};
        }
        for (const auto& pin : node.outputs) {
            if (EditorPinId(node.id, pin.id) == editorPinId) return {node.id, pin.id, pin.type, true};
        }
    }
    return {};
}

void MaterialGraphPanel::AddNode(const std::string& typeName, const ImVec2& position) {
    if (!state_ || !state_->hasEditingMaterial || state_->playing || state_->editingMaterial.isMaterialInstance) return;
    const auto* descriptor = Assets::FindNodeType(typeName);
    if (!descriptor) return;
    auto& material = state_->editingMaterial;
    const auto outputCount = std::count_if(material.graph.nodes.begin(), material.graph.nodes.end(), [](const Assets::GraphNode& node) {
        return node.type == "MaterialOutput";
    });
    if (typeName == "MaterialOutput" && outputCount != 0) {
        compileError_ = "A material graph can only have one Material Output node.";
        Invalidate();
        return;
    }

    const MaterialData before = material;
    Assets::GraphNode node = MakeGraphNode(*descriptor, material.graph, position);
    if (typeName == "ScalarParameter" || typeName == "VectorParameter" || typeName == "TextureParameter") {
        const std::string baseName = node.label.empty() ? node.type : node.label;
        std::string candidate = baseName;
        unsigned suffix = 2;
        const auto inUse = [&](const std::string& name) {
            return std::any_of(material.graph.nodes.begin(), material.graph.nodes.end(), [&](const Assets::GraphNode& existing) {
                return (existing.type == "ScalarParameter" || existing.type == "VectorParameter" || existing.type == "TextureParameter") &&
                    (existing.label.empty() ? existing.type : existing.label) == name;
            });
        };
        while (inUse(candidate)) candidate = baseName + " " + std::to_string(suffix++);
        node.label = candidate;
    }
    const std::uint64_t id = node.id;
    material.graph.nodes.push_back(std::move(node));
    PushUndo(before, "Add Material Node");
    selectedNodeId_ = id;
    if (nodeEditor_) {
        ed::SetNodePosition(ed::NodeId(static_cast<std::uintptr_t>(id)), position);
        if (typeName == "Comment") ed::SetGroupSize(ed::NodeId(static_cast<std::uintptr_t>(id)), ImVec2(360.0f, 220.0f));
        ed::SelectNode(ed::NodeId(static_cast<std::uintptr_t>(id)));
    }
}

void MaterialGraphPanel::HandleAssetDrop(const std::string& assetPath, const ImVec2& position) {
    if (!state_ || !state_->hasEditingMaterial || state_->playing ||
        state_->editingMaterial.isMaterialInstance) return;

    const AssetRecord* textureAsset = nullptr;
    for (const auto& asset : state_->project.assets) {
        if (asset.type == AssetType::Texture && asset.path.generic_string() == assetPath) {
            textureAsset = &asset;
            break;
        }
    }
    if (!textureAsset) return;

    // Dropping on a texture node assigns the texture instead of adding a node.
    const ed::NodeId hovered = ed::GetHoveredNode();
    if (hovered) {
        for (auto& node : state_->editingMaterial.graph.nodes) {
            if (node.id != static_cast<std::uint64_t>(hovered.Get())) continue;
            if (node.type != "TextureSample" && node.type != "TextureParameter") break;
            const MaterialData before = state_->editingMaterial;
            node.stringParam = textureAsset->path.generic_string();
            PushUndo(before, "Assign Material Texture");
            return;
        }
    }

    AddNode("TextureSample", position);
    if (auto* node = FindNode(selectedNodeId_)) {
        node->stringParam = textureAsset->path.generic_string();
        MarkDirty();
        ValidateAndCacheShader();
        ApplyMaterialPreview();
    }
}

void MaterialGraphPanel::CopySelectedNodes(bool cut) {
    if (!state_ || !state_->hasEditingMaterial || state_->editingMaterial.isMaterialInstance || !nodeEditor_) return;
    ed::SetCurrentEditor(nodeEditor_);
    const int selectedCount = ed::GetSelectedObjectCount();
    if (selectedCount <= 0) return;
    std::vector<ed::NodeId> selected(static_cast<std::size_t>(selectedCount));
    const int nodeCount = ed::GetSelectedNodes(selected.data(), selectedCount);
    if (nodeCount <= 0) return;

    std::vector<std::uint64_t> ids;
    ids.reserve(static_cast<std::size_t>(nodeCount));
    for (int i = 0; i < nodeCount; ++i) ids.push_back(static_cast<std::uint64_t>(selected[i].Get()));

    clipboardNodes_.clear();
    clipboardLinks_.clear();
    for (const auto& node : state_->editingMaterial.graph.nodes) {
        if (std::find(ids.begin(), ids.end(), node.id) != ids.end()) clipboardNodes_.push_back(node);
    }
    for (const auto& link : state_->editingMaterial.graph.links) {
        const bool hasOutput = std::find(ids.begin(), ids.end(), link.outputNodeId) != ids.end();
        const bool hasInput = std::find(ids.begin(), ids.end(), link.inputNodeId) != ids.end();
        if (hasOutput && hasInput) clipboardLinks_.push_back(link);
    }
    if (clipboardNodes_.empty()) return;
    if (cut) {
        for (const auto id : ids) RemoveNode(id);
        ed::ClearSelection();
        selectedNodeId_ = 0;
    }
}

void MaterialGraphPanel::PasteNodes() {
    if (!state_ || !state_->hasEditingMaterial || state_->playing ||
        state_->editingMaterial.isMaterialInstance) return;
    if (clipboardNodes_.empty()) return;

    auto& material = state_->editingMaterial;
    const MaterialData before = material;
    std::unordered_map<std::uint64_t, std::uint64_t> nodeMap;
    std::map<std::pair<std::uint64_t, std::uint64_t>, std::uint64_t> pinMap;
    std::vector<std::uint64_t> created;
    std::uint64_t nextNodeId = Assets::AllocateNodeId(material.graph);

    for (const auto& copied : clipboardNodes_) {
        Assets::GraphNode node = copied;
        const std::uint64_t oldId = copied.id;
        node.id = nextNodeId++;
        node.position.x += 28.0f;
        node.position.y += 28.0f;
        std::uint64_t nextPinId = 1;
        for (auto& pin : node.inputs) { pin.id = nextPinId++; pin.nodeId = node.id; }
        for (auto& pin : node.outputs) { pin.id = nextPinId++; pin.nodeId = node.id; }
        for (std::size_t i = 0; i < copied.inputs.size(); ++i)
            pinMap[{oldId, copied.inputs[i].id}] = node.inputs[i].id;
        for (std::size_t i = 0; i < copied.outputs.size(); ++i)
            pinMap[{oldId, copied.outputs[i].id}] = node.outputs[i].id;
        material.graph.nodes.push_back(node);
        nodeMap[oldId] = node.id;
        created.push_back(node.id);
    }

    for (const auto& link : clipboardLinks_) {
        const auto outputNode = nodeMap.find(link.outputNodeId);
        const auto inputNode = nodeMap.find(link.inputNodeId);
        if (outputNode == nodeMap.end() || inputNode == nodeMap.end()) continue;
        const auto outputPin = pinMap.find({link.outputNodeId, link.outputPinId});
        const auto inputPin = pinMap.find({link.inputNodeId, link.inputPinId});
        if (outputPin == pinMap.end() || inputPin == pinMap.end()) continue;
        Assets::GraphLink newLink;
        newLink.outputNodeId = outputNode->second;
        newLink.outputPinId = outputPin->second;
        newLink.inputNodeId = inputNode->second;
        newLink.inputPinId = inputPin->second;
        newLink.id = Assets::AllocateLinkId(material.graph);
        material.graph.links.push_back(newLink);
    }

    if (nodeEditor_ && !created.empty()) {
        ed::SetCurrentEditor(nodeEditor_);
        ed::ClearSelection();
        for (const auto& node : material.graph.nodes) {
            if (std::find(created.begin(), created.end(), node.id) == created.end()) continue;
            const auto nodeId = ed::NodeId(static_cast<std::uintptr_t>(node.id));
            ed::SetNodePosition(nodeId, ImVec2(node.position.x, node.position.y));
            ed::SelectNode(nodeId, true);
        }
        selectedNodeId_ = created.front();
    }
    PushUndo(before, "Paste Material Nodes");
}

void MaterialGraphPanel::DuplicateSelectedNodes() {
    CopySelectedNodes(false);
    PasteNodes();
}

void MaterialGraphPanel::ConnectPendingPinToNewNode() {
    if (!state_ || !state_->hasEditingMaterial || pendingPinNode_ == 0) return;
    Assets::GraphNode* created = FindNode(selectedNodeId_);
    if (!created) return;

    bool connected = false;
    if (pendingPinIsOutput_) {
        for (const auto& pin : created->inputs) {
            if (!Assets::GraphPinIsCompatible(pendingPinType_, pin.type)) continue;
            if (IsLinkOnInput(state_->editingMaterial.graph, created->id, pin.id)) continue;
            Connect(pendingPinNode_, pendingPinId_, created->id, pin.id);
            connected = true;
            break;
        }
    } else {
        for (const auto& pin : created->outputs) {
            if (!Assets::GraphPinIsCompatible(pin.type, pendingPinType_)) continue;
            Connect(created->id, pin.id, pendingPinNode_, pendingPinId_);
            connected = true;
            break;
        }
    }
    if (!connected) {
        compileError_ = "The new node has no free pin compatible with the dragged pin.";
        Invalidate();
    }
    ValidateAndCacheShader();
}

void MaterialGraphPanel::RemoveNode(std::uint64_t nodeId) {
    if (!state_ || !state_->hasEditingMaterial || state_->playing || state_->editingMaterial.isMaterialInstance) return;
    auto& material = state_->editingMaterial;
    if (std::none_of(material.graph.nodes.begin(), material.graph.nodes.end(), [nodeId](const Assets::GraphNode& node) {
        return node.id == nodeId;
    })) return;
    const MaterialData before = material;
    Assets::RemoveGraphNode(material.graph, nodeId);
    if (selectedNodeId_ == nodeId) selectedNodeId_ = 0;
    PushUndo(before, "Delete Material Node");
}

void MaterialGraphPanel::Connect(std::uint64_t outputNode, std::uint64_t outputPin,
    std::uint64_t inputNode, std::uint64_t inputPin) {
    if (!state_ || !state_->hasEditingMaterial || state_->playing || state_->editingMaterial.isMaterialInstance) return;
    auto& graph = state_->editingMaterial.graph;
    const MaterialData before = state_->editingMaterial;
    std::string connectionError;
    bool changed = false;
    if (!Assets::ConnectGraphPins(graph, outputNode, outputPin, inputNode, inputPin, &connectionError, &changed)) {
        compileError_ = connectionError;
        validationErrors_.push_back({inputNode, inputPin, compileError_});
        Invalidate();
        return;
    }
    if (!changed) return;
    PushUndo(before, "Connect Material Nodes");
}

void MaterialGraphPanel::DisconnectLink(std::uint64_t linkId) {
    if (!state_ || !state_->hasEditingMaterial || state_->playing || state_->editingMaterial.isMaterialInstance) return;
    auto& material = state_->editingMaterial;
    if (std::none_of(material.graph.links.begin(), material.graph.links.end(), [linkId](const Assets::GraphLink& link) {
        return link.id == linkId;
    })) return;
    const MaterialData before = material;
    Assets::RemoveGraphLink(material.graph, linkId);
    PushUndo(before, "Remove Material Link");
}

void MaterialGraphPanel::ToggleUseGraph() {
    if (!state_ || !state_->hasEditingMaterial || state_->playing || state_->editingMaterial.isMaterialInstance) return;
    auto& material = state_->editingMaterial;
    const MaterialData before = material;
    material.useGraph = !material.useGraph;
    if (material.useGraph && Assets::FindMaterialOutputNode(material.graph) == 0) {
        if (Assets::FindNodeType("MaterialOutput")) {
            Assets::GraphNode output = MakeGraphNode(*Assets::FindNodeType("MaterialOutput"), material.graph,
                ImVec2(430.0f, 130.0f));
            selectedNodeId_ = output.id;
            material.graph.nodes.push_back(std::move(output));
        }
    }
    PushUndo(before, material.useGraph ? "Enable Material Graph" : "Disable Material Graph");
    SyncFromMaterial();
}

void MaterialGraphPanel::ValidateAndCacheShader() {
    validationErrors_.clear();
    compiledHlslPreview_.clear();
    compileError_.clear();
    graphValidated_ = false;
    compilePending_ = false;
    if (!state_ || !state_->hasEditingMaterial) {
        compileError_ = "Select a material before validating its graph.";
        return;
    }
    const auto result = Assets::ValidateGraph(state_->editingMaterial.graph);
    validationErrors_ = result.errors;
    validationWarnings_ = result.warnings;
    if (!result.valid) {
        compileError_ = result.errors.empty() ? "Material graph validation failed." : result.errors.front().message;
        Invalidate();
        return;
    }
    const auto generated = Assets::GenerateMaterialShaderHlsl(state_->editingMaterial.graph);
    if (generated.hlsl.empty()) {
        compileError_ = generated.error.empty()
            ? "Material graph passed structural validation, but HLSL generation returned no shader."
            : generated.error;
        Invalidate();
        return;
    }
    const auto& assets = state_->project.assets;
    for (const auto& node : state_->editingMaterial.graph.nodes) {
        if (node.type != "TextureSample" && node.type != "TextureParameter") continue;
        std::string path = node.stringParam;
        if (node.type == "TextureParameter") {
            const auto overrideIt = state_->editingMaterial.graphTextureValues.find(std::to_string(node.id));
            if (overrideIt != state_->editingMaterial.graphTextureValues.end() && !overrideIt->second.empty()) path = overrideIt->second;
        }
        if (path.empty()) continue;
        const bool found = std::any_of(assets.begin(), assets.end(), [&](const auto& asset) {
            return asset.type == AssetType::Texture && asset.path.generic_string() == path;
        });
        if (!found) validationWarnings_.push_back({node.id, 0, "Texture reference is missing from this project's asset catalog: " + path});
    }
    compiledHlslPreview_ = generated.hlsl;
    std::string compilerError;
    graphValidated_ = state_->viewport.CompileMaterialGraph(
        state_->editingMaterialRelPath.generic_u8string(), state_->editingMaterial, &compilerError, &compilePending_);
    if (!graphValidated_ && !compilePending_) {
        compileError_ = compilerError.empty()
            ? "DirectX 11 could not compile this material graph." : compilerError;
        std::size_t sourceLine = 0;
        if (GetCompilerSourceLine(compilerError, sourceLine)) {
            const auto nodeId = GraphNodeAtHlslLine(compiledHlslPreview_, sourceLine);
            if (nodeId != 0) {
                const std::string message = "D3DCompile reported an error near generated HLSL line " +
                    std::to_string(sourceLine) + ".";
                validationErrors_.push_back({nodeId, 0, message});
                compileError_ = "Node " + std::to_string(nodeId) + ": " + compileError_;
            }
        }
    }
    Invalidate();
}

void MaterialGraphPanel::ApplyMaterialPreview() {
    if (!state_ || !state_->hasEditingMaterial || state_->editingMaterialRelPath.empty()) return;
    if (state_->editingMaterial.useGraph && !Assets::ValidateGraph(state_->editingMaterial.graph).valid) return;
    state_->viewport.SetMaterialOverride(state_->editingMaterialRelPath.generic_u8string(), state_->editingMaterial);
    if (previewInitialized_) {
        previewMaterialPath_ = state_->editingMaterialRelPath.generic_u8string();
        previewViewport_.SetMaterialOverride(previewMaterialPath_, state_->editingMaterial);
    }
}

void MaterialGraphPanel::PushUndo(const MaterialData& before, const char* description) {
    if (!state_) return;
    state_->history.RecordMaterialChange(description ? description : "Edit Material Graph", before, state_->editingMaterial);
    MarkDirty();
    ValidateAndCacheShader();
    ApplyMaterialPreview();
}

void MaterialGraphPanel::BeginUiEdit(const MaterialData& before, const char* description) {
    if (activeEditBefore_) return;
    activeEditBefore_ = before;
    activeEditDescription_ = description ? description : "Edit Material Graph";
}

void MaterialGraphPanel::FinishUiEdit() {
    if (!activeEditBefore_) return;
    if (activeEditChanged_ && state_) {
        state_->history.RecordMaterialChange(activeEditDescription_, *activeEditBefore_, state_->editingMaterial);
        MarkDirty();
        ValidateAndCacheShader();
        ApplyMaterialPreview();
    }
    activeEditBefore_.reset();
    activeEditDescription_.clear();
    activeEditChanged_ = false;
}

LRESULT CALLBACK MaterialGraphPanel::WndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    MaterialGraphPanel* panel = reinterpret_cast<MaterialGraphPanel*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        panel = static_cast<MaterialGraphPanel*>(create->lpCreateParams);
        if (panel) {
            panel->hwnd_ = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(panel));
        }
    }
    if (!panel) return DefWindowProcW(window, message, wParam, lParam);

    if (panel->imguiContext_) {
        ImGui::SetCurrentContext(panel->imguiContext_);
        if (ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam)) return 1;
    }

    switch (message) {
    case WM_CREATE:
        panel->CreateGraphics();
        return 0;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) panel->ResizeGraphics(LOWORD(lParam), HIWORD(lParam));
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        if (wParam == kRenderTimerId && IsWindowVisible(window)) {
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        BeginPaint(window, &paint);
        if (panel->imguiContext_ && panel->renderTarget_) {
            panel->RenderFrame();
        } else {
            RECT client{};
            GetClientRect(window, &client);
            HBRUSH brush = CreateSolidBrush(RGB(14, 18, 18));
            FillRect(paint.hdc, &client, brush);
            DeleteObject(brush);
            SetBkMode(paint.hdc, TRANSPARENT);
            SetTextColor(paint.hdc, RGB(130, 157, 149));
            DrawTextW(paint.hdc, L"Material Graph UI initialization failed.", -1, &client,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        EndPaint(window, &paint);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(window, kRenderTimerId);
        panel->ShutdownGraphics();
        return 0;
    case WM_NCDESTROY:
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        panel->hwnd_ = nullptr;
        return DefWindowProcW(window, message, wParam, lParam);
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

} // namespace Transdersal::EditorUI
