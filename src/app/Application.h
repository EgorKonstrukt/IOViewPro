// SPDX-License-Identifier: MIT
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
    static void applyTheme(bool dark);
};

} // namespace ioview
