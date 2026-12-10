#include "Window.h"

namespace Lost {
namespace { constexpr wchar_t kWindowClass[] = L"LOSTWindowClass"; }

void Window::CaptureMouse() {
    if(mouseCaptured_||!handle_)return;
    RECT client{};GetClientRect(handle_,&client);mouseCenter_={(client.left+client.right)/2,(client.top+client.bottom)/2};
    POINT center=mouseCenter_;ClientToScreen(handle_,&center);SetCursorPos(center.x,center.y);
    RECT clip=client;POINT topLeft{clip.left,clip.top},bottomRight{clip.right,clip.bottom};
    ClientToScreen(handle_,&topLeft);ClientToScreen(handle_,&bottomRight);
    clip={topLeft.x,topLeft.y,bottomRight.x,bottomRight.y};ClipCursor(&clip);
    while(ShowCursor(FALSE)>=0){}
    mouseCaptured_=true;ignoreWarpEvent_=true;
}

void Window::ReleaseMouse() {
    if(!mouseCaptured_)return;
    ClipCursor(nullptr);while(ShowCursor(TRUE)<0){}
    mouseCaptured_=false;
}

int Window::Run(HINSTANCE instance, int showCommand) {
    WNDCLASSEXW wc{}; wc.cbSize=sizeof(wc); wc.hInstance=instance; wc.lpfnWndProc=HandleMessage;
    wc.lpszClassName=kWindowClass; wc.hCursor=LoadCursor(nullptr,IDC_ARROW); RegisterClassExW(&wc);
    RECT bounds{0,0,1280,720}; AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE);
    handle_=CreateWindowExW(0,kWindowClass,L"LOST // CONTAINMENT ROOM 7",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,bounds.right-bounds.left,bounds.bottom-bounds.top,nullptr,nullptr,instance,this);
    if(!handle_) return 1;
    ShowWindow(handle_,showCommand);
    SetForegroundWindow(handle_);
    CaptureMouse();
    if(!hud_.Initialize(instance,handle_)){wchar_t message[128]{};swprintf_s(message,L"No se pudo iniciar la interfaz (error Windows %lu).",GetLastError());MessageBoxW(handle_,message,L"LOST",MB_ICONERROR);DestroyWindow(handle_);return 1;}
    if(!renderer_.Initialize(handle_,1280,720)) {
        MessageBoxW(handle_,L"No se pudo iniciar Direct3D 11.",L"LOST",MB_ICONERROR); DestroyWindow(handle_); return 1;
    }
    MSG message{};
    while(message.message!=WM_QUIT) {
        if(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
        else {
            float x=0,z=0;
            const bool modal=hud_.IsGamePaused();
            if(!modal&&(keys_['A']||keys_[VK_LEFT])) x-=1;
            if(!modal&&(keys_['D']||keys_[VK_RIGHT])) x+=1;
            if(!modal&&(keys_['W']||keys_[VK_UP])) z+=1;
            if(!modal&&(keys_['S']||keys_[VK_DOWN])) z-=1;
            const float dt=renderer_.FrameDeltaSeconds();
            renderer_.MovePlayer(x,z,dt,!modal&&keys_[VK_SHIFT]); if(!hud_.IsTerminalOpen())renderer_.Draw();
            bool clues[4]{},bayEvidence[3]{};for(int i=0;i<4;++i)clues[i]=renderer_.ClueCollected(i);for(int i=0;i<3;++i)bayEvidence[i]=renderer_.BayEvidenceFound(i);
            hud_.SetState(renderer_.PlayerStamina(),renderer_.IsPlayerCrouching(),clues,bayEvidence,renderer_.InteractionPrompt());
        }
    }
    renderer_.Shutdown(); return static_cast<int>(message.wParam);
}

LRESULT CALLBACK Window::HandleMessage(HWND window,UINT message,WPARAM wParam,LPARAM lParam) {
    Window* self=reinterpret_cast<Window*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE) {
        auto* create=reinterpret_cast<CREATESTRUCTW*>(lParam); self=static_cast<Window*>(create->lpCreateParams);
        self->handle_=window; SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
    }
    return self?self->ProcessMessage(message,wParam,lParam):DefWindowProcW(window,message,wParam,lParam);
}

