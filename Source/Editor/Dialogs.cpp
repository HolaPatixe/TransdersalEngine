#include "Dialogs.h"
#include "EditorTheme.h"
#include "../Assets/MeshBuilder.h"
#include "../Core/CoreApi.h"
#include "../Core/Log.h"

#include <commdlg.h>
#include <shobjidl.h>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace Transdersal::EditorUI::Dialogs {
namespace {
struct ModalState {
    bool done = false;
    bool accepted = false;
    HWND dialog = nullptr;
};

template <typename T>
struct TypedDialogData {
    ModalState base;
    T* payload = nullptr;
    std::vector<HWND> controls;
    HFONT font = nullptr;
    HBRUSH bgBrush = nullptr;
    HBRUSH editBrush = nullptr;
};

void RunModalLoop(HWND parent, HWND dlg, ModalState& state) {
    EnableWindow(parent, FALSE);
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);
    MSG msg{};
    while (!state.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            state.done = true;
            state.accepted = false;
            break;
        }
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
    DestroyWindow(dlg);
}

HWND CreateModalWindow(HWND owner, const wchar_t* className, const wchar_t* title, int w, int h, WNDPROC proc, void* userData) {
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSEXW existing{};
    existing.cbSize = sizeof(existing);
    if (!GetClassInfoExW(hInst, className, &existing)) {
        static HBRUSH sharedPanelBrush = CreateSolidBrush(Colors::kPanel);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.hInstance = hInst;
        wc.lpfnWndProc = proc;
        wc.lpszClassName = className;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = sharedPanelBrush;
        RegisterClassExW(&wc);
    }

    RECT pr{};
    GetWindowRect(owner, &pr);
    const int x = pr.left + (pr.right - pr.left - w) / 2;
    const int y = pr.top + (pr.bottom - pr.top - h) / 2;
    return CreateWindowExW(WS_EX_DLGMODALFRAME, className, title,
        WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, h, owner, nullptr, hInst, userData);
}

std::wstring GetText(HWND edit) {
    const int len = GetWindowTextLengthW(edit);
    std::wstring buf(static_cast<std::size_t>((std::max)(0, len)) + 1, L'\0');
    GetWindowTextW(edit, buf.data(), len + 1);
    buf.resize(static_cast<std::size_t>((std::max)(0, len)));
    return buf;
}

float GetFloat(HWND edit, float fallback) {
    const auto txt = GetText(edit);
    wchar_t* end = nullptr;
    const float v = std::wcstof(txt.c_str(), &end);
    return (end != txt.c_str() && std::isfinite(v)) ? v : fallback;
}
}

bool BrowseForFolder(HWND owner, std::filesystem::path& outFolder) {
    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninit = SUCCEEDED(coHr);
    IFileOpenDialog* dialog = nullptr;
    bool result = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST | FOS_FORCEFILESYSTEM);
        dialog->SetTitle(L"Select Project Folder");
        if (SUCCEEDED(dialog->Show(owner))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dialog->GetResult(&item))) {
                PWSTR pathStr = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &pathStr))) {
                    outFolder = pathStr;
                    CoTaskMemFree(pathStr);
                    result = true;
                }
                item->Release();
            }
        }
        dialog->Release();
    }
    if (uninit) CoUninitialize();
    return result;
}

bool PickColorRGB(HWND owner, Vec3& colorInOut) {
    static COLORREF customColors[16]{
        RGB(61,214,164), RGB(230,238,236), RGB(255,232,194), RGB(110,165,225),
        RGB(235,96,86),  RGB(236,184,72),  RGB(188,128,224), RGB(80,100,94)
    };
    const BYTE r = static_cast<BYTE>((std::clamp)(colorInOut.x, 0.0f, 1.0f) * 255.0f);
    const BYTE g = static_cast<BYTE>((std::clamp)(colorInOut.y, 0.0f, 1.0f) * 255.0f);
    const BYTE b = static_cast<BYTE>((std::clamp)(colorInOut.z, 0.0f, 1.0f) * 255.0f);
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = owner;
    cc.lpCustColors = customColors;
    cc.rgbResult = RGB(r, g, b);
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!ChooseColorW(&cc)) return false;
    colorInOut.x = GetRValue(cc.rgbResult) / 255.0f;
    colorInOut.y = GetGValue(cc.rgbResult) / 255.0f;
    colorInOut.z = GetBValue(cc.rgbResult) / 255.0f;
    return true;
}

