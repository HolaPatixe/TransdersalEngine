#include <windows.h>
#include <shellapi.h>
#include <string>
#include <filesystem>

#include "../Core/CoreApi.h"
#include "../Core/Log.h"
#include "../Editor/ImGuiHost.h"
#include "HubUI.h"

namespace {

void EnableDpiAwareness() {
    using SetDpiContextFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        auto fn = reinterpret_cast<SetDpiContextFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn && fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return;
    }
    SetProcessDPIAware();
}

void ApplyDarkTitleBar(HWND window) {
    if (!window) return;
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    using SetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    const auto setAttribute = reinterpret_cast<SetWindowAttributeFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (setAttribute) {
        const BOOL enabled = TRUE;
        constexpr DWORD kUseImmersiveDarkMode = 20;
        if (FAILED(setAttribute(window, kUseImmersiveDarkMode, &enabled, sizeof(enabled)))) {
            constexpr DWORD kUseImmersiveDarkModeLegacy = 19;
            setAttribute(window, kUseImmersiveDarkModeLegacy, &enabled, sizeof(enabled));
        }
    }
    FreeLibrary(dwm);
}

std::filesystem::path SiblingExe(const wchar_t* name) {
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::filesystem::path p = (len > 0) ? std::filesystem::path(buf) : std::filesystem::current_path();
    p.remove_filename();
    p /= name;
    return p;
}

bool LaunchEditor(const std::filesystem::path& projectPath) {
    const auto editor = SiblingExe(L"TransdersalEngine.exe");
    if (!std::filesystem::exists(editor)) return false;
    std::wstring args = L"\"" + projectPath.wstring() + L"\"";
    const INT_PTR result = reinterpret_cast<INT_PTR>(
        ShellExecuteW(nullptr, L"open", editor.wstring().c_str(), args.c_str(), nullptr, SW_SHOWNORMAL));
    return result > 32;
}

constexpr wchar_t kWindowClass[] = L"TransdersalHubWindow";

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    EnableDpiAwareness();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = instance;
    wc.lpfnWndProc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        return DefWindowProcW(hwnd, msg, wp, lp);
    };
    wc.lpszClassName = kWindowClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = Transdersal::EditorUI::ImGuiHost::LoadEngineIcon(32);
    wc.hIconSm = Transdersal::EditorUI::ImGuiHost::LoadEngineIcon(16);
    if (!RegisterClassExW(&wc)) return 1;

    RECT bounds{0, 0, 1280, 800};
    AdjustWindowRect(&bounds, WS_OVERLAPPEDWINDOW, FALSE);
    HWND window = CreateWindowExW(0, kWindowClass, L"Transdersal Hub",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, bounds.right - bounds.left, bounds.bottom - bounds.top,
        nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    ApplyDarkTitleBar(window);
    if (wc.hIcon) SendMessageW(window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(wc.hIcon));
    if (wc.hIconSm) SendMessageW(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(wc.hIconSm));

    ShowWindow(window, showCommand);
    UpdateWindow(window);

    Transdersal::EditorUI::ImGuiHost host;
    if (!host.Initialize(window, GetDpiForWindow(window))) {
        Transdersal::Core::Log::Error("Hub", "Failed to initialize ImGui host.");
        return 1;
    }

    Transdersal::EditorUI::HubState state;
    state.preferences = Transdersal::ProjectManager::LoadHubPreferences();
    state.prefViewMode = state.preferences.viewMode;
    state.prefSortMode = state.preferences.sortMode;
    if (!state.preferences.defaultProjectFolder.empty()) {
        std::snprintf(state.defaultFolderBuf, sizeof(state.defaultFolderBuf), "%s",
            state.preferences.defaultProjectFolder.generic_u8string().c_str());
    }
    state.recentProjects = Transdersal::ProjectManager::LoadRecentProjects();

    MSG msg{};
    bool running = true;
    while (running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;

        if (IsIconic(window)) {
            WaitMessage();
            continue;
        }

        const UINT dpi = GetDpiForWindow(window);
        if (dpi != host.Dpi()) {
            host.UpdateDpi(dpi);
        }

        RECT rc{};
        GetClientRect(window, &rc);
        const float w = static_cast<float>((std::max)(1L, rc.right - rc.left));
        const float h = static_cast<float>((std::max)(1L, rc.bottom - rc.top));

        if (!host.BeginFrame()) continue;

        auto launch = Transdersal::EditorUI::DrawHub(host.EngineIconSRV(), host.Fonts(), state, w, h);

        host.EndFrame(true);

        if (launch.has_value()) {
            LaunchEditor(*launch);
            // Keep the Hub running so it retains its state; do not quit.
        }
    }
    return 0;
}
