#ifndef THEME_H
#define THEME_H

#include <QString>

class QWidget;

// 主题管理：深色 "studio" 与浅色 "light" 两套 QSS + 调色板，可在运行时切换。
namespace Theme
{
// name: "dark" / "light"（其他值回退到 dark）
QString normalize(const QString &name);
QString current();
void apply(const QString &name);
// 将当前主题的原生标题栏配色应用到指定顶层窗口（Windows 原生 DWM 标题栏；其他平台无操作）
void applyTitleBar(QWidget *window);
}

#endif // THEME_H
