// SPDX-License-Identifier: MPL-2.0
// IOViewPro — USB device inventory (inspection only, no driver required).
#pragma once

#include <QObject>
#include <QString>
#include <QVector>

namespace ioview {

/// One USB device as reported by the OS (descriptors are NOT fetched — that
/// needs WinUSB/libusb and is intentionally out of the default build).
struct UsbDeviceInfo {
    QString description;  ///< Product string or device description.
    QString manufacturer; ///< Manufacturer string when known.
    QString hardwareId;   ///< Raw HardwareID (first entry).
    quint16 vid = 0;      ///< USB vendor ID (0 = unknown).
    quint16 pid = 0;      ///< USB product ID.
    QString serial;       ///< Serial number when embedded in the HardwareID.
    QString location;     ///< Hub/port path when the OS reports it.
};

/// Static OS inventory. Never opens handles; safe to call on every refresh.
class UsbInfoProvider {
public:
    static QVector<UsbDeviceInfo> enumerate();
};

} // namespace ioview
