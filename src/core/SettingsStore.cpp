// SPDX-License-Identifier: MPL-2.0
#include "core/SettingsStore.h"

#include <QDebug>
#include <QJsonDocument>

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
    // Validate enum value to valid range (0..3); fall back to Serial for out-of-range
    const int raw = m_settings.value(QStringLiteral("v1/conn/type"), 0).toInt();
    if (raw < 0 || raw > 3)
        return PortType::Serial;
    return static_cast<PortType>(raw);
}
void SettingsStore::setLastPortType(PortType t)
{
    m_settings.setValue(QStringLiteral("v1/conn/type"), static_cast<int>(t));
}

SerialSettings SettingsStore::serial() const
{
    // Pass explicit defaults to avoid invalid QVariants for missing keys
    QVariantMap m;
    m.insert(QStringLiteral("portName"), m_settings.value(QStringLiteral("v1/serial/portName"), QString()));
    m.insert(QStringLiteral("baudRate"), m_settings.value(QStringLiteral("v1/serial/baudRate"), 115200));
    m.insert(QStringLiteral("dataBits"), m_settings.value(QStringLiteral("v1/serial/dataBits"), 8));
    m.insert(QStringLiteral("parity"), m_settings.value(QStringLiteral("v1/serial/parity"), 0));
    m.insert(QStringLiteral("stopBits"), m_settings.value(QStringLiteral("v1/serial/stopBits"), 1));
    m.insert(QStringLiteral("flowControl"), m_settings.value(QStringLiteral("v1/serial/flowControl"), 0));
    m.insert(QStringLiteral("dtr"), m_settings.value(QStringLiteral("v1/serial/dtr"), true));
    m.insert(QStringLiteral("rts"), m_settings.value(QStringLiteral("v1/serial/rts"), false));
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
    m_settings.sync(); // flush user-critical serial settings
}

TcpClientSettings SettingsStore::tcpClient() const
{
    return TcpClientSettings::fromMap(
        {{QStringLiteral("host"), m_settings.value(QStringLiteral("v1/tcpClient/host"), QString::fromLatin1(kDefaultHost))},
         {QStringLiteral("port"), m_settings.value(QStringLiteral("v1/tcpClient/port"), kDefaultTcpPort)},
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
        {{QStringLiteral("listenPort"), m_settings.value(QStringLiteral("v1/tcpServer/listenPort"), kDefaultTcpPort)},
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
        {{QStringLiteral("localPort"), m_settings.value(QStringLiteral("v1/udp/localPort"), kDefaultUdpPort)},
         {QStringLiteral("remoteHost"), m_settings.value(QStringLiteral("v1/udp/remoteHost"), QString::fromLatin1(kDefaultHost))},
         {QStringLiteral("remotePort"), m_settings.value(QStringLiteral("v1/udp/remotePort"), kDefaultUdpPort)}});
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

bool SettingsStore::darkTheme() const
{
    return m_settings.value(QStringLiteral("v1/view/darkTheme"), true).toBool();
}
void SettingsStore::setDarkTheme(bool dark)
{
    m_settings.setValue(QStringLiteral("v1/view/darkTheme"), dark);
    m_settings.sync();
}

bool SettingsStore::mcpEnabled() const
{
    return m_settings.value(QStringLiteral("v1/mcp/enabled"), false).toBool();
}
void SettingsStore::setMcpEnabled(bool on)
{
    m_settings.setValue(QStringLiteral("v1/mcp/enabled"), on);
    m_settings.sync();
}
quint16 SettingsStore::mcpPort() const
{
    const int raw = m_settings.value(QStringLiteral("v1/mcp/port"), 4721).toInt();
    return static_cast<quint16>(qBound(1, raw, 65535));
}
void SettingsStore::setMcpPort(quint16 port)
{
    m_settings.setValue(QStringLiteral("v1/mcp/port"), static_cast<int>(qBound(1, static_cast<int>(port), 65535)));
    m_settings.sync();
}

int SettingsStore::viewMode() const
{
    // Clamp to valid range {0,1,2} to prevent invalid modes reaching UI
    return qBound(0, m_settings.value(QStringLiteral("v1/view/mode"), 0).toInt(), 2);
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
int SettingsStore::hexBytesPerRow() const
{
    const int raw = m_settings.value(QStringLiteral("v1/view/hexBytesPerRow"), 16).toInt();
    return (raw == 8 || raw == 16 || raw == 32 || raw == 64) ? raw : 16;
}
void SettingsStore::setHexBytesPerRow(int bytes)
{
    const int valid = (bytes == 8 || bytes == 16 || bytes == 32 || bytes == 64) ? bytes : 16;
    m_settings.setValue(QStringLiteral("v1/view/hexBytesPerRow"), valid);
}
bool SettingsStore::lineWrap() const
{
    return m_settings.value(QStringLiteral("v1/view/lineWrap"), true).toBool();
}
void SettingsStore::setLineWrap(bool on)
{
    m_settings.setValue(QStringLiteral("v1/view/lineWrap"), on);
}
bool SettingsStore::relativeTimestamp() const
{
    return m_settings.value(QStringLiteral("v1/view/relativeTimestamp"), false).toBool();
}
void SettingsStore::setRelativeTimestamp(bool on)
{
    m_settings.setValue(QStringLiteral("v1/view/relativeTimestamp"), on);
}

QJsonArray SettingsStore::controllerWidgets() const
{
    const QByteArray raw = m_settings.value(QStringLiteral("v1/controller/widgets")).toByteArray();
    if (raw.isEmpty())
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    return doc.isArray() ? doc.array() : QJsonArray{};
}

void SettingsStore::setControllerWidgets(const QJsonArray &widgets)
{
    m_settings.setValue(QStringLiteral("v1/controller/widgets"),
                        QJsonDocument(widgets).toJson(QJsonDocument::Compact));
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
    // Only kMacroSlots slots exist; surface the loss instead of truncating silently.
    if (macros.size() > kMacroSlots)
        qWarning("SettingsStore::setMacros: %d macros given, only %d slots persist",
                 static_cast<int>(macros.size()), kMacroSlots);
    for (int i = 0; i < kMacroSlots; ++i) {
        const Macro m = (i < macros.size()) ? macros.at(i) : Macro{};
        const QString base = QStringLiteral("v1/macro/%1/").arg(i);
        m_settings.setValue(base + QStringLiteral("name"), m.name);
        m_settings.setValue(base + QStringLiteral("payload"), m.payload);
        m_settings.setValue(base + QStringLiteral("hex"), m.isHex);
    }
    m_settings.sync(); // flush user-critical macro settings
}

} // namespace ioview