LRESULT Window::ProcessMessage(UINT message,WPARAM wParam,LPARAM lParam) {
    switch(message) {
    case WM_SIZE: renderer_.Resize(LOWORD(lParam),HIWORD(lParam)); hud_.SyncToOwner(); return 0;
    case WM_MOVE: hud_.SyncToOwner(); return 0;
    case WM_KEYDOWN:
        if(hud_.IsTerminalOpen()){
            const bool wasOpen=hud_.IsTerminalOpen();hud_.HandleTerminalKey(wParam);
            if(wasOpen&&!hud_.IsTerminalOpen())CaptureMouse();
            return 0;
        }
        if(wParam==VK_ESCAPE){if(hud_.IsModalOpen()){hud_.CloseModal();modalHasClue_=false;modalHasEvidence_=false;}else DestroyWindow(handle_);return 0;}
        if((wParam==VK_RETURN||wParam=='E')&&!(lParam&(1LL<<30))&&hud_.IsModalOpen()){
            if(modalHasClue_)hud_.ShowToast(L"Evidence recorded in access fragments.");
            else if(modalHasEvidence_)hud_.ShowToast(L"New file indexed in the registry.");
            modalHasClue_=false;modalHasEvidence_=false;hud_.CloseModal();return 0;
        }
        if(wParam=='C'&&!(lParam&(1LL<<30))&&!hud_.IsModalOpen())renderer_.SetPlayerCrouching(!renderer_.IsPlayerCrouching());
        if(wParam=='E'&&!(lParam&(1LL<<30))){
            if(hud_.IsModalOpen())return 0;
            const std::wstring text=renderer_.TryInteract();
            if(!text.empty()){
                if(text.find(L"ACCESS CODE: 0341")!=std::wstring::npos){ReleaseMouse();hud_.OpenTerminal();return 0;}
                modalHasClue_=text.find(L"CODE FRAGMENT:")!=std::wstring::npos;
                modalHasEvidence_=text.find(L"REGISTRY FILE INDEXED.")!=std::wstring::npos;
                hud_.ShowModal(text);
            }
        }
        if(wParam<256)keys_[wParam]=true;
        return 0;
    case WM_KEYUP: if(wParam<256)keys_[wParam]=false; return 0;
    case WM_CHAR: if(hud_.IsTerminalOpen()){hud_.HandleTerminalChar(static_cast<wchar_t>(wParam));return 0;} return 0;
    case WM_MOUSEMOVE: {
        if(mouseCaptured_&&GetForegroundWindow()==handle_&&!hud_.IsModalOpen()) {
            POINT point{static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam))};
            if(ignoreWarpEvent_){ignoreWarpEvent_=false;return 0;}
            const float dx=static_cast<float>(point.x-mouseCenter_.x),dy=static_cast<float>(point.y-mouseCenter_.y);
            if(dx!=0||dy!=0){
                renderer_.LookPlayer(dx,dy);
                RECT client{};GetClientRect(handle_,&client);mouseCenter_={(client.left+client.right)/2,(client.top+client.bottom)/2};
                POINT middle=mouseCenter_;ClientToScreen(handle_,&middle);SetCursorPos(middle.x,middle.y);ignoreWarpEvent_=true;
            }
        }
        return 0;
    }
    case WM_KILLFOCUS: for(bool& key:keys_)key=false; ReleaseMouse(); return 0;
    case WM_SETFOCUS: CaptureMouse(); return 0;
    case WM_LBUTTONDOWN:
        if(hud_.IsTerminalOpen()){
            RECT client{};GetClientRect(handle_,&client);
            hud_.HandleTerminalClick(static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam)),client.right,client.bottom);
            if(!hud_.IsTerminalOpen())CaptureMouse();
            return 0;
        }
        CaptureMouse(); return 0;
    case WM_DESTROY: ReleaseMouse(); hud_.Shutdown(); PostQuitMessage(0); return 0;
    default: return DefWindowProcW(handle_,message,wParam,lParam);
    }
}
}
