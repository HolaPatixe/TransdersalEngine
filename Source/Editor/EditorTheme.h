#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <algorithm>
#include <string>

namespace Transdersal::EditorUI {
namespace Colors {
inline constexpr COLORREF kCanvas        = RGB(12, 16, 19);
inline constexpr COLORREF kMenuBar       = RGB(16, 21, 25);
inline constexpr COLORREF kToolbar       = RGB(19, 25, 30);
inline constexpr COLORREF kPanel         = RGB(21, 27, 32);
inline constexpr COLORREF kHeaderActive  = RGB(32, 43, 50);
inline constexpr COLORREF kHeaderIdle    = RGB(24, 31, 36);
inline constexpr COLORREF kTabActive     = RGB(36, 48, 56);
inline constexpr COLORREF kTabInactive   = RGB(20, 26, 30);
inline constexpr COLORREF kSurface       = RGB(28, 36, 42);
inline constexpr COLORREF kSurfaceHi     = RGB(35, 45, 52);
inline constexpr COLORREF kInput         = RGB(14, 19, 22);
inline constexpr COLORREF kSelected      = RGB(24, 58, 51);
inline constexpr COLORREF kHover         = RGB(33, 43, 50);
inline constexpr COLORREF kBorder        = RGB(42, 54, 61);
inline constexpr COLORREF kBorderHi      = RGB(64, 82, 92);
inline constexpr COLORREF kAccent        = RGB(61, 214, 164);
inline constexpr COLORREF kAccentDim     = RGB(30, 108, 84);
inline constexpr COLORREF kDropZone      = RGB(28, 92, 74);
inline constexpr COLORREF kPlayGreen     = RGB(54, 196, 118);
inline constexpr COLORREF kStopRed       = RGB(214, 78, 72);
inline constexpr COLORREF kText          = RGB(230, 238, 236);
inline constexpr COLORREF kTextSub       = RGB(148, 166, 168);
inline constexpr COLORREF kTextMuted     = RGB(98, 114, 118);
inline constexpr COLORREF kWarning       = RGB(236, 184, 72);
inline constexpr COLORREF kError         = RGB(235, 96, 86);
inline constexpr COLORREF kInfo          = RGB(84, 174, 240);

inline constexpr COLORREF kTypeMesh      = RGB(94, 165, 232);
inline constexpr COLORREF kTypeMat       = RGB(188, 128, 224);
inline constexpr COLORREF kTypeTex       = RGB(224, 152, 86);
inline constexpr COLORREF kTypeScene     = RGB(61, 214, 164);
inline constexpr COLORREF kTypeShader    = RGB(226, 202, 92);
inline constexpr COLORREF kTypeScript    = RGB(116, 198, 124);
}

inline int ScaleDpi(int px96, UINT dpi) noexcept {
    return MulDiv(px96, static_cast<int>(dpi > 0 ? dpi : 96u), 96);
}

struct ThemeMetrics {
    UINT dpi = 96;
    int menuH = 28;
    int toolbarH = 38;
    int statusH = 26;
    int headerH = 28;
    int tabH = 24;
    int splitterPx = 5;
    int padSm = 4;
    int padMd = 8;
    int padLg = 12;
    int rowH = 26;

    void Update(UINT newDpi) noexcept {
        dpi = newDpi > 0 ? newDpi : 96u;
        menuH = ScaleDpi(28, dpi);
        toolbarH = ScaleDpi(38, dpi);
        statusH = ScaleDpi(26, dpi);
        headerH = ScaleDpi(28, dpi);
        tabH = ScaleDpi(24, dpi);
        splitterPx = (std::max)(4, ScaleDpi(5, dpi));
        padSm = ScaleDpi(4, dpi);
        padMd = ScaleDpi(8, dpi);
        padLg = ScaleDpi(12, dpi);
        rowH = ScaleDpi(26, dpi);
    }

    int S(int px) const noexcept { return ScaleDpi(px, dpi); }
};

inline std::wstring ToWide(const std::string& value) {
    if (value.empty()) return {};
    const int len = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring result(static_cast<std::size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), len);
    return result;
}

inline std::string ToUtf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int len = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string result(static_cast<std::size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), len, nullptr, nullptr);
    return result;
}

struct ThemeResources {
    ThemeMetrics metrics{};
    int S(int px) const noexcept { return metrics.S(px); }

    HFONT fontTitle = nullptr;
    HFONT fontHeading = nullptr;
    HFONT fontUI = nullptr;
    HFONT fontUIBold = nullptr;
    HFONT fontSmall = nullptr;
    HFONT fontMono = nullptr;

