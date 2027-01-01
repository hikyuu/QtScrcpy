#include "theme.h"

#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFile>
#include <QPalette>
#include <QWidget>

#ifdef Q_OS_WIN32
#include "../util/winutils.h"
#endif

namespace {
QString g_current = QStringLiteral("dark");

#ifdef Q_OS_WIN32
// 顶层窗口显示或重建句柄时，自动套用当前主题的原生标题栏配色
class ThemeWindowFilter : public QObject
{
public:
    explicit ThemeWindowFilter(QObject *parent) : QObject(parent) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show || event->type() == QEvent::WinIdChange) {
            if (QWidget *w = qobject_cast<QWidget *>(watched)) {
                if (w->isWindow()) {
                    Theme::applyTitleBar(w);
                }
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

void installWindowFilter()
{
    static bool installed = false;
    if (!installed) {
        installed = true;
        qApp->installEventFilter(new ThemeWindowFilter(qApp));
    }
}
#endif

void applyDarkPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#0B1317"));
    palette.setColor(QPalette::WindowText, QColor("#EBE4D3"));
    palette.setColor(QPalette::Base, QColor("#0A1115"));
    palette.setColor(QPalette::AlternateBase, QColor("#121C22"));
    palette.setColor(QPalette::ToolTipBase, QColor("#18262E"));
    palette.setColor(QPalette::ToolTipText, QColor("#EBE4D3"));
    palette.setColor(QPalette::Text, QColor("#EBE4D3"));
    palette.setColor(QPalette::Button, QColor("#17252D"));
    palette.setColor(QPalette::ButtonText, QColor("#EBE4D3"));
    palette.setColor(QPalette::BrightText, QColor("#FFFFFF"));
    palette.setColor(QPalette::Highlight, QColor("#E4A951"));
    palette.setColor(QPalette::HighlightedText, QColor("#1B1407"));
    palette.setColor(QPalette::PlaceholderText, QColor("#5E6F75"));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor("#5E6F75"));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#5E6F75"));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#5E6F75"));
    qApp->setPalette(palette);
}

void applyLightPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#F1EEE4"));
    palette.setColor(QPalette::WindowText, QColor("#1D2A2A"));
    palette.setColor(QPalette::Base, QColor("#FFFFFF"));
    palette.setColor(QPalette::AlternateBase, QColor("#F7F4EA"));
    palette.setColor(QPalette::ToolTipBase, QColor("#FCFBF6"));
    palette.setColor(QPalette::ToolTipText, QColor("#1D2A2A"));
    palette.setColor(QPalette::Text, QColor("#1D2A2A"));
    palette.setColor(QPalette::Button, QColor("#F3EFE3"));
    palette.setColor(QPalette::ButtonText, QColor("#1D2A2A"));
    palette.setColor(QPalette::BrightText, QColor("#B0463C"));
    palette.setColor(QPalette::Highlight, QColor("#D79A3F"));
    palette.setColor(QPalette::HighlightedText, QColor("#1B1407"));
    palette.setColor(QPalette::PlaceholderText, QColor("#7A8885"));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor("#A0A8A4"));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#A0A8A4"));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#A0A8A4"));
    qApp->setPalette(palette);
}
}

QString Theme::normalize(const QString &name)
{
    return name.trimmed().compare(QLatin1String("light"), Qt::CaseInsensitive) == 0 ? QStringLiteral("light")
                                                                                   : QStringLiteral("dark");
}

QString Theme::current()
{
    return g_current;
}

void Theme::applyTitleBar(QWidget *window)
{
#ifdef Q_OS_WIN32
    if (!window || !window->isWindow()) {
        return;
    }
    const Qt::WindowFlags flags = window->windowFlags();
    if (flags & Qt::FramelessWindowHint) {
        return;
    }
    const Qt::WindowType type = window->windowType();
    if (type == Qt::ToolTip || type == Qt::Popup || type == Qt::SplashScreen) {
        return;
    }
    if (!window->windowHandle()) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    if (g_current == QLatin1String("light")) {
        WinUtils::setTitleBarTheme(hwnd, false, QColor("#E8E4D7"), QColor("#1D2A2A"), QColor("#D3CCB9"));
    } else {
        WinUtils::setTitleBarTheme(hwnd, true, QColor("#0E181D"), QColor("#EBE4D3"), QColor("#1C2B33"));
    }
#else
    Q_UNUSED(window)
#endif
}

void Theme::apply(const QString &name)
{
    g_current = normalize(name);
    const bool light = (g_current == QLatin1String("light"));
    if (light) {
        applyLightPalette();
    } else {
        applyDarkPalette();
    }

    const QString qssPath = light ? QStringLiteral(":/qss/studio-light.css") : QStringLiteral(":/qss/studio.css");
    QFile file(qssPath);
    if (file.open(QFile::ReadOnly)) {
        qApp->setStyleSheet(QString::fromUtf8(file.readAll()));
        file.close();
    }

#ifdef Q_OS_WIN32
    installWindowFilter();
    // 运行时切换：同步所有已显示顶层窗口的原生标题栏
    const QWidgetList widgets = QApplication::topLevelWidgets();
    for (QWidget *w : widgets) {
        if (w && w->isVisible()) {
            applyTitleBar(w);
        }
    }
#endif
}
