// SPDX-License-Identifier: MPL-2.0
// IOViewPro — single source for the UI accent colors (dark theme baseline).
// The behavior/UI pass moves the app to the system theme; these constants
// are the seam that pass will rework.
#pragma once

#include <QColor>

namespace ioview::palette {

inline const QColor kMutedText{"#848d97"}; ///< Secondary labels, inactive dots.
inline const QColor kOk{"#3fb950"};         ///< Connected / LED-on accent.
inline const QColor kOkText{"#062b12"};     ///< Foreground on kOk backgrounds.
inline const QColor kBorder{"#3a3a3a"};     ///< LED cell borders.
inline const QColor kLedOff{"#555555"};     ///< Controller LED idle.
inline const QColor kLedOn{"#2fbf71"};      ///< Controller LED lit.
inline const QColor kRx{"#1fae5f"};         ///< Monitor RX foreground.
inline const QColor kTx{"#2f8fe8"};         ///< Monitor TX foreground.
// Invalid-input field styling is a hard-coded fg/bg pair in MonitorViewFind
// (readable on both light and dark system themes), so no constant lives here.

} // namespace ioview::palette
