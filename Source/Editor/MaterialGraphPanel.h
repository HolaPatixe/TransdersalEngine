#pragma once

#include "EditorState.h"
#include "../Assets/Material.h"
#include "../Assets/MaterialGraph.h"

#include <windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;
struct IDXGISwapChain;
struct ImGuiContext;
struct ImVec2;

namespace ax::NodeEditor {
struct EditorContext;
enum class SaveReasonFlags : std::uint32_t;
}

namespace Transdersal::EditorUI {

// Dear ImGui material workbench hosted in a child HWND. Graph structure and
// node positions live in .tmat; pan/zoom is saved per material in project data.
class MaterialGraphPanel {
public:
    MaterialGraphPanel(HWND host, EditorState* state);
    ~MaterialGraphPanel();
    MaterialGraphPanel(const MaterialGraphPanel&) = delete;
    MaterialGraphPanel& operator=(const MaterialGraphPanel&) = delete;

    HWND hwnd() const noexcept { return hwnd_; }
    bool created() const noexcept { return hwnd_ != nullptr; }

    void SetBounds(int x, int y, int width, int height);
    void Show(bool visible);
    void Invalidate() const;
    void DrawEmbedded();
    void SyncFromMaterial();
    void MarkDirty();
    void RefreshMaterialPreview();

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

private:
    struct PinRef {
        std::uint64_t nodeId = 0;
        std::uint64_t pinId = 0;
        Assets::GraphPinType type = Assets::GraphPinType::Invalid;
        bool isOutput = false;
    };

    HWND host_ = nullptr;
    HWND hwnd_ = nullptr;
    EditorState* state_ = nullptr;

    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* deviceContext_ = nullptr;
    IDXGISwapChain* swapChain_ = nullptr;
    ID3D11RenderTargetView* renderTarget_ = nullptr;
    ImGuiContext* imguiContext_ = nullptr;
    ax::NodeEditor::EditorContext* nodeEditor_ = nullptr;
    std::filesystem::path nodeSettingsPath_;

    std::string materialPath_;
    std::string compileError_;
    std::string compiledHlslPreview_;
    std::vector<Assets::GraphValidationError> validationErrors_;
    std::vector<Assets::GraphValidationError> validationWarnings_;
    std::uint64_t selectedNodeId_ = 0;
    bool graphValidated_ = false;
    bool compilePending_ = false;
    bool needsInitialCompile_ = false;
    bool showShaderPreview_ = false;
    bool showPreviewPanel_ = true;
    bool showInspectorPanel_ = true;
    bool fitGraphOnNextFrame_ = true;
    bool imguiWin32Ready_ = false;
    bool imguiDx11Ready_ = false;

    std::uint64_t labelEditNode_ = 0;
    std::array<char, 160> labelBuffer_{};
    std::uint64_t textureEditNode_ = 0;
    std::array<char, 512> textureBuffer_{};

    std::optional<MaterialData> activeEditBefore_;
    std::string activeEditDescription_;
    bool activeEditChanged_ = false;
    std::optional<MaterialData> nodeMoveBefore_;
    Graphics::Viewport previewViewport_;
    Gameplay::Scene previewScene_;
    EntityId previewMeshId_ = 0;
    bool previewInitialized_ = false;
    int previewPrimitive_ = 2;
    float createNodeAtX_ = 0.0f;
    float createNodeAtY_ = 0.0f;
    std::vector<Assets::GraphNode> clipboardNodes_;
    std::vector<Assets::GraphLink> clipboardLinks_;
    bool previewAutoRotate_ = false;
    bool panningCanvas_ = false;
    float canvasPanStartX_ = 0.0f;
    float canvasPanStartY_ = 0.0f;
    std::uint64_t pendingPinNode_ = 0;
    std::uint64_t pendingPinId_ = 0;
    bool pendingPinIsOutput_ = false;
    Assets::GraphPinType pendingPinType_ = Assets::GraphPinType::Invalid;
    float previewPanelWidth_ = 260.0f;
    float inspectorPanelWidth_ = 340.0f;
    std::string previewMaterialPath_;
    std::string previewMeshAsset_;

    bool CreateGraphics();
    void CreateNodeEditorContext();
    static bool SaveNodeEditorSettings(const char* data, std::size_t size,
        ax::NodeEditor::SaveReasonFlags reason, void* userPointer);
    static std::size_t LoadNodeEditorSettings(char* data, void* userPointer);
    bool CreateRenderTarget();
    void ResizeGraphics(UINT width, UINT height);
    void ShutdownGraphics();
    void ResetNodeEditor();
    void UpdateNodeEditorSettingsPath();
    void RenderFrame();
    void DrawInterface();
    void DrawNodePicker(const char* popupId, std::string& selectedType);
    bool DrawNodeSearchList(std::string& selectedType);
    void DrawGraphNode(const Assets::GraphNode& node);
    void DrawInspector();
    void DrawValidationStatus();
    void DrawShaderPreview();
    void DrawPreviewViewport();
    bool EnsurePreviewViewport();

    Assets::GraphNode* FindNode(std::uint64_t nodeId);
    const Assets::GraphNode* FindNode(std::uint64_t nodeId) const;
    const Assets::GraphPin* FindPin(std::uint64_t nodeId, std::uint64_t pinId, bool isOutput) const;
    PinRef FindEditorPin(std::uint64_t editorPinId) const;

    void AddNode(const std::string& typeName, const ImVec2& position);
    void HandleAssetDrop(const std::string& assetPath, const ImVec2& position);
    void ConnectPendingPinToNewNode();
    void CopySelectedNodes(bool cut);
    void PasteNodes();
    void DuplicateSelectedNodes();
    void RemoveNode(std::uint64_t nodeId);
    void Connect(std::uint64_t outputNode, std::uint64_t outputPin,
                 std::uint64_t inputNode, std::uint64_t inputPin);
    void DisconnectLink(std::uint64_t linkId);
    void ToggleUseGraph();
    void ValidateAndCacheShader();
    void ApplyMaterialPreview();

    void PushUndo(const MaterialData& before, const char* description);
    void BeginUiEdit(const MaterialData& before, const char* description);
    void FinishUiEdit();
};

} // namespace Transdersal::EditorUI
