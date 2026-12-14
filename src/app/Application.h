// SPDX-License-Identifier: MPL-2.0
// IOViewPro — application bootstrap (metadata, style, fonts).
#pragma once

#include <QApplication>

namespace ioview {

/// QApplication with IOViewPro defaults: org/app names (drive QSettings),
/// Fusion style for a consistent dark-friendly base, monospace-friendly font.
class Application : public QApplication {
    Q_OBJECT
public:
    Application(int &argc, char **argv);
    /// Apply the palette matching the OS color scheme (dark palette on dark
    /// systems, system defaults otherwise). Re-applied automatically when
    /// the OS scheme changes. Requires Qt 6.5+ for live following; older Qt
    /// keeps the dark palette.
    static void applyTheme();
};

} // namespace ioview
