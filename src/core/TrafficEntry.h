// SPDX-License-Identifier: MPL-2.0
// IOViewPro — single captured traffic entry (plain value, copyable).
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>

namespace ioview {

/// Direction of a captured chunk relative to the host.
enum class Direction { Rx, Tx };

/// One contiguous chunk as delivered by a port backend.
///
/// Backends emit arbitrarily-sized chunks (whatever a single ReadFile /
/// readyRead produced); framing into lines happens in the view layer so no
/// bytes are lost or reordered here.
struct TrafficEntry {
    QDateTime timestamp = QDateTime::currentDateTime(); ///< Capture time (GUI clock).
    Direction direction = Direction::Rx;                ///< Rx = device -> host.
    QByteArray payload;                                 ///< Raw bytes, never modified.
    QString source;                                     ///< Port/client label, e.g. "COM3" or "TCP 192.168.1.50:3333".

    bool isRx() const { return direction == Direction::Rx; }
};

} // namespace ioview
