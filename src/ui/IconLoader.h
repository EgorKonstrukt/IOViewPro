// SPDX-License-Identifier: MPL-2.0
// IOViewPro — icon access: qlementine SVG bundle with QStyle fallback.
//
// Logical names (not file names) keep call sites stable while the artwork can
// be refreshed from upstream at any time via tools/fetch-icons.*.
#pragma once

#include <QIcon>
#include <QString>

class QToolBar;

namespace ioview {

/// Central icon resolver.
///
/// Lookup order: Qt resource ":/icons/<name>.svg" (vendored qlementine set)
/// → QStyle standard pixmap for generic actions → null icon (never crashes).
/// See assets/icons/README.md for provenance and the refresh procedure.
class IconLoader {
public:
    /// Logical icon, e.g. "connect", "disconnect", "clear", "save".
    static QIcon icon(const QString &name);

    /// Convenience: assign toolbar button icon + accessible text in one call.
    static void apply(QToolBar *bar, const QString &actionName) = delete; // reserved for future use
};

} // namespace ioview
