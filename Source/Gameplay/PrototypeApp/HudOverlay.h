#pragma once

#include <windows.h>
#include <string>
#include "TerminalUI.h"

namespace Lost {
class HudOverlay {
public:
    bool Initialize(HINSTANCE instance, HWND owner);
    void SetState(float stamina, bool crouching, const bool clues[4], const bool bayEvidence[3], const std::wstring& prompt);
    void ShowModal(const std::wstring& text);
    void CloseModal();
    bool IsModalOpen() const { return !modalText_.empty(); }
    bool IsTerminalOpen() const { return terminal_.IsOpen(); }
    bool IsGamePaused() const { return IsModalOpen() || IsTerminalOpen(); }
    void OpenTerminal();
    bool HandleTerminalKey(WPARAM key);
    void HandleTerminalChar(wchar_t value);
    void HandleTerminalClick(int x, int y, int width, int height);
    void ShowToast(const std::wstring& text);
    void SyncToOwner();
    void Shutdown();
private:
    static LRESULT CALLBACK HandleMessage(HWND, UINT, WPARAM, LPARAM);
    LRESULT ProcessMessage(UINT, WPARAM, LPARAM);
    void Paint(HDC dc, int width, int height);
    HWND owner_ = nullptr;
    HWND handle_ = nullptr;
    HINSTANCE instance_ = nullptr;
    float stamina_ = 1.0f;
    bool crouching_ = false;
    bool clues_[4]{};
    std::wstring prompt_;
    std::wstring modalText_;
    std::wstring toastText_;
    ULONGLONG toastUntil_ = 0;
    ULONGLONG lastRefresh_ = 0;
    bool pendingRefresh_ = true;
    TerminalUI terminal_;
};
}
