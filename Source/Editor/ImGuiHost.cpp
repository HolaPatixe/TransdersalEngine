#include "ImGuiHost.h"
#include "ImGuiTheme.h"
#include "../Host/Resource.h"
#include "../Core/Log.h"

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <wincodec.h>

#include <algorithm>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Transdersal::EditorUI {
namespace {
template <typename T>
void SafeRelease(T*& ptr) noexcept {
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}
} // namespace

ImGuiHost::~ImGuiHost() {
    Shutdown();
}

std::filesystem::path ImGuiHost::ResolveDefaultIconPath() {
    std::error_code ec;
    wchar_t exeBuf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    if (len > 0) {
        const std::filesystem::path exeDir = std::filesystem::path(exeBuf).parent_path();
        const std::filesystem::path candidates[] = {
            exeDir / "resource" / "engine" / "Default.ico",
            exeDir.parent_path() / "resource" / "engine" / "Default.ico",
            exeDir.parent_path().parent_path() / "resource" / "engine" / "Default.ico",
            std::filesystem::current_path(ec) / "resource" / "engine" / "Default.ico"
        };
        for (const auto& c : candidates) {
            if (std::filesystem::exists(c, ec)) return c;
        }
    }
    return std::filesystem::path(L"resource/engine/Default.ico");
}

HICON ImGuiHost::LoadEngineIcon(int sizePx) {
    if (HMODULE exeMod = GetModuleHandleW(nullptr)) {
        if (HICON h = static_cast<HICON>(LoadImageW(exeMod, MAKEINTRESOURCEW(IDI_TRANSDERSAL_ICON),
                IMAGE_ICON, sizePx, sizePx, LR_DEFAULTCOLOR))) {
            return h;
        }
    }
    const auto path = ResolveDefaultIconPath();
    return static_cast<HICON>(LoadImageW(nullptr, path.c_str(), IMAGE_ICON, sizePx, sizePx, LR_LOADFROMFILE));
}

bool ImGuiHost::Initialize(HWND hwnd, UINT dpi) {
    Shutdown();
    hwnd_ = hwnd;
    dpi_ = dpi > 0 ? dpi : 96u;

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    width_ = static_cast<UINT>((std::max)(1L, rc.right - rc.left));
    height_ = static_cast<UINT>((std::max)(1L, rc.bottom - rc.top));

    if (!CreateDeviceAndSwapChain(hwnd_)) return false;
    if (!CreateRenderTarget()) return false;

    IMGUI_CHECKVERSION();
    imgui_ = ImGui::CreateContext();
    if (!imgui_) return false;
    ImGui::SetCurrentContext(imgui_);

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    if (!ImGui_ImplWin32_Init(hwnd_)) return false;
    win32Init_ = true;
    if (!ImGui_ImplDX11_Init(device_, context_)) return false;
    dx11Init_ = true;

    RebuildFontsAndStyle();
    LoadIconTexture();
    return true;
}

void ImGuiHost::Shutdown() {
    if (imgui_) {
        ImGui::SetCurrentContext(imgui_);
        if (dx11Init_) ImGui_ImplDX11_Shutdown();
        if (win32Init_) ImGui_ImplWin32_Shutdown();
        dx11Init_ = false;
        win32Init_ = false;
        ImGui::DestroyContext(imgui_);
        imgui_ = nullptr;
    }
    fonts_ = {};
    SafeRelease(iconSrv_);
    SafeRelease(rtv_);
    SafeRelease(swapChain_);
    SafeRelease(context_);
    SafeRelease(device_);
    hwnd_ = nullptr;
}

bool ImGuiHost::CreateDeviceAndSwapChain(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Width = width_;
    desc.BufferDesc.Height = height_;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hwnd;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL chosen{};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2,
        D3D11_SDK_VERSION, &desc, &swapChain_, &device_, &chosen, &context_);
    if (FAILED(hr)) {
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2,
            D3D11_SDK_VERSION, &desc, &swapChain_, &device_, &chosen, &context_);
        if (FAILED(hr)) {
            Core::Log::Error("Editor", "Failed to create D3D11 device/swapchain for ImGuiHost.");
            return false;
        }
    }
    return true;
}

bool ImGuiHost::CreateRenderTarget() {
    SafeRelease(rtv_);
    ID3D11Texture2D* backBuffer = nullptr;
    if (!swapChain_ || FAILED(swapChain_->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer)))) {
        return false;
    }
    const HRESULT hr = device_->CreateRenderTargetView(backBuffer, nullptr, &rtv_);
    backBuffer->Release();
    return SUCCEEDED(hr);
}

