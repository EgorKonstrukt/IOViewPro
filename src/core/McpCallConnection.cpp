// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP tool handlers: connection/transport.
#include "core/McpServer.h"

#include "core/McpUtil.h"
#include "core/PortSettings.h"
#include "core/Session.h"
#include "io/PortFactory.h"

namespace ioview {
using namespace mcp_detail;

QJsonObject McpServer::callConnectionTool(const QString &name, const QJsonObject &args, bool *handled, bool *ok,
                                            QString *error) const
{
    *handled = false;
    auto fail = [ok, error](const QString &message) {
        *ok = false;
        *error = message;
        return QJsonObject{};
    };


    if (name == QStringLiteral("connect_serial")) {
    *handled = true;
        const QString portName = args.value(QStringLiteral("port")).toString().trimmed();
        if (portName.isEmpty())
            return fail(QStringLiteral("connect_serial requires a non-empty port."));
        static const QMap<QString, int> parityNames{{QStringLiteral("none"), 0}, {QStringLiteral("odd"), 1},
                                                    {QStringLiteral("even"), 2}, {QStringLiteral("mark"), 3},
                                                    {QStringLiteral("space"), 4}};
        static const QMap<QString, int> stopNames{{QStringLiteral("1"), 1}, {QStringLiteral("2"), 2}};
        static const QMap<QString, int> flowNames{{QStringLiteral("none"), 0}, {QStringLiteral("rtscts"), 1},
                                                  {QStringLiteral("rts/cts"), 1}, {QStringLiteral("xonxoff"), 2},
                                                  {QStringLiteral("xon/xoff"), 2}};
        const QJsonValue stopValue = args.value(QStringLiteral("stopBits"));
        SerialSettings s;
        s.portName = portName;
        s.baudRate = qBound(110, static_cast<int>(args.value(QStringLiteral("baudRate")).toDouble(115200)), 4000000);
        s.dataBits = qBound(5, static_cast<int>(args.value(QStringLiteral("dataBits")).toDouble(8)), 8);
        s.parity = enumFromValue(args.value(QStringLiteral("parity")), parityNames, 0);
        s.parity = qBound(0, s.parity, 4);
        s.stopBits = qBound(1, enumFromValue(stopValue, stopNames, 1), 2);
        s.flowControl = qBound(0, enumFromValue(args.value(QStringLiteral("flowControl")), flowNames, 0), 2);
        s.dtr = args.value(QStringLiteral("dtr")).toBool(true);
        s.rts = args.value(QStringLiteral("rts")).toBool(false);
        m_session->setPort(PortFactory::createSerial(s));
        m_session->setAutoReconnect(args.value(QStringLiteral("autoReconnect")).toBool(true));
        if (!m_session->connectPort()) {
            const QString detail = m_session->port() ? m_session->port()->extraStatus() : QString();
            return fail(detail.isEmpty() ? QStringLiteral("Failed to open serial port %1.").arg(portName)
                                         : QStringLiteral("Failed to open serial port %1: %2").arg(portName, detail));
        }
        QJsonObject out = statusObject();
        out.insert(QStringLiteral("accepted"), true);
        return out;
    }

    if (name == QStringLiteral("connect_tcp_client")) {
    *handled = true;
        const QString host = args.value(QStringLiteral("host")).toString().trimmed();
        const int port = static_cast<int>(args.value(QStringLiteral("port")).toDouble(0));
        if (host.isEmpty() || port < 1 || port > 65535)
            return fail(QStringLiteral("connect_tcp_client requires host and a valid port."));
        TcpClientSettings s;
        s.host = host;
        s.port = static_cast<quint16>(port);
        s.timeoutMs = qBound(0, static_cast<int>(args.value(QStringLiteral("timeoutMs")).toDouble(3000)), 120000);
        m_session->setPort(PortFactory::createTcpClient(s));
        m_session->connectPort();
        QJsonObject out = statusObject();
        out.insert(QStringLiteral("connecting"), !m_session->isOpen());
        out.insert(QStringLiteral("accepted"), true);
        return out;
    }

    if (name == QStringLiteral("connect_tcp_server")) {
    *handled = true;
        const int listenPort = static_cast<int>(args.value(QStringLiteral("listenPort")).toDouble(0));
        if (listenPort < 1 || listenPort > 65535)
            return fail(QStringLiteral("connect_tcp_server requires a valid listenPort."));
        TcpServerSettings s;
        s.listenPort = static_cast<quint16>(listenPort);
        s.maxClients = qBound(1, static_cast<int>(args.value(QStringLiteral("maxClients")).toDouble(8)), 256);
        m_session->setPort(PortFactory::createTcpServer(s));
        if (!m_session->connectPort())
            return fail(QStringLiteral("Failed to listen on TCP port %1.").arg(listenPort));
        return statusObject();
    }

    if (name == QStringLiteral("connect_udp")) {
    *handled = true;
        const int localPort = static_cast<int>(args.value(QStringLiteral("localPort")).toDouble(0));
        const QString remoteHost = args.value(QStringLiteral("remoteHost")).toString().trimmed();
        const int remotePort = static_cast<int>(args.value(QStringLiteral("remotePort")).toDouble(0));
        if (localPort < 0 || localPort > 65535 || remoteHost.isEmpty() || remotePort < 1 || remotePort > 65535)
            return fail(QStringLiteral("connect_udp requires localPort, remoteHost and a valid remotePort."));
        UdpSettings s;
        s.localPort = static_cast<quint16>(localPort);
        s.remoteHost = remoteHost;
        s.remotePort = static_cast<quint16>(remotePort);
        m_session->setPort(PortFactory::createUdp(s));
        if (!m_session->connectPort())
            return fail(QStringLiteral("Failed to bind UDP port %1.").arg(localPort));
        return statusObject();
    }

#ifdef IOVIEW_HAVE_LIBUSB
    if (name == QStringLiteral("connect_usb")) {
    *handled = true;
        const int vid = static_cast<int>(args.value(QStringLiteral("vid")).toDouble(0));
        const int pid = static_cast<int>(args.value(QStringLiteral("pid")).toDouble(0));
        if (vid < 1 || vid > 65535 || pid < 1 || pid > 65535)
            return fail(QStringLiteral("connect_usb requires valid vid and pid (1..65535)."));
        UsbSettings s;
        s.vid = static_cast<quint16>(vid);
        s.pid = static_cast<quint16>(pid);
        s.serial = args.value(QStringLiteral("serial")).toString().trimmed();
        s.interfaceNumber = static_cast<int>(args.value(QStringLiteral("interface")).toDouble(-1));
        AbstractPort *port = PortFactory::createUsb(s);
        if (!port)
            return fail(QStringLiteral("USB backend unavailable in this build."));
        m_session->setPort(port);
        if (!m_session->connectPort()) {
            const QString detail = m_session->port() ? m_session->port()->extraStatus() : QString();
            return fail(detail.isEmpty() ? QStringLiteral("Failed to open USB device.") : detail);
        }
        return statusObject();
    }
#endif

    if (name == QStringLiteral("disconnect")) {
    *handled = true;
        m_session->disconnectPort();
        return statusObject();
    }

    if (name == QStringLiteral("set_auto_reconnect")) {
    *handled = true;
        if (!args.contains(QStringLiteral("enabled")) || !args.value(QStringLiteral("enabled")).isBool())
            return fail(QStringLiteral("set_auto_reconnect requires boolean enabled."));
        m_session->setAutoReconnect(args.value(QStringLiteral("enabled")).toBool());
        QJsonObject out;
        out.insert(QStringLiteral("autoReconnect"), m_session->autoReconnect());
        return out;
    }

    return QJsonObject{};
}

} // namespace ioview

