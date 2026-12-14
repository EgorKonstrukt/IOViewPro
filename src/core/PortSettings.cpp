// SPDX-License-Identifier: MPL-2.0
// IOViewPro — PortSettings (de)serialisation for QSettings persistence.
#include "core/PortSettings.h"

namespace ioview {

QVariantMap SerialSettings::toMap() const
{
    return {
        {QStringLiteral("portName"), portName},
        {QStringLiteral("baudRate"), baudRate},
        {QStringLiteral("dataBits"), dataBits},
        {QStringLiteral("parity"), parity},
        {QStringLiteral("stopBits"), stopBits},
        {QStringLiteral("flowControl"), flowControl},
        {QStringLiteral("dtr"), dtr},
        {QStringLiteral("rts"), rts},
    };
}

SerialSettings SerialSettings::fromMap(const QVariantMap &m)
{
    SerialSettings s;
    s.portName = m.value(QStringLiteral("portName")).toString();
    // Clamp all fields to valid ranges to prevent invalid combos reaching the backend
    s.baudRate = qBound(110, m.value(QStringLiteral("baudRate"), 115200).toInt(), 4000000);
    s.dataBits = qBound(5, m.value(QStringLiteral("dataBits"), 8).toInt(), 8);
    s.parity = qBound(0, m.value(QStringLiteral("parity"), 0).toInt(), 4);
    s.stopBits = (m.value(QStringLiteral("stopBits"), 1).toInt() == 2) ? 2 : 1; // legacy 3 (1.5) meant 1 on the wire
    s.flowControl = qBound(0, m.value(QStringLiteral("flowControl"), 0).toInt(), 2);
    s.dtr = m.value(QStringLiteral("dtr"), true).toBool();
    s.rts = m.value(QStringLiteral("rts"), false).toBool();
    return s;
}

TcpClientSettings TcpClientSettings::fromMap(const QVariantMap &m)
{
    TcpClientSettings s;
    s.host = m.value(QStringLiteral("host"), s.host).toString();
    // Bound before narrowing: qBound on an already-cast quint16 would let
    // truncation happen first (70000 -> 4464) and the clamp would be a no-op.
    s.port = static_cast<quint16>(qBound<quint32>(1, m.value(QStringLiteral("port"), s.port).toUInt(), 65535));
    // Clamp timeoutMs to non-negative
    s.timeoutMs = qMax(0, m.value(QStringLiteral("timeoutMs"), 3000).toInt());
    return s;
}

TcpServerSettings TcpServerSettings::fromMap(const QVariantMap &m)
{
    TcpServerSettings s;
    // Bound before narrowing (see TcpClientSettings::fromMap).
    s.listenPort = static_cast<quint16>(qBound<quint32>(1, m.value(QStringLiteral("listenPort"), s.listenPort).toUInt(), 65535));
    s.maxClients = qMax(1, m.value(QStringLiteral("maxClients"), 8).toInt());
    return s;
}

UdpSettings UdpSettings::fromMap(const QVariantMap &m)
{
    UdpSettings s;
    // Bound before narrowing (see TcpClientSettings::fromMap).
    s.localPort = static_cast<quint16>(qBound<quint32>(1, m.value(QStringLiteral("localPort"), s.localPort).toUInt(), 65535));
    s.remoteHost = m.value(QStringLiteral("remoteHost"), s.remoteHost).toString();
    s.remotePort = static_cast<quint16>(qBound<quint32>(1, m.value(QStringLiteral("remotePort"), s.remotePort).toUInt(), 65535));
    return s;
}

UsbSettings UsbSettings::fromMap(const QVariantMap &m)
{
    UsbSettings s;
    // Bound before narrowing, same rule as the network settings above.
    s.vid = static_cast<quint16>(qBound<quint32>(0, m.value(QStringLiteral("vid"), s.vid).toUInt(), 65535));
    s.pid = static_cast<quint16>(qBound<quint32>(0, m.value(QStringLiteral("pid"), s.pid).toUInt(), 65535));
    s.serial = m.value(QStringLiteral("serial"), s.serial).toString();
    s.interfaceNumber = qBound(-1, m.value(QStringLiteral("interfaceNumber"), s.interfaceNumber).toInt(), 255);
    const int tt = m.value(QStringLiteral("transferType"), s.transferType).toInt();
    s.transferType = (tt == 3) ? 3 : 2; // bulk unless interrupt explicitly chosen
    s.inEndpoint = static_cast<quint8>(qBound(0, m.value(QStringLiteral("inEndpoint"), (int)s.inEndpoint).toInt(), 255));
    s.outEndpoint = static_cast<quint8>(qBound(0, m.value(QStringLiteral("outEndpoint"), (int)s.outEndpoint).toInt(), 255));
    return s;
}

QVector<SerialPreset> serialPresets()
{
    // Ordered by daily usefulness for firmware work. DTR defaults to ON:
    // devkit auto-reset circuits idle with DTR asserted.
    return {
        {QStringLiteral("ESP32 / ESP8266 (UART bridge)"), 115200, 8, 0, 1, 0, true},
        {QStringLiteral("ESP32 native USB (S2/S3/C3)"), 115200, 8, 0, 1, 0, true},
        {QStringLiteral("ESP32 high-speed log (921600)"), 921600, 8, 0, 1, 0, true},
        {QStringLiteral("Arduino Uno / Nano"), 9600, 8, 0, 1, 0, true},
        {QStringLiteral("Arduino (115200 + modern cores)"), 115200, 8, 0, 1, 0, true},
        {QStringLiteral("STM32 Virtual COM"), 115200, 8, 0, 1, 0, true},
        {QStringLiteral("nRF52 (HWFC)"), 115200, 8, 0, 1, 1, true},
        {QStringLiteral("Generic 8-N-1"), 115200, 8, 0, 1, 0, true},
        {QStringLiteral("Modbus RTU (9600 8E1)"), 9600, 8, 2, 1, 0, true, false},
        {QStringLiteral("GPS / NMEA (4800 8N1)"), 4800, 8, 0, 1, 0, true, false},
    };
}

} // namespace ioview
