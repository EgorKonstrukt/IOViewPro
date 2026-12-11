// SPDX-License-Identifier: MPL-2.0
// IOViewPro — timestamp formatting helpers (header-only, no locale surprises).
#pragma once

#include <QDateTime>
#include <QString>

namespace ioview {

/// Format as HH:mm:ss.zzz (stable width, 24h, local time).
inline QString formatTime(const QDateTime &dt)
{
    return dt.toString(QStringLiteral("HH:mm:ss.zzz"));
}

/// Format as yyyy-MM-dd HH:mm:ss.zzz (for log files and export).
inline QString formatDateTime(const QDateTime &dt)
{
    return dt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
}

} // namespace ioview