void ImGuiHost::RebuildFontsAndStyle() {
    if (!imgui_) return;
    ImGui::SetCurrentContext(imgui_);
    ImGuiIO& io = ImGui::GetIO();
    const float scale = static_cast<float>(dpi_) / 96.0f;
    fonts_.scale = scale;

    io.Fonts->Clear();
    const std::filesystem::path segoe(L"C:\\Windows\\Fonts\\segoeui.ttf");
    const std::filesystem::path segoeBold(L"C:\\Windows\\Fonts\\segoeuib.ttf");
    const std::filesystem::path consolas(L"C:\\Windows\\Fonts\\consola.ttf");
    std::error_code ec;

    if (std::filesystem::exists(segoe, ec)) {
        fonts_.regular = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", std::round(15.5f * scale));
    }
    if (!fonts_.regular) {
        fonts_.regular = io.Fonts->AddFontDefault();
    }

    if (std::filesystem::exists(segoeBold, ec)) {
        fonts_.bold = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeuib.ttf", std::round(15.5f * scale));
    } else {
        fonts_.bold = fonts_.regular;
    }

    if (std::filesystem::exists(consolas, ec)) {
        fonts_.mono = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\consola.ttf", std::round(13.5f * scale));
    } else {
        fonts_.mono = fonts_.regular;
    }

    ApplyTransdersalTheme(ImGui::GetStyle(), scale);
    fontsDirty_ = false;
}

void ImGuiHost::LoadIconTexture() {
    SafeRelease(iconSrv_);
    if (!device_) return;

    const auto path = ResolveDefaultIconPath();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return;

    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IWICImagingFactory* factory = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;

    auto cleanup = [&]() {
        if (converter) converter->Release();
        if (frame) frame->Release();
        if (decoder) decoder->Release();
        if (factory) factory->Release();
        if (SUCCEEDED(comHr)) CoUninitialize();
    };

    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) {
        cleanup();
        return;
    }
    if (FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder))) {
        cleanup();
        return;
    }
    UINT frameCount = 0;
    decoder->GetFrameCount(&frameCount);
    if (frameCount == 0) {
        cleanup();
        return;
    }

    // Pick largest icon frame up to 256x256 for crisp scaling.
    UINT bestIdx = 0;
    UINT bestArea = 0;
    for (UINT i = 0; i < frameCount; ++i) {
        IWICBitmapFrameDecode* cand = nullptr;
        if (SUCCEEDED(decoder->GetFrame(i, &cand))) {
            UINT w = 0, h = 0;
            cand->GetSize(&w, &h);
            if (w * h > bestArea && w <= 256 && h <= 256) {
                bestArea = w * h;
                bestIdx = i;
            }
            cand->Release();
        }
    }

    if (FAILED(decoder->GetFrame(bestIdx, &frame))) {
        cleanup();
        return;
    }
    UINT w = 0, h = 0;
    frame->GetSize(&w, &h);
    if (w == 0 || h == 0) {
        cleanup();
        return;
    }
    if (FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        cleanup();
        return;
    }

    std::vector<BYTE> pixels(static_cast<std::size_t>(w) * h * 4);
    if (FAILED(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(pixels.size()), pixels.data()))) {
        cleanup();
        return;
    }

    D3D11_TEXTURE2D_DESC td{};
    td.Width = w;
    td.Height = h;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData{pixels.data(), w * 4, 0};
    ID3D11Texture2D* tex = nullptr;
    if (SUCCEEDED(device_->CreateTexture2D(&td, &initData, &tex))) {
        device_->CreateShaderResourceView(tex, nullptr, &iconSrv_);
        tex->Release();
    }
    cleanup();
}

void ImGuiHost::Resize(UINT width, UINT height) {
    if (!swapChain_ || width == 0 || height == 0) return;
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    SafeRelease(rtv_);
    if (SUCCEEDED(swapChain_->ResizeBuffers(0, width_, height_, DXGI_FORMAT_UNKNOWN, 0))) {
        CreateRenderTarget();
    }
}

void ImGuiHost::UpdateDpi(UINT newDpi) {
    if (newDpi == 0 || newDpi == dpi_) return;
    dpi_ = newDpi;
    fontsDirty_ = true;
}

bool ImGuiHost::BeginFrame() {
    if (!imgui_ || !device_ || !context_ || !rtv_) return false;
    ImGui::SetCurrentContext(imgui_);
    if (fontsDirty_) {
        RebuildFontsAndStyle();
    }
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    return true;
}

void ImGuiHost::EndFrame(bool vsync) {
    if (!imgui_ || !context_ || !rtv_ || !swapChain_) return;
    ImGui::SetCurrentContext(imgui_);
    ImGui::Render();

    const float clearColor[4] = {0.082f, 0.082f, 0.086f, 1.0f};
    context_->OMSetRenderTargets(1, &rtv_, nullptr);
    context_->ClearRenderTargetView(rtv_, clearColor);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    swapChain_->Present(vsync ? 1u : 0u, 0);
}

bool ImGuiHost::HandleWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (!imgui_) return false;
    ImGui::SetCurrentContext(imgui_);
    return ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp) != 0;
}

} // namespace Transdersal::EditorUI