bool PromptText(HWND owner, const wchar_t* title, const wchar_t* label, std::wstring& valueInOut) {
    struct Payload { std::wstring label; std::wstring value; };
    Payload payload{label, valueInOut};
    TypedDialogData<Payload> data;
    data.payload = &payload;

    auto proc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* d = reinterpret_cast<TypedDialogData<Payload>*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            d = static_cast<TypedDialogData<Payload>*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(d));
        }
        if (!d) return DefWindowProcW(hwnd, msg, wp, lp);
        switch (msg) {
        case WM_CREATE: {
            d->font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI");
            d->bgBrush = CreateSolidBrush(Colors::kPanel);
            d->editBrush = CreateSolidBrush(Colors::kInput);
            HWND lbl = CreateWindowExW(0, L"STATIC", d->payload->label.c_str(), WS_CHILD | WS_VISIBLE, 16, 16, 350, 22, hwnd, nullptr, nullptr, nullptr);
            HWND edt = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", d->payload->value.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 16, 42, 350, 26, hwnd, reinterpret_cast<HMENU>(101), nullptr, nullptr);
            HWND ok = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 198, 82, 80, 28, hwnd, reinterpret_cast<HMENU>(IDOK), nullptr, nullptr);
            HWND cancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 286, 82, 80, 28, hwnd, reinterpret_cast<HMENU>(IDCANCEL), nullptr, nullptr);
            for (HWND h : {lbl, edt, ok, cancel}) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            d->controls = {edt};
            SetFocus(edt);
            SendMessageW(edt, EM_SETSEL, 0, -1);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
            SetTextColor(reinterpret_cast<HDC>(wp), Colors::kText);
            SetBkColor(reinterpret_cast<HDC>(wp), Colors::kPanel);
            return reinterpret_cast<LRESULT>(d->bgBrush);
        case WM_CTLCOLOREDIT:
            SetTextColor(reinterpret_cast<HDC>(wp), Colors::kText);
            SetBkColor(reinterpret_cast<HDC>(wp), Colors::kInput);
            return reinterpret_cast<LRESULT>(d->editBrush);
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                d->payload->value = GetText(d->controls[0]);
                d->base.accepted = true;
                d->base.done = true;
                return 0;
            }
            if (LOWORD(wp) == IDCANCEL) {
                d->base.accepted = false;
                d->base.done = true;
                return 0;
            }
            return 0;
        case WM_CLOSE:
            d->base.accepted = false;
            d->base.done = true;
            return 0;
        case WM_DESTROY:
            if (d->font) DeleteObject(d->font);
            if (d->bgBrush) DeleteObject(d->bgBrush);
            if (d->editBrush) DeleteObject(d->editBrush);
            return 0;
        default: return DefWindowProcW(hwnd, msg, wp, lp);
        }
    };

    HWND dlg = CreateModalWindow(owner, L"TransdersalPromptDlg", title, 398, 155, proc, &data);
    if (!dlg) return false;
    RunModalLoop(owner, dlg, data.base);
    if (data.base.accepted) {
        valueInOut = payload.value;
        return true;
    }
    return false;
}

