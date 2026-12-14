// SPDX-License-Identifier: MPL-2.0
// IOViewPro — sysfs single-line file reader (Linux USB/serial lookups).
#pragma once

#include <QFile>
#include <QString>

namespace ioview {

/// First line of a sysfs attribute, trimmed; empty when unreadable.
/// Used only by the Linux enumeration paths.
inline QString readSysfsLine(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(f.readLine()).trimmed();
}

} // namespace ioview
