// SPDX-License-Identifier: MIT
#include "core/SettingsStore.h"

namespace ioview {

namespace {
constexpr int kMacroSlots = 8;
}

SettingsStore::SettingsStore()
    : m_settings(QStringLiteral("IOViewPro"), QStringLiteral("IOViewPro"))
{
}

QByteArray SettingsStore::windowGeometry() const
{
    return m_settings.value(QStringLiteral("v1/window/geometry")).toByteArray();
}
void SettingsStore::setWindowGeometry(const QByteArray &g)
{
    m_settings.setValue(QStringLiteral("v1/window/geometry"), g);
}
QByteArray SettingsStore::windowState() const
{
    return m_settings.value(QStringLiteral("v1/window/state")).toByteArray();
}
void SettingsStore::setWindowState(const QByteArray &s)
{
    m_settings.setValue(QStringLiteral("v1/window/state"), s);
}

PortType SettingsStore::lastPortType() const
{
    return static_cast<PortType>(m_settings.value(QStringLiteral("v1/conn/type"), 0).toInt());
}
void SettingsStore::setLastPortType(PortType t)
{
    m_settings.setValue(QStringLiteral("v1/conn/type"), static_cast<int>(t));
}

SerialSettings SettingsStore::serial() const
{
    QVariantMap m;
    for (const auto &k : {QStringLiteral("portName"), QStringLiteral("baudRate"), QStringLiteral("dataBits"),
                          QStringLiteral("parity"), QStringLiteral("stopBits"), QStringLiteral("flowControl"),
                          QStringLiteral("dtr"), QStringLiteral("rts")})
        m.insert(k, m_settings.value(QStringLiteral("v1/serial/") + k));
    SerialSettings s = SerialSettings::fromMap(m);
    if (s.baudRate <= 0)
        s.baudRate = 115200;
    return s;
}
void SettingsStore::setSerial(const SerialSettings &s)
{
    const QVariantMap m = s.toMap();
    for (auto it = m.begin(); it != m.end(); ++it)
        m_settings.setValue(QStringLiteral("v1/serial/") + it.key(), it.value());
}

TcpClientSettings SettingsStore::tcpClient() const
{
    return TcpClientSettings::fromMap(
        {{QStringLiteral("host"), m_settings.value(QStringLiteral("v1/tcpClient/host"), QStringLiteral("192.168.4.1"))},
         {QStringLiteral("port"), m_settings.value(QStringLiteral("v1/tcpClient/port"), 3333)},
         {QStringLiteral("timeoutMs"), m_settings.value(QStringLiteral("v1/tcpClient/timeoutMs"), 3000)}});
}
void SettingsStore::setTcpClient(const TcpClientSettings &s)
{
    m_settings.setValue(QStringLiteral("v1/tcpClient/host"), s.host);
    m_settings.setValue(QStringLiteral("v1/tcpClient/port"), s.port);
    m_settings.setValue(QStringLiteral("v1/tcpClient/timeoutMs"), s.timeoutMs);
}

TcpServerSettings SettingsStore::tcpServer() const
{
    return TcpServerSettings::fromMap(
        {{QStringLiteral("listenPort"), m_settings.value(QStringLiteral("v1/tcpServer/listenPort"), 3333)},
         {QStringLiteral("maxClients"), m_settings.value(QStringLiteral("v1/tcpServer/maxClients"), 8)}});
}
void SettingsStore::setTcpServer(const TcpServerSettings &s)
{
    m_settings.setValue(QStringLiteral("v1/tcpServer/listenPort"), s.listenPort);
    m_settings.setValue(QStringLiteral("v1/tcpServer/maxClients"), s.maxClients);
}

UdpSettings SettingsStore::udp() const
{
    return UdpSettings::fromMap(
        {{QStringLiteral("localPort"), m_settings.value(QStringLiteral("v1/udp/localPort"), 4444)},
         {QStringLiteral("remoteHost"), m_settings.value(QStringLiteral("v1/udp/remoteHost"), QStringLiteral("192.168.4.1"))},
         {QStringLiteral("remotePort"), m_settings.value(QStringLiteral("v1/udp/remotePort"), 4444)}});
}
void SettingsStore::setUdp(const UdpSettings &s)
{
    m_settings.setValue(QStringLiteral("v1/udp/localPort"), s.localPort);
    m_settings.setValue(QStringLiteral("v1/udp/remoteHost"), s.remoteHost);
    m_settings.setValue(QStringLiteral("v1/udp/remotePort"), s.remotePort);
}

bool SettingsStore::autoReconnect() const
{
    return m_settings.value(QStringLiteral("v1/conn/autoReconnect"), true).toBool();
}
void SettingsStore::setAutoReconnect(bool on)
{
    m_settings.setValue(QStringLiteral("v1/conn/autoReconnect"), on);
}

int SettingsStore::viewMode() const
{
    return m_settings.value(QStringLiteral("v1/view/mode"), 0).toInt();
}
void SettingsStore::setViewMode(int m)
{
    m_settings.setValue(QStringLiteral("v1/view/mode"), m);
}
bool SettingsStore::showTimestamp() const
{
    return m_settings.value(QStringLiteral("v1/view/timestamp"), true).toBool();
}
void SettingsStore::setShowTimestamp(bool on)
{
    m_settings.setValue(QStringLiteral("v1/view/timestamp"), on);
}

QVector<Macro> SettingsStore::macros() const
{
    QVector<Macro> out;
    const QStringList defaults = {QStringLiteral("AT"), QStringLiteral("ATI"), QStringLiteral("Reset"),
                                  QStringLiteral("Status"), QStringLiteral(""), QStringLiteral(""),
                                  QStringLiteral(""), QStringLiteral("")};
    for (int i = 0; i < kMacroSlots; ++i) {
        Macro m;
        const QString base = QStringLiteral("v1/macro/%1/").arg(i);
        m.name = m_settings.value(base + QStringLiteral("name"), defaults.value(i)).toString();
        m.payload = m_settings.value(base + QStringLiteral("payload")).toString();
        m.isHex = m_settings.value(base + QStringLiteral("hex"), false).toBool();
        out.push_back(m);
    }
    return out;
}
void SettingsStore::setMacros(const QVector<Macro> &macros)
{
    for (int i = 0; i < kMacroSlots; ++i) {
        const Macro m = (i < macros.size()) ? macros.at(i) : Macro{};
        const QString base = QStringLiteral("v1/macro/%1/").arg(i);
        m_settings.setValue(base + QStringLiteral("name"), m.name);
        m_settings.setValue(base + QStringLiteral("payload"), m.payload);
        m_settings.setValue(base + QStringLiteral("hex"), m.isHex);
    }
}

} // namespace ioview