bool ShowProceduralMeshDialog(HWND owner, ProceduralMeshRequest& reqOut) {
    TypedDialogData<ProceduralMeshRequest> data;
    data.payload = &reqOut;

    auto proc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* d = reinterpret_cast<TypedDialogData<ProceduralMeshRequest>*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            d = static_cast<TypedDialogData<ProceduralMeshRequest>*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(d));
        }
        if (!d) return DefWindowProcW(hwnd, msg, wp, lp);
        switch (msg) {
        case WM_CREATE: {
            d->font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI");
            d->bgBrush = CreateSolidBrush(Colors::kPanel);
            d->editBrush = CreateSolidBrush(Colors::kInput);
            auto addLbl = [&](const wchar_t* t, int x, int y, int w) {
                HWND h = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE, x, y, w, 20, hwnd, nullptr, nullptr, nullptr);
                SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            };
            auto addEdt = [&](const wchar_t* t, int x, int y, int w) {
                HWND h = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x, y, w, 24, hwnd, nullptr, nullptr, nullptr);
                SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
                return h;
            };

            addLbl(L"Generator Type:", 16, 16, 130);
            HWND combo = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, 150, 14, 210, 200, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(combo, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            const wchar_t* types[] = {L"Box", L"UV Sphere", L"Pipe (Hollow Tube)", L"Rock (Procedural)", L"Cracked Wall", L"Relief Wall", L"Plane"};
            for (const auto* t : types) SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t));
            SendMessageW(combo, CB_SETCURSEL, d->payload->typeIndex, 0);

            addLbl(L"Asset Name:", 16, 48, 130);
            HWND nameEdt = addEdt(ToWide(d->payload->assetName).c_str(), 150, 46, 210);
            addLbl(L"Size / Radius / Width:", 16, 80, 130);
            HWND aEdt = addEdt(L"1.0", 150, 78, 90);
            addLbl(L"Thick / Rough / Height:", 16, 112, 130);
            HWND bEdt = addEdt(L"0.25", 150, 110, 90);
            addLbl(L"Jagged / Length:", 16, 144, 130);
            HWND cEdt = addEdt(L"0.2", 150, 142, 90);
            addLbl(L"Segments:", 16, 176, 130);
            HWND segEdt = addEdt(L"24", 150, 174, 90);
            addLbl(L"Random Seed:", 16, 208, 130);
            HWND seedEdt = addEdt(L"714", 150, 206, 90);

            HWND spawnChk = CreateWindowExW(0, L"BUTTON", L"Spawn entity in active scene", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                16, 240, 260, 22, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(spawnChk, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            SendMessageW(spawnChk, BM_SETCHECK, d->payload->spawnInScene ? BST_CHECKED : BST_UNCHECKED, 0);

            HWND ok = CreateWindowExW(0, L"BUTTON", L"Generate", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 190, 276, 85, 28, hwnd, reinterpret_cast<HMENU>(IDOK), nullptr, nullptr);
            HWND cancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 282, 276, 80, 28, hwnd, reinterpret_cast<HMENU>(IDCANCEL), nullptr, nullptr);
            SendMessageW(ok, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            SendMessageW(cancel, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            d->controls = {combo, nameEdt, aEdt, bEdt, cEdt, segEdt, seedEdt, spawnChk};
            return 0;
        }
        case WM_CTLCOLORSTATIC:
            SetTextColor(reinterpret_cast<HDC>(wp), Colors::kText);
            SetBkColor(reinterpret_cast<HDC>(wp), Colors::kPanel);
            return reinterpret_cast<LRESULT>(d->bgBrush);
        case WM_CTLCOLOREDIT:
            SetTextColor(reinterpret_cast<HDC>(wp), Colors::kText);
            SetBkColor(reinterpret_cast<HDC>(wp), Colors::kInput);
            return reinterpret_cast<LRESULT>(d->editBrush);
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                d->payload->typeIndex = static_cast<int>(SendMessageW(d->controls[0], CB_GETCURSEL, 0, 0));
                d->payload->assetName = ToUtf8(GetText(d->controls[1]));
                d->payload->paramA = (std::max)(0.05f, GetFloat(d->controls[2], 1.0f));
                d->payload->paramB = (std::max)(0.01f, GetFloat(d->controls[3], 0.25f));
                d->payload->paramC = (std::max)(0.01f, GetFloat(d->controls[4], 0.2f));
                d->payload->segments = (std::clamp)(static_cast<int>(GetFloat(d->controls[5], 24.0f)), 3, 128);
                d->payload->seed = static_cast<unsigned int>((std::max)(1.0f, GetFloat(d->controls[6], 714.0f)));
                d->payload->spawnInScene = SendMessageW(d->controls[7], BM_GETCHECK, 0, 0) == BST_CHECKED;
                d->base.accepted = true;
                d->base.done = true;
                return 0;
            }
            if (LOWORD(wp) == IDCANCEL) {
                d->base.accepted = false;
                d->base.done = true;
                return 0;
            }
            return 0;
        case WM_CLOSE:
            d->base.accepted = false;
            d->base.done = true;
            return 0;
        case WM_DESTROY:
            if (d->font) DeleteObject(d->font);
            if (d->bgBrush) DeleteObject(d->bgBrush);
            if (d->editBrush) DeleteObject(d->editBrush);
            return 0;
        default: return DefWindowProcW(hwnd, msg, wp, lp);
        }
    };

    HWND dlg = CreateModalWindow(owner, L"TransdersalProcMeshDlg", L"Procedural Mesh Generator", 392, 354, proc, &data);
    if (!dlg) return false;
    RunModalLoop(owner, dlg, data.base);
    return data.base.accepted;
}

