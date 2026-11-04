// SPDX-License-Identifier: MIT
// IOViewPro — OS serial-port inventory (COM + USB-UART descriptions).
#pragma once

#include "io/SerialPortBackend.h" // for SerialPortInfo

#include <QVector>

namespace ioview {

/// Enumerates locally present serial ports without opening them.
///
/// Windows implementation reads HARDWARE\DEVICEMAP\SERIALCOMM and enriches
/// entries with SetupAPI friendly names (USB VID/PID when the device exposes
/// them). POSIX scans /dev. Never throws; empty list means "none found".
class SerialEnumerator {
public:
    static QVector<SerialPortInfo> availablePorts();
};

} // namespace ioview
