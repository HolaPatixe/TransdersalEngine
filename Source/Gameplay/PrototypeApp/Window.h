#pragma once

#include <windows.h>
#include "../../Graphics/PrototypeRenderer.h"
#include "HudOverlay.h"

namespace Lost {
class Window {
public:
    int Run(HINSTANCE instance, int showCommand);
private:
    static LRESULT CALLBACK HandleMessage(HWND, UINT, WPARAM, LPARAM);
    LRESULT ProcessMessage(UINT, WPARAM, LPARAM);
    void CaptureMouse();
    void ReleaseMouse();
    HWND handle_ = nullptr;
    Renderer renderer_;
    HudOverlay hud_;
    bool modalHasClue_=false;
    bool modalHasEvidence_=false;
    bool keys_[256]{};
    bool mouseCaptured_=false;
    POINT mouseCenter_{};
    bool ignoreWarpEvent_=false;
};
}