MeshData BuildRequestedProceduralMesh(const ProceduralMeshRequest& req) {
    constexpr float defaultColor[4] = {0.62f, 0.68f, 0.65f, 1.0f};
    constexpr float crackColor[4] = {0.16f, 0.18f, 0.19f, 1.0f};
    const unsigned int seg = static_cast<unsigned int>((std::clamp)(req.segments, 3, 128));
    switch (req.typeIndex) {
    case 0: return MeshBuilder::Box(0, 0, 0, req.paramA, req.paramA, req.paramA, defaultColor);
    case 1: return MeshBuilder::UvSphere(0, 0, 0, req.paramA * 0.5f, seg, (std::max)(2u, seg / 2u), defaultColor);
    case 2: {
        const float len = (std::max)(0.4f, req.paramC * 4.0f);
        const float r = (std::max)(0.1f, req.paramA * 0.5f);
        const float thick = (std::clamp)(req.paramB, 0.02f, r * 0.85f);
        std::vector<MeshPoint> pts = {
            {-len * 0.5f, 0.0f, 0.0f},
            {-len * 0.16f, len * 0.12f, len * 0.10f},
            { len * 0.16f, len * 0.12f, -len * 0.10f},
            { len * 0.5f, 0.0f, 0.0f}
        };
        return MeshBuilder::Pipe(pts, r, thick, seg, defaultColor, true);
    }
    case 3: return MeshBuilder::Rock(0, 0, 0, req.paramA * 0.5f, seg, (std::max)(2u, seg / 2u), (std::clamp)(req.paramB, 0.0f, 0.85f), req.seed, defaultColor);
    case 4: return MeshBuilder::CrackedWall(req.paramA, (std::max)(0.5f, req.paramB * 4.0f), seg, 3, (std::clamp)(req.paramC, 0.02f, 0.4f), defaultColor, crackColor, req.seed);
    case 5: return MeshBuilder::ReliefWall(req.paramA, (std::max)(0.5f, req.paramB * 4.0f), seg, seg, (std::clamp)(req.paramC, 0.02f, 0.6f), defaultColor, req.seed);
    default: return MeshBuilder::Plane(req.paramA * 0.5f, defaultColor);
    }
}

