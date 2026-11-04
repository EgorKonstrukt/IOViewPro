// SPDX-License-Identifier: MIT
#include "app/Application.h"

#include <QFont>
#include <QPalette>
#include <QStyleFactory>

namespace ioview {

Application::Application(int &argc, char **argv)
    : QApplication(argc, argv)
{
    setOrganizationName(QStringLiteral("IOViewPro"));
    setApplicationName(QStringLiteral("IOViewPro"));
    setApplicationVersion(QStringLiteral(IOVIEW_VERSION));
    setApplicationDisplayName(QStringLiteral("IOViewPro"));
    // Fusion renders identically on Windows/Linux and honours our palette.
    setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QFont mono(QStringLiteral("Cascadia Mono"), 10);
    mono.setStyleHint(QFont::Monospace);
    setFont(mono);
}

void Application::applyTheme(bool dark)
{
    QPalette pal;
    if (dark) {
        pal.setColor(QPalette::Window, QColor(0x1e, 0x1e, 0x1e));
        pal.setColor(QPalette::WindowText, QColor(0xe0, 0xe0, 0xe0));
        pal.setColor(QPalette::Base, QColor(0x14, 0x14, 0x14));
        pal.setColor(QPalette::AlternateBase, QColor(0x28, 0x28, 0x28));
        pal.setColor(QPalette::Text, QColor(0xe8, 0xe8, 0xe8));
        pal.setColor(QPalette::Button, QColor(0x2d, 0x2d, 0x2d));
        pal.setColor(QPalette::ButtonText, QColor(0xe0, 0xe0, 0xe0));
        pal.setColor(QPalette::Highlight, QColor(0x2f, 0x81, 0xf7));
        pal.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));
    } else {
        pal = QPalette(); // system light defaults
    }
    qApp->setPalette(pal);
}

} // namespace ioview
