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
    s.stopBits = qBound(1, m.value(QStringLiteral("stopBits"), 1).toInt(), 3);
    s.flowControl = qBound(0, m.value(QStringLiteral("flowControl"), 0).toInt(), 2);
    s.dtr = m.value(QStringLiteral("dtr"), true).toBool();
    s.rts = m.value(QStringLiteral("rts"), false).toBool();
    return s;
}

QVariantMap TcpClientSettings::toMap() const
{
    return {
        {QStringLiteral("host"), host},
        {QStringLiteral("port"), port},
        {QStringLiteral("timeoutMs"), timeoutMs},
    };
}

TcpClientSettings TcpClientSettings::fromMap(const QVariantMap &m)
{
    TcpClientSettings s;
    s.host = m.value(QStringLiteral("host"), QStringLiteral("192.168.4.1")).toString();
    // Clamp port to valid range before cast to prevent silent truncation
    const quint16 rawPort = qBound<quint16>(1, static_cast<quint16>(m.value(QStringLiteral("port"), 3333).toUInt()), 65535);
    s.port = rawPort;
    // Clamp timeoutMs to non-negative
    s.timeoutMs = qMax(0, m.value(QStringLiteral("timeoutMs"), 3000).toInt());
    return s;
}

QVariantMap TcpServerSettings::toMap() const
{
    return {
        {QStringLiteral("listenPort"), listenPort},
        {QStringLiteral("maxClients"), maxClients},
    };
}

TcpServerSettings TcpServerSettings::fromMap(const QVariantMap &m)
{
    TcpServerSettings s;
    // Clamp listenPort to valid range before cast
    s.listenPort = qBound<quint16>(1, static_cast<quint16>(m.value(QStringLiteral("listenPort"), 3333).toUInt()), 65535);
    s.maxClients = qMax(1, m.value(QStringLiteral("maxClients"), 8).toInt());
    return s;
}

QVariantMap UdpSettings::toMap() const
{
    return {
        {QStringLiteral("localPort"), localPort},
        {QStringLiteral("remoteHost"), remoteHost},
        {QStringLiteral("remotePort"), remotePort},
    };
}

UdpSettings UdpSettings::fromMap(const QVariantMap &m)
{
    UdpSettings s;
    // Clamp both ports to valid range before cast
    s.localPort = qBound<quint16>(1, static_cast<quint16>(m.value(QStringLiteral("localPort"), 4444).toUInt()), 65535);
    s.remoteHost = m.value(QStringLiteral("remoteHost"), QStringLiteral("192.168.4.1")).toString();
    s.remotePort = qBound<quint16>(1, static_cast<quint16>(m.value(QStringLiteral("remotePort"), 4444).toUInt()), 65535);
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
