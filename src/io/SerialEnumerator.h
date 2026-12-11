// SPDX-License-Identifier: MPL-2.0
// IOViewPro — OS serial-port inventory (COM + USB-UART descriptions).
#pragma once

#include "io/SerialPortBackend.h" // for SerialPortInfo

#include <QVector>

namespace ioview {

/// Enumerates locally present serial ports without opening them.
///
/// Windows implementation reads HARDWARE\DEVICEMAP\SERIALCOMM and enriches
/// entries with SetupAPI friendly names + USB VID/PID. POSIX scans /dev.
/// Never throws; empty list means "none found".
class SerialEnumerator {
public:
    static QVector<SerialPortInfo> availablePorts();

    /// Human label for a known USB-UART bridge / MCU USB function, e.g.
    /// "CH340", "Espressif USB-JTAG/Serial". Empty when unrecognised.
    /// Pure function — unit-tested, no OS calls.
    static QString chipLabelFor(quint16 vid, quint16 pid);
};

} // namespace ioview
