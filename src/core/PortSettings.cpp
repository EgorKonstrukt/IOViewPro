// SPDX-License-Identifier: MIT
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
    s.baudRate = m.value(QStringLiteral("baudRate"), 115200).toInt();
    s.dataBits = m.value(QStringLiteral("dataBits"), 8).toInt();
    s.parity = m.value(QStringLiteral("parity"), 0).toInt();
    s.stopBits = m.value(QStringLiteral("stopBits"), 1).toInt();
    s.flowControl = m.value(QStringLiteral("flowControl"), 0).toInt();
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
    s.port = static_cast<quint16>(m.value(QStringLiteral("port"), 3333).toUInt());
    s.timeoutMs = m.value(QStringLiteral("timeoutMs"), 3000).toInt();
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
    s.listenPort = static_cast<quint16>(m.value(QStringLiteral("listenPort"), 3333).toUInt());
    s.maxClients = m.value(QStringLiteral("maxClients"), 8).toInt();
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
    s.localPort = static_cast<quint16>(m.value(QStringLiteral("localPort"), 4444).toUInt());
    s.remoteHost = m.value(QStringLiteral("remoteHost"), QStringLiteral("192.168.4.1")).toString();
    s.remotePort = static_cast<quint16>(m.value(QStringLiteral("remotePort"), 4444).toUInt());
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
    };
}

} // namespace ioview
