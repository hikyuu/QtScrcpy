#include <QDebug>
#include <Windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi")

#include "winutils.h"

enum : DWORD
{
    DwmwaUseImmersiveDarkMode = 20,
    DwmwaUseImmersiveDarkModeBefore20h1 = 19,
    DwmwaBorderColor = 34,
    DwmwaCaptionColor = 35,
    DwmwaTextColor = 36
};

namespace {
COLORREF toColorRef(const QColor &color)
{
    return RGB(color.red(), color.green(), color.blue());
}
}

WinUtils::WinUtils(){};

WinUtils::~WinUtils(){};

// Set dark border to window
// Reference: qt/qtbase.git/tree/src/plugins/platforms/windows/qwindowswindow.cpp
bool WinUtils::setDarkBorderToWindow(const HWND &hwnd, const bool &d)
{
    const BOOL darkBorder = d ? TRUE : FALSE;
    const bool ok = SUCCEEDED(DwmSetWindowAttribute(hwnd, DwmwaUseImmersiveDarkMode, &darkBorder, sizeof(darkBorder)))
                    || SUCCEEDED(DwmSetWindowAttribute(hwnd, DwmwaUseImmersiveDarkModeBefore20h1, &darkBorder, sizeof(darkBorder)));
    if (!ok)
        qWarning("%s: Unable to set dark window border.", __FUNCTION__);
    return ok;
}

bool WinUtils::setTitleBarTheme(const HWND &hwnd, bool dark, const QColor &caption, const QColor &text,
                                const QColor &border)
{
    if (!hwnd) {
        return false;
    }
    const BOOL darkMode = dark ? TRUE : FALSE;
    bool ok = SUCCEEDED(DwmSetWindowAttribute(hwnd, DwmwaUseImmersiveDarkMode, &darkMode, sizeof(darkMode)));
    if (!ok) {
        ok = SUCCEEDED(DwmSetWindowAttribute(hwnd, DwmwaUseImmersiveDarkModeBefore20h1, &darkMode, sizeof(darkMode)));
    }
    // Windows 11 起支持自定义标题栏颜色；旧系统调用失败时自动退回系统标题栏配色
    if (caption.isValid()) {
        const COLORREF color = toColorRef(caption);
        ok = SUCCEEDED(DwmSetWindowAttribute(hwnd, DwmwaCaptionColor, &color, sizeof(color))) || ok;
    }
    if (text.isValid()) {
        const COLORREF color = toColorRef(text);
        ok = SUCCEEDED(DwmSetWindowAttribute(hwnd, DwmwaTextColor, &color, sizeof(color))) || ok;
    }
    if (border.isValid()) {
        const COLORREF color = toColorRef(border);
        ok = SUCCEEDED(DwmSetWindowAttribute(hwnd, DwmwaBorderColor, &color, sizeof(color))) || ok;
    }
    // 通知 DWM 重绘非客户区（标题栏）
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    return ok;
}