bool ShowProjectSettingsDialog(HWND owner, Project& project) {
    TypedDialogData<Project> data;
    data.payload = &project;

    auto proc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* d = reinterpret_cast<TypedDialogData<Project>*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            d = static_cast<TypedDialogData<Project>*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(d));
        }
        if (!d) return DefWindowProcW(hwnd, msg, wp, lp);
        switch (msg) {
        case WM_CREATE: {
            d->font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI");
            d->bgBrush = CreateSolidBrush(Colors::kPanel);
            d->editBrush = CreateSolidBrush(Colors::kInput);
            auto addLbl = [&](const wchar_t* t, int x, int y, int w) {
                HWND h = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE, x, y, w, 20, hwnd, nullptr, nullptr, nullptr);
                SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            };
            addLbl(L"Project Name:", 16, 18, 120);
            HWND nameEdt = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", ToWide(d->payload->name).c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 140, 16, 250, 24, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(nameEdt, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);

            addLbl(L"Startup Scene:", 16, 52, 120);
            HWND sceneCombo = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, 140, 50, 250, 200, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(sceneCombo, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            std::error_code ec;
            const auto currentStartup = std::filesystem::relative(d->payload->startupScenePath, d->payload->rootPath, ec).generic_wstring();
            int selIdx = 0;
            int idx = 0;
            for (const auto& a : d->payload->assets) {
                if (a.type != AssetType::Scene) continue;
                const auto rel = a.path.generic_wstring();
                SendMessageW(sceneCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(rel.c_str()));
                if (rel == currentStartup) selIdx = idx;
                ++idx;
            }
            if (idx > 0) SendMessageW(sceneCombo, CB_SETCURSEL, selIdx, 0);

            addLbl(L"Shadow Quality:", 16, 86, 120);
            HWND shadCombo = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, 140, 84, 250, 140, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(shadCombo, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            for (const auto* s : {L"Off", L"Medium", L"High"}) SendMessageW(shadCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s));
            int shadSel = d->payload->shadowQuality == "Off" ? 0 : d->payload->shadowQuality == "Medium" ? 1 : 2;
            SendMessageW(shadCombo, CB_SETCURSEL, shadSel, 0);

            addLbl(L"Default Gravity:", 16, 120, 120);
            wchar_t gravBuf[32]{};
            swprintf_s(gravBuf, L"%.2f", d->payload->defaultGravity);
            HWND gravEdt = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", gravBuf, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 140, 118, 110, 24, hwnd, nullptr, nullptr, nullptr);
            SendMessageW(gravEdt, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);

            HWND ok = CreateWindowExW(0, L"BUTTON", L"Save Settings", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 200, 164, 96, 28, hwnd, reinterpret_cast<HMENU>(IDOK), nullptr, nullptr);
            HWND cancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 304, 164, 86, 28, hwnd, reinterpret_cast<HMENU>(IDCANCEL), nullptr, nullptr);
            SendMessageW(ok, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            SendMessageW(cancel, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            d->controls = {nameEdt, sceneCombo, shadCombo, gravEdt};
            return 0;
        }
        case WM_CTLCOLORSTATIC:
            SetTextColor(reinterpret_cast<HDC>(wp), Colors::kText);
            SetBkColor(reinterpret_cast<HDC>(wp), Colors::kPanel);
            return reinterpret_cast<LRESULT>(d->bgBrush);
        case WM_CTLCOLOREDIT:
            SetTextColor(reinterpret_cast<HDC>(wp), Colors::kText);
            SetBkColor(reinterpret_cast<HDC>(wp), Colors::kInput);
            return reinterpret_cast<LRESULT>(d->editBrush);
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                const auto name = ToUtf8(GetText(d->controls[0]));
                if (!name.empty()) d->payload->name = name;
                const int scIdx = static_cast<int>(SendMessageW(d->controls[1], CB_GETCURSEL, 0, 0));
                if (scIdx >= 0) {
                    wchar_t buf[MAX_PATH]{};
                    SendMessageW(d->controls[1], CB_GETLBTEXT, scIdx, reinterpret_cast<LPARAM>(buf));
                    d->payload->startupScenePath = d->payload->rootPath / std::filesystem::path(buf);
                }
                const int shIdx = static_cast<int>(SendMessageW(d->controls[2], CB_GETCURSEL, 0, 0));
                d->payload->shadowQuality = shIdx == 0 ? "Off" : shIdx == 1 ? "Medium" : "High";
                d->payload->defaultGravity = GetFloat(d->controls[3], -9.81f);
                d->base.accepted = true;
                d->base.done = true;
                return 0;
            }
            if (LOWORD(wp) == IDCANCEL) { d->base.accepted = false; d->base.done = true; return 0; }
            return 0;
        case WM_CLOSE: d->base.accepted = false; d->base.done = true; return 0;
        case WM_DESTROY:
            if (d->font) DeleteObject(d->font);
            if (d->bgBrush) DeleteObject(d->bgBrush);
            if (d->editBrush) DeleteObject(d->editBrush);
            return 0;
        default: return DefWindowProcW(hwnd, msg, wp, lp);
        }
    };

    HWND dlg = CreateModalWindow(owner, L"TransdersalProjSettingsDlg", L"Project Settings", 418, 240, proc, &data);
    if (!dlg) return false;
    RunModalLoop(owner, dlg, data.base);
    return data.base.accepted;
}

