#include "HudOverlay.h"
#include <algorithm>

namespace Lost {
namespace {
constexpr wchar_t kClassName[] = L"LOSTHudOverlay";
constexpr COLORREF kKeyColor = RGB(255, 0, 255);
void Fill(HDC dc, int left, int top, int right, int bottom, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    RECT rect{left, top, right, bottom};
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}
void Text(HDC dc, const std::wstring& value, RECT rect, COLORREF color, int size, UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE) {
    SetTextColor(dc, color);
    HFONT font = CreateFontW(-size, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    HGDIOBJ old = SelectObject(dc, font);
    DrawTextW(dc, value.c_str(), static_cast<int>(value.size()), &rect, flags);
    SelectObject(dc, old);
    DeleteObject(font);
}
}

bool HudOverlay::Initialize(HINSTANCE instance, HWND owner) {
    instance_ = instance;
    owner_ = owner;
    WNDCLASSEXW wc{};
    wc.cbSize=sizeof(wc);wc.hInstance=instance_;wc.lpfnWndProc=HandleMessage;
    wc.lpszClassName=kClassName;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    RECT client{}; GetClientRect(owner_, &client);
    POINT origin{0,0};ClientToScreen(owner_,&origin);
    handle_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kClassName,L"",WS_POPUP,origin.x,origin.y,client.right,client.bottom,owner_,nullptr,instance_,this);
    if (!handle_) return false;
    SetLayeredWindowAttributes(handle_, kKeyColor, 0, LWA_COLORKEY);
    SetWindowPos(handle_, HWND_TOP, origin.x, origin.y, client.right, client.bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return true;
}

LRESULT CALLBACK HudOverlay::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<HudOverlay*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if(message==WM_NCCREATE){
        auto* create=reinterpret_cast<CREATESTRUCTW*>(lParam);
        self=static_cast<HudOverlay*>(create->lpCreateParams);
        self->handle_=window;
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    return self ? self->ProcessMessage(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT HudOverlay::ProcessMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_PAINT) {
        PAINTSTRUCT ps{}; HDC dc = BeginPaint(handle_, &ps);
        RECT client{}; GetClientRect(handle_, &client);
        HDC buffer=CreateCompatibleDC(dc);
        HBITMAP bitmap=CreateCompatibleBitmap(dc,client.right,client.bottom);
        HGDIOBJ oldBitmap=SelectObject(buffer,bitmap);
        Fill(buffer, 0, 0, client.right, client.bottom, kKeyColor);
        Paint(buffer, client.right, client.bottom);
        BitBlt(dc,0,0,client.right,client.bottom,buffer,0,0,SRCCOPY);
        SelectObject(buffer,oldBitmap);DeleteObject(bitmap);DeleteDC(buffer);
        EndPaint(handle_, &ps); return 0;
    }
    return DefWindowProcW(handle_, message, wParam, lParam);
}

void HudOverlay::Paint(HDC dc, int width, int height) {
    if(terminal_.IsOpen()){terminal_.Paint(dc,width,height);return;}
    const int scale = (std::max)(1, height / 720);
    const COLORREF green = RGB(129, 235, 157), dim = RGB(205, 220, 208), panel = RGB(10, 19, 15), edge = RGB(47, 87, 60);
    SetBkMode(dc, TRANSPARENT);
    Fill(dc, 22*scale, 20*scale, 344*scale, 61*scale, panel);
    Fill(dc, 22*scale, 20*scale, 24*scale, 61*scale, green);
    RECT title{36*scale, 20*scale, 340*scale, 61*scale};
    Text(dc, L"CONTAINMENT ROOM 7  /  LOCKED", title, green, 13*scale);

    const int right = width - 24*scale;
    RECT inventoryLabel{right-225*scale, 20*scale, right, 40*scale};
    Text(dc, L"EVIDENCE  /  ACCESS FRAGMENTS", inventoryLabel, dim, 12*scale, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    static constexpr wchar_t digits[] = L"0341";
    for (int i=0; i<4; ++i) {
        const int x=right-(4-i)*45*scale;
        Fill(dc,x,46*scale,x+38*scale,88*scale,clues_[i]?RGB(20,54,34):panel);
        HPEN pen=CreatePen(PS_SOLID,scale,clues_[i]?RGB(73,171,100):edge); HGDIOBJ old=SelectObject(dc,pen);
        HGDIOBJ brush=SelectObject(dc,GetStockObject(HOLLOW_BRUSH)); Rectangle(dc,x,46*scale,x+38*scale,88*scale);
        SelectObject(dc,brush); SelectObject(dc,old); DeleteObject(pen);
        RECT slot{x,46*scale,x+38*scale,88*scale};
        Text(dc,clues_[i]?std::wstring(1,digits[i]):L"?",slot,clues_[i]?green:dim,18*scale,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }
    RECT codeLabel{right-180*scale, 95*scale, right, 115*scale};
    Text(dc,L"ACCESS CODE",codeLabel,dim,11*scale,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    std::wstring code; for(int i=0;i<4;++i) code += clues_[i]?digits[i]:L'_';
    RECT codeRect{right-180*scale,113*scale,right,144*scale};
    Text(dc,code,codeRect,green,20*scale,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);

    const int cx=width/2, cy=height/2;
    Fill(dc,cx-1*scale,cy-8*scale,cx+1*scale,cy-3*scale,green);
    Fill(dc,cx-1*scale,cy+3*scale,cx+1*scale,cy+8*scale,green);
    Fill(dc,cx-8*scale,cy-1*scale,cx-3*scale,cy+1*scale,green);
    Fill(dc,cx+3*scale,cy-1*scale,cx+8*scale,cy+1*scale,green);
    if (!prompt_.empty() && modalText_.empty()) {
        RECT hint{cx-220*scale,cy+25*scale,cx+220*scale,cy+55*scale};
        Fill(dc,hint.left,hint.top,hint.right,hint.bottom,panel);
        Text(dc,prompt_,hint,green,12*scale,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }

    RECT controls{22*scale,height-68*scale,560*scale,height-38*scale};
    Text(dc,L"WASD MOVE   SHIFT RUN   C CROUCH   E INSPECT   ESC EXIT",controls,dim,12*scale);
    const int barX=width-210*scale, barY=height-58*scale;
    RECT staminaLabel{barX-90*scale,barY-4*scale,barX-10*scale,barY+12*scale};
    Text(dc,crouching_?L"CROUCH":L"STAMINA",staminaLabel,dim,11*scale,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    Fill(dc,barX,barY,barX+175*scale,barY+8*scale,panel);
    Fill(dc,barX,barY,barX+static_cast<int>(175*scale*stamina_),barY+8*scale,green);

    if (GetTickCount64() < toastUntil_ && !toastText_.empty()) {
        RECT toast{cx-250*scale,height-100*scale,cx+250*scale,height-61*scale};
        Fill(dc,toast.left,toast.top,toast.right,toast.bottom,panel);
        Text(dc,toastText_,toast,green,11*scale,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    }

    if (!modalText_.empty()) {
        const int boxW=(std::min)(720*scale,width-48*scale), boxH=300*scale;
        const int left=(width-boxW)/2, top=(height-boxH)/2;
        Fill(dc,left,top,left+boxW,top+boxH,RGB(7,13,11));
        Fill(dc,left,top,left+boxW,top+2*scale,green);
        HPEN pen=CreatePen(PS_SOLID,scale,edge); HGDIOBJ oldPen=SelectObject(dc,pen);
        HGDIOBJ oldBrush=SelectObject(dc,GetStockObject(HOLLOW_BRUSH)); Rectangle(dc,left,top,left+boxW,top+boxH);
        SelectObject(dc,oldBrush); SelectObject(dc,oldPen); DeleteObject(pen);
        const size_t split=modalText_.find(L'\n');
        const std::wstring heading=modalText_.substr(0,split);
        const std::wstring body=split==std::wstring::npos?L"":modalText_.substr(split+1);
        RECT headingRect{left+30*scale,top+24*scale,left+boxW-30*scale,top+65*scale};
        Text(dc,heading,headingRect,green,17*scale,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
        RECT divider{left+30*scale,top+72*scale,left+boxW-30*scale,top+74*scale}; Fill(dc,divider.left,divider.top,divider.right,divider.bottom,edge);
        RECT bodyRect{left+30*scale,top+88*scale,left+boxW-30*scale,top+boxH-55*scale};
        Text(dc,body,bodyRect,RGB(197,211,199),12*scale,DT_LEFT|DT_TOP|DT_WORDBREAK|DT_END_ELLIPSIS);
        RECT closeRect{left+30*scale,top+boxH-42*scale,left+boxW-30*scale,top+boxH-15*scale};
        Text(dc,L"E / ENTER  —  CLOSE",closeRect,dim,9*scale,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    }
}

void HudOverlay::SetState(float stamina, bool crouching, const bool clues[4], const bool bayEvidence[3], const std::wstring& prompt) {
    const float clamped=(std::max)(0.0f,(std::min)(1.0f,stamina));
    bool changed=std::abs(clamped-stamina_)>=0.012f||crouching_!=crouching||prompt_!=prompt;
    for(int i=0;i<4;++i)if(clues_[i]!=clues[i])changed=true;
    const ULONGLONG now=GetTickCount64();
    if(toastUntil_&&now>=toastUntil_){toastUntil_=0;changed=true;}
    const bool terminalChanged=terminal_.Tick();
    const bool unlockChanged=terminal_.SetUnlocks(bayEvidence);
    if(changed||terminalChanged||unlockChanged)pendingRefresh_=true;
    stamina_=clamped;crouching_=crouching;prompt_=prompt;
    for(int i=0;i<4;++i) clues_[i]=clues[i];
    if(handle_&&pendingRefresh_&&now-lastRefresh_>=66){InvalidateRect(handle_,nullptr,FALSE);lastRefresh_=now;pendingRefresh_=false;}
}
void HudOverlay::ShowModal(const std::wstring& text) { modalText_=text; if(handle_){InvalidateRect(handle_,nullptr,FALSE);lastRefresh_=GetTickCount64();pendingRefresh_=false;} }
void HudOverlay::CloseModal() { modalText_.clear(); if(handle_){InvalidateRect(handle_,nullptr,FALSE);lastRefresh_=GetTickCount64();pendingRefresh_=false;} }
void HudOverlay::ShowToast(const std::wstring& text) { toastText_=text; toastUntil_=GetTickCount64()+3200; if(handle_){InvalidateRect(handle_,nullptr,FALSE);lastRefresh_=GetTickCount64();pendingRefresh_=false;} }
void HudOverlay::OpenTerminal(){terminal_.Open();modalText_.clear();if(handle_){InvalidateRect(handle_,nullptr,FALSE);lastRefresh_=GetTickCount64();pendingRefresh_=false;}}
bool HudOverlay::HandleTerminalKey(WPARAM key){if(!terminal_.IsOpen())return false;terminal_.HandleKey(key);if(!terminal_.IsOpen()&&handle_)InvalidateRect(handle_,nullptr,FALSE);else if(handle_)InvalidateRect(handle_,nullptr,FALSE);return true;}
void HudOverlay::HandleTerminalChar(wchar_t value){if(terminal_.IsOpen()){terminal_.HandleChar(value);if(handle_)InvalidateRect(handle_,nullptr,FALSE);}}
void HudOverlay::HandleTerminalClick(int x,int y,int width,int height){if(terminal_.IsOpen()){terminal_.HandleClick(x,y,width,height);if(handle_)InvalidateRect(handle_,nullptr,FALSE);}}
void HudOverlay::SyncToOwner() {
    if(!handle_||!owner_)return;
    RECT client{};GetClientRect(owner_,&client);
    POINT origin{0,0};ClientToScreen(owner_,&origin);
    SetWindowPos(handle_,HWND_TOP,origin.x,origin.y,client.right,client.bottom,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(handle_,nullptr,FALSE);
}
void HudOverlay::Shutdown() { terminal_.Close();if(handle_){DestroyWindow(handle_);handle_=nullptr;} }
}
