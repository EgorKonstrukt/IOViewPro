// SPDX-License-Identifier: MPL-2.0
#include "app/Application.h"

#include <QFont>
#include <QIcon>
#include <QPalette>
#include <QStyleFactory>
#include <QStyleHints>

namespace ioview {

Application::Application(int &argc, char **argv)
    : QApplication(argc, argv)
{
    setOrganizationName(QStringLiteral("IOViewPro"));
    setApplicationName(QStringLiteral("IOViewPro"));
    setApplicationVersion(QStringLiteral(IOVIEW_VERSION));
    setApplicationDisplayName(QStringLiteral("IOViewPro"));
    setWindowIcon(QIcon(QStringLiteral(":/app/app-icon.svg")));
    // Fusion renders identically on Windows/Linux and honours our palette.
    setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QFont mono(QStringLiteral("Cascadia Mono"), 10);
    mono.setStyleHint(QFont::Monospace);
    setFont(mono);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(styleHints(), &QStyleHints::colorSchemeChanged, this, [](Qt::ColorScheme) { applyTheme(); });
#endif
}

void Application::applyTheme()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const bool dark = styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    const bool dark = true;
#endif
    QPalette pal;
    if (dark) {
        const QColor window(0x1e, 0x1e, 0x1e);
        const QColor base(0x14, 0x14, 0x14);
        const QColor text(0xe8, 0xe8, 0xe8);
        const QColor dimmed(0x7a, 0x7a, 0x7a);
        const QColor highlight(0x2f, 0x81, 0xf7);
        pal.setColor(QPalette::Window, window);
        pal.setColor(QPalette::WindowText, QColor(0xe0, 0xe0, 0xe0));
        pal.setColor(QPalette::Base, base);
        pal.setColor(QPalette::AlternateBase, QColor(0x28, 0x28, 0x28));
        pal.setColor(QPalette::ToolTipBase, QColor(0x2d, 0x2d, 0x2d));
        pal.setColor(QPalette::ToolTipText, text);
        pal.setColor(QPalette::Text, text);
        pal.setColor(QPalette::PlaceholderText, dimmed);
        pal.setColor(QPalette::Button, QColor(0x2d, 0x2d, 0x2d));
        pal.setColor(QPalette::ButtonText, QColor(0xe0, 0xe0, 0xe0));
        pal.setColor(QPalette::BrightText, QColor(0xff, 0x5c, 0x5c));
        pal.setColor(QPalette::Link, highlight);
        pal.setColor(QPalette::Highlight, highlight);
        pal.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));
        // 3D frame roles: without them Fusion draws light bevels on dark widgets.
        pal.setColor(QPalette::Light, QColor(0x3a, 0x3a, 0x3a));
        pal.setColor(QPalette::Midlight, QColor(0x30, 0x30, 0x30));
        pal.setColor(QPalette::Mid, QColor(0x26, 0x26, 0x26));
        pal.setColor(QPalette::Dark, QColor(0x12, 0x12, 0x12));
        pal.setColor(QPalette::Shadow, QColor(0x08, 0x08, 0x08));
        // Disabled group: readable-dim, not white-on-white.
        pal.setColor(QPalette::Disabled, QPalette::Text, dimmed);
        pal.setColor(QPalette::Disabled, QPalette::WindowText, dimmed);
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, dimmed);
        pal.setColor(QPalette::Disabled, QPalette::Base, QColor(0x18, 0x18, 0x18));
        pal.setColor(QPalette::Disabled, QPalette::Highlight, QColor(0x2a, 0x2a, 0x2a));
    } else {
        pal = QPalette(); // system light defaults
    }
    qApp->setPalette(pal);
}

} // namespace ioview
