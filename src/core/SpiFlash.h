// SPDX-License-Identifier: MPL-2.0
// IOViewPro — SPI flash programmer over an FTDI MPSSE byte pipe.
//
// The transport must already speak MPSSE (FT2232H/FT232H in MPSSE mode,
// typically via libusb bulk endpoints). This client emits MPSSE commands
// (clock divisor, pin direction/value, posedge transfers) and the standard
// SPI NOR flash command set (JEDEC ID, read, page program, sector erase).
#pragma once

#include "core/EspTransport.h"

#include <QByteArray>
#include <QString>

#include <functional>

namespace ioview {

class SpiFlashProgrammer {
public:
    explicit SpiFlashProgrammer(EspTransport &transport) : m_transport(transport) {}

    /// MPSSE sync check (0xAA echo), clock divisor and idle pins (CS high).
    bool init(int clockHz = 1000000, QString *error = nullptr);
    /// JEDEC ID (manufacturer, memory type, capacity) — 3 bytes.
    bool readJedecId(QByteArray *id, QString *error = nullptr);
    /// Read `length` bytes starting at `offset`.
    bool readFlash(quint32 offset, int length, QByteArray *data,
                   const std::function<void(int)> &progress = {}, QString *error = nullptr);
    /// Erase+write `image` at `offset` (4 KiB sectors, 256-byte pages).
    bool writeImage(quint32 offset, const QByteArray &image,
                    const std::function<void(int)> &progress = {}, QString *error = nullptr);

private:
    bool writeRaw(const QByteArray &data, QString *error);
    bool readExact(int count, QByteArray *out, QString *error);
    bool setPins(quint8 value, QString *error); // data-bits value, direction 0x0D fixed
    bool csLow(QString *error);
    bool csHigh(QString *error);
    bool writeBytes(const QByteArray &data, QString *error);
    bool readBytes(int count, QByteArray *out, QString *error);
    QByteArray transfer(const QByteArray &commandPhase, int readLength, bool *ok, QString *error);
    bool commandOnly(const QByteArray &phase, QString *error);
    bool writeEnable(QString *error);
    bool waitReady(QString *error, int timeoutMs = 5000);
    bool sectorErase(quint32 address, QString *error);
    void appendAddress(QByteArray &out, quint32 address) const;

    EspTransport &m_transport;
    static constexpr quint8 kCsBit = 0x08; // ADBUS3
};

} // namespace ioview
