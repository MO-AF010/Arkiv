#pragma once
#include <wx/wx.h>
#include <wx/config.h>
#ifdef _WIN32
#include <dwmapi.h>
#endif
namespace arkiv {
struct ThemePalette {
    wxColour bgDark, inputDark, topBlue, btnBlue, btnGray, textWhite, textMuted, inputText;
    static ThemePalette Create(bool isDark) {
        ThemePalette p;
        p.bgDark    = isDark ? wxColour(45, 49, 56)    : wxColour(231, 237, 246);
        p.inputDark = isDark ? wxColour(30, 33, 38)    : wxColour(255, 255, 255);
        p.topBlue   = wxColour(16, 82, 190);
        p.btnBlue   = wxColour(24, 105, 230);
        p.btnGray   = isDark ? wxColour(68, 73, 82)    : wxColour(216, 224, 236);
        p.textWhite = isDark ? wxColour(255, 255, 255) : wxColour(22, 28, 38);
        p.textMuted = isDark ? wxColour(195, 200, 208) : wxColour(82, 90, 100);
        p.inputText = isDark ? wxColour(255, 255, 255) : wxColour(22, 28, 38);
        return p;
    }
};
inline void ApplyWindowTheme(wxWindow* win, const wxColour& bgCol, bool isDark, const wxIcon& icon = wxNullIcon) {
    if (!win) return;
    win->SetBackgroundColour(bgCol);
    if (icon.IsOk() && win->IsTopLevel()) static_cast<wxTopLevelWindow*>(win)->SetIcon(icon);



#ifdef _WIN32
    if (HWND hwnd = (HWND)win->GetHWND()) {
        BOOL useDark = isDark ? TRUE : FALSE;
        DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark));
        DwmSetWindowAttribute(hwnd, 19, &useDark, sizeof(useDark));
        COLORREF capCol = RGB(bgCol.Red(), bgCol.Green(), bgCol.Blue());
        DwmSetWindowAttribute(hwnd, 35, &capCol, sizeof(capCol));







        DWORD cornerPref = 2;
        DwmSetWindowAttribute(hwnd, 33, &cornerPref, sizeof(cornerPref));
    }
#else
    (void)isDark;
#endif
}
}