bool ShowEditorPreferencesDialog(HWND owner, Graphics::ViewportRenderOptions& options) {
    TypedDialogData<Graphics::ViewportRenderOptions> data;
    data.payload = &options;

    auto proc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* d = reinterpret_cast<TypedDialogData<Graphics::ViewportRenderOptions>*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            d = static_cast<TypedDialogData<Graphics::ViewportRenderOptions>*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(d));
        }
        if (!d) return DefWindowProcW(hwnd, msg, wp, lp);
        switch (msg) {
        case WM_CREATE: {
            d->font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI");
            d->bgBrush = CreateSolidBrush(Colors::kPanel);
            d->editBrush = CreateSolidBrush(Colors::kInput);
            auto addLbl = [&](const wchar_t* t, int x, int y, int w) {
                HWND h = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE, x, y, w, 20, hwnd, nullptr, nullptr, nullptr);
                SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            };
            auto addEdt = [&](float val, int x, int y) {
                wchar_t buf[32]{};
                swprintf_s(buf, L"%.2f", val);
                HWND h = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", buf, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x, y, 90, 24, hwnd, nullptr, nullptr, nullptr);
                SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
                return h;
            };
            addLbl(L"Camera Fly Speed:", 16, 18, 150);
            HWND spd = addEdt(d->payload->cameraSpeed, 180, 16);
            addLbl(L"Translate Snap Step:", 16, 50, 150);
            HWND tr = addEdt(d->payload->translateSnapStep, 180, 48);
            addLbl(L"Rotate Snap (deg):", 16, 82, 150);
            HWND rot = addEdt(d->payload->rotateSnapDeg, 180, 80);
            addLbl(L"Scale Snap Step:", 16, 114, 150);
            HWND scl = addEdt(d->payload->scaleSnapStep, 180, 112);

            HWND ok = CreateWindowExW(0, L"BUTTON", L"Apply", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 130, 158, 82, 28, hwnd, reinterpret_cast<HMENU>(IDOK), nullptr, nullptr);
            HWND cancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 220, 158, 82, 28, hwnd, reinterpret_cast<HMENU>(IDCANCEL), nullptr, nullptr);
            SendMessageW(ok, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            SendMessageW(cancel, WM_SETFONT, reinterpret_cast<WPARAM>(d->font), TRUE);
            d->controls = {spd, tr, rot, scl};
            return 0;
        }
        case WM_CTLCOLORSTATIC:
            SetTextColor(reinterpret_cast<HDC>(wp), Colors::kText);
            SetBkColor(reinterpret_cast<HDC>(wp), Colors::kPanel);
            return reinterpret_cast<LRESULT>(d->bgBrush);
        case WM_CTLCOLOREDIT:
            SetTextColor(reinterpret_cast<HDC>(wp), Colors::kText);
            SetBkColor(reinterpret_cast<HDC>(wp), Colors::kInput);
            return reinterpret_cast<LRESULT>(d->editBrush);
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                d->payload->cameraSpeed = (std::clamp)(GetFloat(d->controls[0], 6.0f), 0.5f, 60.0f);
                d->payload->translateSnapStep = (std::clamp)(GetFloat(d->controls[1], 0.5f), 0.01f, 20.0f);
                d->payload->rotateSnapDeg = (std::clamp)(GetFloat(d->controls[2], 15.0f), 1.0f, 90.0f);
                d->payload->scaleSnapStep = (std::clamp)(GetFloat(d->controls[3], 0.1f), 0.01f, 5.0f);
                d->base.accepted = true;
                d->base.done = true;
                return 0;
            }
            if (LOWORD(wp) == IDCANCEL) { d->base.accepted = false; d->base.done = true; return 0; }
            return 0;
        case WM_CLOSE: d->base.accepted = false; d->base.done = true; return 0;
        case WM_DESTROY:
            if (d->font) DeleteObject(d->font);
            if (d->bgBrush) DeleteObject(d->bgBrush);
            if (d->editBrush) DeleteObject(d->editBrush);
            return 0;
        default: return DefWindowProcW(hwnd, msg, wp, lp);
        }
    };

    HWND dlg = CreateModalWindow(owner, L"TransdersalPrefsDlg", L"Editor Preferences", 332, 234, proc, &data);
    if (!dlg) return false;
    RunModalLoop(owner, dlg, data.base);
    return data.base.accepted;
}

void ShowAboutAndLogDialog(HWND owner, const std::wstring& engineSummary) {
    std::wstringstream ss;
    ss << L"Transdersal Engine (" << ToWide(TransdersalCoreVersion()) << L")\r\n"
       << L"DirectX 11 Real-Time Editor & Simulation Platform\r\n"
       << engineSummary << L"\r\n\r\n"
       << L"Shortcuts:\r\n"
       << L"  RMB + WASD / QE : Fly Camera (Shift = 3x speed, Wheel = adjust speed)\r\n"
       << L"  LMB Click       : Select Entity / Drag 3D Gizmo\r\n"
       << L"  W / E / R       : Translate / Rotate / Scale Gizmo\r\n"
       << L"  F               : Focus Camera on Selected Entity\r\n"
       << L"  Ctrl+Z / Ctrl+Y : Undo / Redo\r\n"
       << L"  Ctrl+S          : Save Active Scene\r\n"
       << L"  Ctrl+D / Del    : Duplicate / Delete Selected Entity\r\n\r\n"
       << L"Recent Engine Log:\r\n";
    const auto logs = Core::Log::Entries();
    const std::size_t start = logs.size() > 24 ? logs.size() - 24 : 0;
    for (std::size_t i = start; i < logs.size(); ++i) {
        const wchar_t* lvl = logs[i].level == Core::LogLevel::Error ? L"ERR"
            : logs[i].level == Core::LogLevel::Warning ? L"WRN" : L"INF";
        ss << L"  [" << lvl << L"][" << ToWide(logs[i].category) << L"] " << ToWide(logs[i].message) << L"\r\n";
    }
    MessageBoxW(owner, ss.str().c_str(), L"About Transdersal Engine & Diagnostics", MB_OK | MB_ICONINFORMATION);
}
}