    HBRUSH brCanvas = nullptr;
    HBRUSH brMenuBar = nullptr;
    HBRUSH brToolbar = nullptr;
    HBRUSH brPanel = nullptr;
    HBRUSH brHeaderActive = nullptr;
    HBRUSH brHeaderIdle = nullptr;
    HBRUSH brTabActive = nullptr;
    HBRUSH brTabInactive = nullptr;
    HBRUSH brSurface = nullptr;
    HBRUSH brInput = nullptr;
    HBRUSH brSelected = nullptr;
    HBRUSH brHover = nullptr;
    HBRUSH brAccent = nullptr;
    HBRUSH brAccentDim = nullptr;
    HBRUSH brDropZone = nullptr;

    HPEN penBorder = nullptr;
    HPEN penBorderHi = nullptr;
    HPEN penAccent = nullptr;
    HPEN penFocus = nullptr;

    void Initialize(UINT dpi = 96) {
        Shutdown();
        metrics.Update(dpi);
        auto s = [&](int px) { return ScaleDpi(px, metrics.dpi); };

        fontTitle = CreateFontW(s(26), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI");
        fontHeading = CreateFontW(s(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI");
        fontUI = CreateFontW(s(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI");
        fontUIBold = CreateFontW(s(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI");
        fontSmall = CreateFontW(s(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI");
        fontMono = CreateFontW(s(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FF_MODERN, L"Consolas");

        brCanvas = CreateSolidBrush(Colors::kCanvas);
        brMenuBar = CreateSolidBrush(Colors::kMenuBar);
        brToolbar = CreateSolidBrush(Colors::kToolbar);
        brPanel = CreateSolidBrush(Colors::kPanel);
        brHeaderActive = CreateSolidBrush(Colors::kHeaderActive);
        brHeaderIdle = CreateSolidBrush(Colors::kHeaderIdle);
        brTabActive = CreateSolidBrush(Colors::kTabActive);
        brTabInactive = CreateSolidBrush(Colors::kTabInactive);
        brSurface = CreateSolidBrush(Colors::kSurface);
        brInput = CreateSolidBrush(Colors::kInput);
        brSelected = CreateSolidBrush(Colors::kSelected);
        brHover = CreateSolidBrush(Colors::kHover);
        brAccent = CreateSolidBrush(Colors::kAccent);
        brAccentDim = CreateSolidBrush(Colors::kAccentDim);
        brDropZone = CreateSolidBrush(Colors::kDropZone);

        penBorder = CreatePen(PS_SOLID, 1, Colors::kBorder);
        penBorderHi = CreatePen(PS_SOLID, 1, Colors::kBorderHi);
        penAccent = CreatePen(PS_SOLID, 1, Colors::kAccent);
        penFocus = CreatePen(PS_SOLID, 2, Colors::kAccent);
    }

    void RebuildForDpi(UINT newDpi) {
        if (newDpi > 0 && newDpi != metrics.dpi) {
            Initialize(newDpi);
        }
    }

    void Shutdown() {
        auto delObj = [](auto*& handle) {
            if (handle) { DeleteObject(handle); handle = nullptr; }
        };
        delObj(fontTitle); delObj(fontHeading); delObj(fontUI);
        delObj(fontUIBold); delObj(fontSmall); delObj(fontMono);
        delObj(brCanvas); delObj(brMenuBar); delObj(brToolbar);
        delObj(brPanel); delObj(brHeaderActive); delObj(brHeaderIdle);
        delObj(brTabActive); delObj(brTabInactive);
        delObj(brSurface); delObj(brInput);
        delObj(brSelected); delObj(brHover); delObj(brAccent);
        delObj(brAccentDim); delObj(brDropZone);
        delObj(penBorder); delObj(penBorderHi); delObj(penAccent); delObj(penFocus);
    }
};

inline void FillRectColor(HDC dc, const RECT& r, COLORREF color) {
    HBRUSH b = CreateSolidBrush(color);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

inline void DrawOutline(HDC dc, const RECT& r, HPEN pen) {
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, r.left, r.top, r.right, r.bottom);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
}

inline void DrawPanelBox(HDC dc, const RECT& r, const ThemeResources& theme, bool raised = false, bool focused = false) {
    FillRect(dc, &r, raised ? theme.brSurface : theme.brPanel);
    DrawOutline(dc, r, focused ? theme.penAccent : theme.penBorder);
}

inline void DrawTextAligned(HDC dc, const RECT& r, const wchar_t* text, COLORREF color, HFONT font, UINT format = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS) {
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(dc, font);
    RECT copy = r;
    DrawTextW(dc, text, -1, &copy, format);
    SelectObject(dc, oldFont);
}

inline void DrawStyledButton(HDC dc, const RECT& r, const wchar_t* label, const ThemeResources& theme,
    bool active = false, bool hovered = false, bool disabled = false, COLORREF customActiveBg = 0) {
    if (disabled) {
        FillRect(dc, &r, theme.brPanel);
        DrawOutline(dc, r, theme.penBorder);
        DrawTextAligned(dc, r, label, Colors::kTextMuted, theme.fontSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }
    if (active) {
        if (customActiveBg != 0) FillRectColor(dc, r, customActiveBg);
        else FillRect(dc, &r, theme.brAccentDim);
        DrawOutline(dc, r, theme.penAccent);
        DrawTextAligned(dc, r, label, Colors::kText, theme.fontUIBold, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    } else {
        FillRect(dc, &r, hovered ? theme.brHover : theme.brSurface);
        DrawOutline(dc, r, hovered ? theme.penBorderHi : theme.penBorder);
        DrawTextAligned(dc, r, label, Colors::kText, theme.fontSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

inline void DrawColorSwatch(HDC dc, const RECT& r, float rVal, float gVal, float bVal, const ThemeResources& theme) {
    const BYTE cr = static_cast<BYTE>((rVal < 0.0f ? 0.0f : (rVal > 1.0f ? 1.0f : rVal)) * 255.0f);
    const BYTE cg = static_cast<BYTE>((gVal < 0.0f ? 0.0f : (gVal > 1.0f ? 1.0f : gVal)) * 255.0f);
    const BYTE cb = static_cast<BYTE>((bVal < 0.0f ? 0.0f : (bVal > 1.0f ? 1.0f : bVal)) * 255.0f);
    FillRectColor(dc, r, RGB(cr, cg, cb));
    DrawOutline(dc, r, theme.penBorderHi);
}

inline void DrawScrollbar(HDC dc, const RECT& track, int contentHeight, int viewHeight, int scrollY, const ThemeResources& theme) {
    if (contentHeight <= viewHeight || viewHeight <= 0) return;
    FillRect(dc, &track, theme.brInput);
    const int trackH = track.bottom - track.top;
    const int thumbH = (std::max)(22, static_cast<int>((static_cast<double>(viewHeight) / contentHeight) * trackH));
    const int maxScroll = contentHeight - viewHeight;
    const int maxThumbY = (std::max)(1, trackH - thumbH);
    const int thumbY = track.top + static_cast<int>((static_cast<double>(scrollY) / maxScroll) * maxThumbY);
    RECT thumb{track.left + 1, thumbY, track.right - 1, thumbY + thumbH};
    FillRect(dc, &thumb, theme.brHover);
}

inline void DrawDockDropOverlay(HDC dc, const RECT& zoneRect, const wchar_t* label, const ThemeResources& theme) {
    if (zoneRect.right <= zoneRect.left || zoneRect.bottom <= zoneRect.top) return;
    FillRect(dc, &zoneRect, theme.brDropZone);
    DrawOutline(dc, zoneRect, theme.penFocus);
    DrawTextAligned(dc, zoneRect, label, Colors::kText, theme.fontUIBold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

inline void DrawTooltipBox(HDC dc, POINT anchor, const wchar_t* text, int maxBoundsW, const ThemeResources& theme) {
    if (!text || !text[0]) return;
    RECT meas{0, 0, theme.S(340), 0};
    HGDIOBJ oldF = SelectObject(dc, theme.fontSmall);
    DrawTextW(dc, text, -1, &meas, DT_CALCRECT | DT_WORDBREAK);
    SelectObject(dc, oldF);
    const int pad = theme.S(6);
    int w = (meas.right - meas.left) + pad * 2;
    int h = (meas.bottom - meas.top) + pad * 2;
    int x = anchor.x + theme.S(12);
    int y = anchor.y + theme.S(18);
    if (x + w > maxBoundsW - 8) x = (std::max)(8, maxBoundsW - w - 8);
    RECT box{x, y, x + w, y + h};
    FillRect(dc, &box, theme.brMenuBar);
    DrawOutline(dc, box, theme.penBorderHi);
    RECT inner{box.left + pad, box.top + pad, box.right - pad, box.bottom - pad};
    DrawTextAligned(dc, inner, text, Colors::kText, theme.fontSmall, DT_LEFT | DT_WORDBREAK);
}

inline void DrawToastBanner(HDC dc, const RECT& box, const wchar_t* text, int severity, const ThemeResources& theme) {
    // severity: 0 = info/success, 1 = warning, 2 = error
    COLORREF stripeCol = severity == 2 ? Colors::kError : (severity == 1 ? Colors::kWarning : Colors::kAccent);
    FillRect(dc, &box, theme.brSurface);
    DrawOutline(dc, box, theme.penBorderHi);
    RECT stripe{box.left, box.top, box.left + 4, box.bottom};
    FillRectColor(dc, stripe, stripeCol);
    RECT textRect{box.left + 12, box.top + 4, box.right - 10, box.bottom - 4};
    DrawTextAligned(dc, textRect, text, severity == 2 ? Colors::kError : (severity == 1 ? Colors::kWarning : Colors::kText),
        theme.fontSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

inline bool PtIn(const RECT& r, int x, int y) noexcept {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}
inline bool PtIn(const RECT& r, POINT pt) noexcept {
    return PtIn(r, pt.x, pt.y);
}
}
