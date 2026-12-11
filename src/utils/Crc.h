// SPDX-License-Identifier: MPL-2.0
// IOViewPro — CRC / checksum toolbox (firmware framing verification).
#pragma once

#include <QByteArray>
#include <cstdint>

namespace ioview {

/// Standard CRCs used in MCU protocols (Modbus, XMODEM/CCITT, PKZIP/zlib).
class Crc {
public:
    static quint8 crc8(const QByteArray &data, quint8 poly = 0x07, quint8 init = 0x00);
    static quint16 crc16Modbus(const QByteArray &data);   ///< poly 0xA001, init 0xFFFF.
    static quint16 crc16Ccitt(const QByteArray &data);    ///< poly 0x1021, init 0xFFFF.
    static quint32 crc32(const QByteArray &data);         ///< IEEE 802.3, init 0xFFFFFFFF.

    /// Simple 8-bit sum (mod 256) and 16-bit sum for quick sanity checks.
    static quint8 checksum8(const QByteArray &data);
    static quint16 checksum16(const QByteArray &data);
};

} // namespace ioview
