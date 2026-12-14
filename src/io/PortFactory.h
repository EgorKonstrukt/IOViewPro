// SPDX-License-Identifier: MPL-2.0
// IOViewPro — one-line factory: ConnectionPanel asks for a backend, gets one.
#pragma once

#include "core/PortSettings.h"
#include "io/AbstractPort.h"

namespace ioview {

/// Creates transport backends from settings value types.
/// The caller (Session) takes ownership via the QObject parent.
class PortFactory {
public:
    static AbstractPort *createSerial(const SerialSettings &s, QObject *parent = nullptr);
    static AbstractPort *createTcpClient(const TcpClientSettings &s, QObject *parent = nullptr);
    static AbstractPort *createTcpServer(const TcpServerSettings &s, QObject *parent = nullptr);
    static AbstractPort *createUdp(const UdpSettings &s, QObject *parent = nullptr);
    /// Raw USB (libusb). Returns nullptr when built without libusb support.
    static AbstractPort *createUsb(const UsbSettings &s, QObject *parent = nullptr);
};

} // namespace ioview
