// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ESP8266/ESP32 ROM loader client (SLIP + loader commands).
//
// Speaks the bootloader protocol esptool uses: sync, register reads and
// image flashing over 115200-baud serial. Reset sequencing (DTR/RTS pulses)
// and baud switching stay with the caller — this client only moves bytes.
#pragma once

#include "core/EspTransport.h"

#include <QByteArray>
#include <QString>

#include <functional>

namespace ioview {

class EspLoader {
public:
    explicit EspLoader(EspTransport &transport) : m_transport(transport) {}

    /// SYNC handshake; retries until the ROM answers or attempts run out.
    bool sync(QString *error = nullptr, int attempts = 8);
    /// Read one ROM register (chip id, flash id helpers build on this).
    bool readReg(quint32 address, quint32 *value, QString *error = nullptr);
    /// Erase+write `image` at `offset`, then reboot into the flashed image.
    /// progress (0..100) is reported per block when given.
    bool flashWrite(quint32 offset, const QByteArray &image,
                    const std::function<void(int)> &progress = {}, QString *error = nullptr);
    /// Ask the ROM to switch baud rate. The caller must switch the physical
    /// line to `baud` right after this succeeds (the ROM acks at the old rate).
    bool changeBaudrate(int baud, QString *error = nullptr);

private:
    struct Response {
        quint8 command = 0;
        quint32 value = 0;
        QByteArray data;
    };
    bool sendCommand(quint8 command, const QByteArray &payload, quint32 value, Response *response,
                     int timeoutMs, QString *error);
    bool readResponse(Response *response, int timeoutMs, QString *error);

    EspTransport &m_transport;
    QByteArray m_rxBuffer; ///< Leftover bytes between frames.
};

/// SLIP-encode one frame (0xC0 delimiters, 0xDB escapes). Exposed for tests.
QByteArray slipEncodeFrame(const QByteArray &payload);
/// Extract the next complete SLIP frame from `buffer` (consuming through the
/// closing delimiter). Returns false when no complete frame is present yet.
bool slipExtractFrame(QByteArray &buffer, QByteArray *frame);

} // namespace ioview
