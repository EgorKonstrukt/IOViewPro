// SPDX-License-Identifier: MPL-2.0
#include "utils/Crc.h"

namespace ioview {

quint8 Crc::crc8(const QByteArray &data, quint8 poly, quint8 init)
{
    quint8 crc = init;
    for (char ch : data) {
        crc ^= static_cast<quint8>(ch);
        for (int i = 0; i < 8; ++i)
            crc = (crc & 0x80) ? static_cast<quint8>((crc << 1) ^ poly) : static_cast<quint8>(crc << 1);
    }
    return crc;
}

quint16 Crc::crc16Modbus(const QByteArray &data)
{
    quint16 crc = 0xFFFF;
    for (char ch : data) {
        crc ^= static_cast<quint8>(ch);
        for (int i = 0; i < 8; ++i)
            crc = (crc & 1) ? static_cast<quint16>((crc >> 1) ^ 0xA001) : static_cast<quint16>(crc >> 1);
    }
    return crc;
}

quint16 Crc::crc16Ccitt(const QByteArray &data)
{
    quint16 crc = 0xFFFF;
    for (char ch : data) {
        crc ^= static_cast<quint16>(static_cast<quint8>(ch)) << 8;
        for (int i = 0; i < 8; ++i)
            crc = (crc & 0x8000) ? static_cast<quint16>((crc << 1) ^ 0x1021) : static_cast<quint16>(crc << 1);
    }
    return crc;
}

quint32 Crc::crc32(const QByteArray &data)
{
    quint32 crc = 0xFFFFFFFF;
    for (char ch : data) {
        crc ^= static_cast<quint8>(ch);
        for (int i = 0; i < 8; ++i)
            crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);
    }
    return crc ^ 0xFFFFFFFF;
}

quint8 Crc::checksum8(const QByteArray &data)
{
    quint16 sum = 0;
    for (char ch : data)
        sum += static_cast<quint8>(ch);
    return static_cast<quint8>(sum & 0xFF);
}

quint16 Crc::checksum16(const QByteArray &data)
{
    quint32 sum = 0;
    for (char ch : data)
        sum += static_cast<quint8>(ch);
    return static_cast<quint16>(sum & 0xFFFF);
}

} // namespace ioview
