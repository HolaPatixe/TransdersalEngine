#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>
#include <filesystem>
#include <string>

struct ImGuiContext;
struct ImFont;

namespace Transdersal::EditorUI {

struct EngineFonts {
    ImFont* regular = nullptr;
    ImFont* bold = nullptr;
    ImFont* mono = nullptr;
    float scale = 1.0f;
};

class ImGuiHost {
public:
    ImGuiHost() = default;
    ~ImGuiHost();
    ImGuiHost(const ImGuiHost&) = delete;
    ImGuiHost& operator=(const ImGuiHost&) = delete;

    bool Initialize(HWND hwnd, UINT dpi = 96);
    void Shutdown();

    void Resize(UINT width, UINT height);
    void UpdateDpi(UINT newDpi);
    bool BeginFrame();
    void EndFrame(bool vsync = true);
    bool HandleWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    ID3D11Device* Device() const noexcept { return device_; }
    ID3D11DeviceContext* Context() const noexcept { return context_; }
    ImGuiContext* ContextImGui() const noexcept { return imgui_; }
    ID3D11ShaderResourceView* EngineIconSRV() const noexcept { return iconSrv_; }
    const EngineFonts& Fonts() const noexcept { return fonts_; }
    UINT Dpi() const noexcept { return dpi_; }
    bool IsReady() const noexcept { return imgui_ != nullptr && device_ != nullptr; }

    static HICON LoadEngineIcon(int sizePx);
    static std::filesystem::path ResolveDefaultIconPath();

private:
    bool CreateDeviceAndSwapChain(HWND hwnd);
    bool CreateRenderTarget();
    void RebuildFontsAndStyle();
    void LoadIconTexture();

    HWND hwnd_ = nullptr;
    UINT dpi_ = 96;
    UINT width_ = 0;
    UINT height_ = 0;
    bool fontsDirty_ = false;

    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    IDXGISwapChain* swapChain_ = nullptr;
    ID3D11RenderTargetView* rtv_ = nullptr;
    ID3D11ShaderResourceView* iconSrv_ = nullptr;

    ImGuiContext* imgui_ = nullptr;
    EngineFonts fonts_{};
    bool win32Init_ = false;
    bool dx11Init_ = false;
};

} // namespace Transdersal::EditorUI
