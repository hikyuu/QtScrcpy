#ifndef WINUTILS_H
#define WINUTILS_H

#include <QApplication>
#include <QColor>
#include <Windows.h>

class WinUtils
{
public:
    WinUtils();
    ~WinUtils();

    static bool setDarkBorderToWindow(const HWND &hwnd, const bool &d);
    // 按主题设置原生标题栏：明暗模式 + Windows 11 自定义标题栏/文字/边框颜色
    static bool setTitleBarTheme(const HWND &hwnd, bool dark, const QColor &caption, const QColor &text,
                                 const QColor &border);
};

#endif // WINUTILS_H
