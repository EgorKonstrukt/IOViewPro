// SPDX-License-Identifier: MPL-2.0
#include "core/McpServer.h"

#include "core/PortSettings.h"
#include "core/Session.h"
#include "io/PortFactory.h"
#include "io/SerialEnumerator.h"
#include "io/SerialPortBackend.h"
#include "io/UsbInfoProvider.h"
#include "utils/HexCodec.h"
#include "utils/Timestamp.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QThread>

#include <cstdio>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <unistd.h>
#endif
#include "core/McpUtil.h"

namespace ioview {
using namespace mcp_detail;

McpServer::McpServer(Session *session, QObject *parent)
    : QObject(parent)
    , m_session(session)
{
    connect(&m_server, &QTcpServer::newConnection, this, &McpServer::onNewConnection);
    m_waitTimer.setInterval(100);
    connect(&m_waitTimer, &QTimer::timeout, this, [this] { checkWaitDeadlines(); });
    if (m_session) {
        connect(m_session, &Session::entriesReady, this,
                [this](const QVector<TrafficEntry> &batch) { completePendingWaits(&batch); });
    }
}

McpServer::~McpServer()
{
    stopStdio();
    stop();
}

QJsonObject McpServer::handleRequest(const QJsonObject &request)
{
    bool isNotification = false;
    return handleSingle(request, &isNotification);
}

QString McpServer::handleLine(const QString &line, QTcpSocket *socket)
{
    m_activeSocket = socket;
    QString result;
    const QString trimmed = line.trimmed();
    if (!trimmed.isEmpty()) {
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(trimmed.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError || document.isNull()) {
            result = QString::fromUtf8(QJsonDocument(rpcError(QJsonValue::Null, -32700, QStringLiteral("Parse error")))
                                            .toJson(QJsonDocument::Compact));
        } else if (document.isArray()) {
            QJsonArray responses;
            for (const QJsonValue &value : document.array()) {
                bool notification = false;
                const QJsonObject response = handleSingle(value.toObject(), &notification);
                if (!notification && !response.contains(QStringLiteral("__mcpDeferred")))
                    responses.append(response);
            }
            if (!responses.isEmpty())
                result = QString::fromUtf8(QJsonDocument(responses).toJson(QJsonDocument::Compact));
        } else {
            bool notification = false;
            const QJsonObject response = handleSingle(document.object(), &notification);
            if (!notification && !response.contains(QStringLiteral("__mcpDeferred")))
                result = QString::fromUtf8(QJsonDocument(response).toJson(QJsonDocument::Compact));
        }
    }
    m_activeSocket = nullptr;
    return result;
}


QJsonObject McpServer::handleSingle(const QJsonObject &request, bool *isNotification)
{
    *isNotification = !request.contains(QStringLiteral("id"));
    const QJsonValue id = request.value(QStringLiteral("id"));
    const QString method = request.value(QStringLiteral("method")).toString();
    const QJsonObject params = request.value(QStringLiteral("params")).toObject();

    if (request.value(QStringLiteral("jsonrpc")).toString() != QStringLiteral("2.0") || method.isEmpty())
        return *isNotification ? QJsonObject{} : rpcError(id, -32600, QStringLiteral("Invalid Request"));

    if (method.startsWith(QStringLiteral("notifications/")))
        return QJsonObject{};

    if (method == QStringLiteral("initialize")) {
        const QString requested = params.value(QStringLiteral("protocolVersion")).toString();
        QJsonObject result;
        result.insert(QStringLiteral("protocolVersion"),
                      requested.isEmpty() ? QString::fromLatin1(kDefaultProtocolVersion) : requested);
        QJsonObject toolsCaps;
        toolsCaps.insert(QStringLiteral("listChanged"), false);
        QJsonObject capabilities;
        capabilities.insert(QStringLiteral("tools"), toolsCaps);
        result.insert(QStringLiteral("capabilities"), capabilities);
        QJsonObject serverInfo;
        serverInfo.insert(QStringLiteral("name"), QStringLiteral("IOViewPro"));
        serverInfo.insert(QStringLiteral("version"), QStringLiteral(IOVIEW_VERSION));
        result.insert(QStringLiteral("serverInfo"), serverInfo);
        result.insert(QStringLiteral("instructions"),
                      QStringLiteral("Control the running IOViewPro session: inspect status and ports, "
                                     "connect transports, send ASCII/HEX, read recent captured traffic."));
        return rpcResult(id, result);
    }

    if (method == QStringLiteral("ping"))
        return rpcResult(id, QJsonObject{});

    if (method == QStringLiteral("tools/list"))
        return rpcResult(id, makeToolsList());

    if (method == QStringLiteral("tools/call")) {
        const QString name = params.value(QStringLiteral("name")).toString();
        const QJsonObject args = params.value(QStringLiteral("arguments")).toObject();
        if (name.isEmpty())
            return rpcError(id, -32602, QStringLiteral("tools/call requires params.name"));
        if (name == QStringLiteral("wait_for_pattern")) {
            const QString pattern = args.value(QStringLiteral("pattern")).toString();
            if (pattern.trimmed().isEmpty())
                return rpcResult(id, toolErrorResult(QStringLiteral("wait_for_pattern requires a non-empty pattern.")));
            const bool useRegex = args.value(QStringLiteral("regex")).toBool(false);
            const bool caseSensitive = args.value(QStringLiteral("caseSensitive")).toBool(false);
            if (useRegex) {
                const QRegularExpression probe(pattern,
                                               caseSensitive ? QRegularExpression::NoPatternOption
                                                             : QRegularExpression::CaseInsensitiveOption);
                if (!probe.isValid())
                    return rpcResult(id, toolErrorResult(QStringLiteral("Invalid regex: %1").arg(probe.errorString())));
            }
            const int limit = qBound(1, static_cast<int>(args.value(QStringLiteral("limit")).toDouble(50)), 1000);
            const int timeoutMs = qBound(0, static_cast<int>(args.value(QStringLiteral("timeoutMs")).toDouble(10000)), 300000);
            qint64 total = 0;
            QJsonObject found = searchCaptureObject(pattern, useRegex, caseSensitive, limit, &total);
            if (total > 0 || timeoutMs <= 0) {
                found.insert(QStringLiteral("found"), total > 0);
                found.insert(QStringLiteral("timedOut"), total == 0);
                return rpcResult(id, toolResult(found));
            }
            PendingWait wait;
            wait.socket = m_activeSocket;
            wait.id = id;
            wait.pattern = pattern;
            wait.regex = useRegex;
            wait.caseSensitive = caseSensitive;
            wait.limit = limit;
            wait.deadlineMs = QDateTime::currentMSecsSinceEpoch() + timeoutMs;
            m_pendingWaits.append(wait);
            if (!m_waitTimer.isActive())
                m_waitTimer.start();
            QJsonObject deferred;
            deferred.insert(QStringLiteral("__mcpDeferred"), true);
            return deferred;
        }
        bool ok = false;
        QString error;
        const QJsonObject structured = callTool(name, args, &ok, &error);
        if (!ok && error.startsWith(QStringLiteral("unknown tool:")))
            return rpcError(id, -32602, error);
        QJsonObject result = ok ? toolResult(structured) : toolErrorResult(error);
        return rpcResult(id, result);
    }

    return *isNotification ? QJsonObject{}
                           : rpcError(id, -32601, QStringLiteral("Method not found: %1").arg(method));
}

QJsonObject McpServer::searchCaptureObject(const QString &pattern, bool useRegex, bool caseSensitive, int limit,
                                            qint64 *totalOut) const
{
    const QRegularExpression re = useRegex ? makePatternRegex(pattern, caseSensitive) : QRegularExpression{};
    const TrafficBuffer::AbsoluteSnapshot snap = m_session ? m_session->buffer().snapshotFrom(0)
                                                           : TrafficBuffer::AbsoluteSnapshot{};
    QJsonArray matches;
    qint64 total = 0;
    for (qsizetype i = 0; i < snap.entries.size(); ++i) {
        const TrafficEntry &e = snap.entries.at(static_cast<int>(i));
        if (!entryMatches(e, pattern, useRegex, caseSensitive, re))
            continue;
        ++total;
        if (matches.size() < limit) {
            QJsonObject obj = entryToJson(e);
            obj.insert(QStringLiteral("index"), snap.firstIndex + i);
            matches.append(obj);
        }
    }
    if (totalOut)
        *totalOut = total;
    QJsonObject out;
    out.insert(QStringLiteral("pattern"), pattern);
    out.insert(QStringLiteral("totalMatches"), total);
    out.insert(QStringLiteral("truncated"), total > limit);
    out.insert(QStringLiteral("matches"), matches);
    return out;
}

void McpServer::completePendingWaits(const QVector<TrafficEntry> *newEntries)
{
    if (m_pendingWaits.isEmpty())
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int i = m_pendingWaits.size() - 1; i >= 0; --i) {
        PendingWait wait = m_pendingWaits.at(i);
        bool hit = false;
        if (newEntries) {
            const QRegularExpression re = wait.regex ? makePatternRegex(wait.pattern, wait.caseSensitive)
                                                     : QRegularExpression{};
            for (const TrafficEntry &e : *newEntries) {
                if (entryMatches(e, wait.pattern, wait.regex, wait.caseSensitive, re)) {
                    hit = true;
                    break;
                }
            }
        }
        const bool expired = now >= wait.deadlineMs;
        if (!hit && !expired)
            continue;
        qint64 total = 0;
        QJsonObject structured = searchCaptureObject(wait.pattern, wait.regex, wait.caseSensitive, wait.limit, &total);
        structured.insert(QStringLiteral("found"), total > 0);
        structured.insert(QStringLiteral("timedOut"), total == 0);
        const QByteArray body = QJsonDocument(rpcResult(wait.id, toolResult(structured))).toJson(QJsonDocument::Compact);
        QTcpSocket *socket = wait.socket;
        m_pendingWaits.removeAt(i);
        if (socket)
            respond(socket, QStringLiteral("200 OK"), body);
        else
            writeStdioLine(QString::fromUtf8(body));
    }
    if (m_pendingWaits.isEmpty())
        m_waitTimer.stop();
}

void McpServer::checkWaitDeadlines()
{
    completePendingWaits(nullptr);
}


QJsonObject McpServer::callTool(const QString &name, const QJsonObject &args, bool *ok, QString *error) const
{
    *ok = true;
    auto fail = [this, ok, error](const QString &message) {
        *ok = false;
        *error = message;
        (void)this;
        return QJsonObject{};
    };

    if (!m_session)
        return fail(QStringLiteral("No session configured."));

    if (name == QStringLiteral("get_status"))
        return statusObject();

    if (name == QStringLiteral("list_serial_ports")) {
        QJsonArray ports;
        for (const SerialPortInfo &p : SerialEnumerator::availablePorts()) {
            QJsonObject obj;
            obj.insert(QStringLiteral("name"), p.portName);
            obj.insert(QStringLiteral("description"), p.description);
            obj.insert(QStringLiteral("hardwareId"), p.hardwareId);
            obj.insert(QStringLiteral("chipLabel"), p.chipLabel);
            obj.insert(QStringLiteral("isUsb"), p.isUsb);
            obj.insert(QStringLiteral("vid"), static_cast<int>(p.vid));
            obj.insert(QStringLiteral("pid"), static_cast<int>(p.pid));
            ports.append(obj);
        }
        QJsonObject out;
        out.insert(QStringLiteral("ports"), ports);
        return out;
    }

    if (name == QStringLiteral("list_usb_devices")) {
        QJsonArray devices;
        for (const UsbDeviceInfo &d : UsbInfoProvider::enumerate()) {
            QJsonObject obj;
            obj.insert(QStringLiteral("description"), d.description);
            obj.insert(QStringLiteral("manufacturer"), d.manufacturer);
            obj.insert(QStringLiteral("serial"), d.serial);
            obj.insert(QStringLiteral("hardwareId"), d.hardwareId);
            obj.insert(QStringLiteral("location"), d.location);
            obj.insert(QStringLiteral("vid"), static_cast<int>(d.vid));
            obj.insert(QStringLiteral("pid"), static_cast<int>(d.pid));
            devices.append(obj);
        }
        QJsonObject out;
        out.insert(QStringLiteral("devices"), devices);
        return out;
    }

    if (name == QStringLiteral("connect_serial")) {
        const QString portName = args.value(QStringLiteral("port")).toString().trimmed();
        if (portName.isEmpty())
            return fail(QStringLiteral("connect_serial requires a non-empty port."));
        static const QMap<QString, int> parityNames{{QStringLiteral("none"), 0}, {QStringLiteral("odd"), 1},
                                                    {QStringLiteral("even"), 2}, {QStringLiteral("mark"), 3},
                                                    {QStringLiteral("space"), 4}};
        static const QMap<QString, int> stopNames{{QStringLiteral("1"), 1}, {QStringLiteral("1.5"), 3},
                                                  {QStringLiteral("2"), 2}};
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
        s.stopBits = stopValue.isDouble() && stopValue.toDouble() == 1.5
            ? 3
            : qBound(1, enumFromValue(stopValue, stopNames, 1), 3);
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

    if (name == QStringLiteral("disconnect")) {
        m_session->disconnectPort();
        return statusObject();
    }

    if (name == QStringLiteral("send_text")) {
        if (!args.contains(QStringLiteral("text")))
            return fail(QStringLiteral("send_text requires text."));
        const QString text = args.value(QStringLiteral("text")).toString();
        const bool escapes = args.value(QStringLiteral("escapes")).toBool(true);
        QByteArray payload = escapes ? HexCodec::fromEscapedAscii(text) : text.toUtf8();
        payload = applyEnding(payload, args.value(QStringLiteral("ending")));
        if (payload.isEmpty())
            return fail(QStringLiteral("send_text produced no bytes."));
        if (!m_session->send(payload))
            return fail(QStringLiteral("Send failed: not connected or write error."));
        QJsonObject out;
        out.insert(QStringLiteral("sentBytes"), payload.size());
        return out;
    }

    if (name == QStringLiteral("send_hex")) {
        const QString hex = args.value(QStringLiteral("hex")).toString();
        if (hex.trimmed().isEmpty())
            return fail(QStringLiteral("send_hex requires hex text."));
        const HexParseResult parsed = HexCodec::parse(hex);
        if (!parsed.ok)
            return fail(parsed.error.isEmpty() ? QStringLiteral("Invalid hex input.") : parsed.error);
        const QByteArray payload = applyEnding(parsed.bytes, args.value(QStringLiteral("ending")));
        if (!m_session->send(payload))
            return fail(QStringLiteral("Send failed: not connected or write error."));
        QJsonObject out;
        out.insert(QStringLiteral("sentBytes"), payload.size());
        return out;
    }

    if (name == QStringLiteral("read_recent")) {
        const int limit = qBound(1, static_cast<int>(args.value(QStringLiteral("limit")).toDouble(100)), 1000);
        const qint64 appended = m_session->buffer().appendedCount();
        const TrafficBuffer::AbsoluteSnapshot snap =
            m_session->buffer().snapshotFrom(qMax<qint64>(0, appended - limit), limit);
        QJsonArray entries;
        for (const TrafficEntry &e : snap.entries)
            entries.append(entryToJson(e));
        QJsonObject out;
        out.insert(QStringLiteral("firstIndex"), snap.firstIndex);
        out.insert(QStringLiteral("count"), entries.size());
        out.insert(QStringLiteral("entries"), entries);
        return out;
    }

    if (name == QStringLiteral("search_capture")) {
        const QString pattern = args.value(QStringLiteral("pattern")).toString();
        if (pattern.trimmed().isEmpty())
            return fail(QStringLiteral("search_capture requires a non-empty pattern."));
        const bool useRegex = args.value(QStringLiteral("regex")).toBool(false);
        const bool caseSensitive = args.value(QStringLiteral("caseSensitive")).toBool(false);
        const int limit = qBound(1, static_cast<int>(args.value(QStringLiteral("limit")).toDouble(50)), 1000);
        if (useRegex && !makePatternRegex(pattern, caseSensitive).isValid())
            return fail(QStringLiteral("Invalid regex: %1").arg(makePatternRegex(pattern, caseSensitive).errorString()));
        return searchCaptureObject(pattern, useRegex, caseSensitive, limit);
    }

    if (name == QStringLiteral("clear_capture")) {
        m_session->clear();
        QJsonObject out;
        out.insert(QStringLiteral("cleared"), true);
        out.insert(QStringLiteral("bufferedEntries"), m_session->bufferedEntries());
        return out;
    }

    if (name == QStringLiteral("set_auto_reconnect")) {
        if (!args.contains(QStringLiteral("enabled")) || !args.value(QStringLiteral("enabled")).isBool())
            return fail(QStringLiteral("set_auto_reconnect requires boolean enabled."));
        m_session->setAutoReconnect(args.value(QStringLiteral("enabled")).toBool());
        QJsonObject out;
        out.insert(QStringLiteral("autoReconnect"), m_session->autoReconnect());
        return out;
    }

    if (name == QStringLiteral("serial_set_dtr") || name == QStringLiteral("serial_set_rts")) {
        auto *serialPort = qobject_cast<SerialPortBackend *>(m_session->port());
        if (!serialPort || !m_session->isOpen())
            return fail(QStringLiteral("Serial line control requires an open serial port."));
        if (!args.contains(QStringLiteral("on")) || !args.value(QStringLiteral("on")).isBool())
            return fail(QStringLiteral("%1 requires boolean on.").arg(name));
        const bool on = args.value(QStringLiteral("on")).toBool();
        const bool okLine = name == QStringLiteral("serial_set_dtr") ? serialPort->setDtr(on) : serialPort->setRts(on);
        if (!okLine)
            return fail(QStringLiteral("%1 failed (driver refused).").arg(name));
        QJsonObject out;
        out.insert(QStringLiteral("line"), name == QStringLiteral("serial_set_dtr") ? QStringLiteral("dtr") : QStringLiteral("rts"));
        out.insert(QStringLiteral("on"), on);
        return out;
    }

    if (name == QStringLiteral("serial_send_break")) {
        auto *serialPort = qobject_cast<SerialPortBackend *>(m_session->port());
        if (!serialPort || !m_session->isOpen())
            return fail(QStringLiteral("Serial line control requires an open serial port."));
        const int ms = qBound(1, static_cast<int>(args.value(QStringLiteral("ms")).toDouble(250)), 1000);
        if (!serialPort->sendBreak(ms))
            return fail(QStringLiteral("serial_send_break failed (driver refused)."));
        QJsonObject out;
        out.insert(QStringLiteral("breakMs"), ms);
        return out;
    }

    if (name == QStringLiteral("serial_modem_lines")) {
        auto *serialPort = qobject_cast<SerialPortBackend *>(m_session->port());
        if (!serialPort || !m_session->isOpen())
            return fail(QStringLiteral("Serial line control requires an open serial port."));
        const SerialPortBackend::ModemLines lines = serialPort->modemLines();
        QJsonObject out;
        out.insert(QStringLiteral("cts"), lines.cts);
        out.insert(QStringLiteral("dsr"), lines.dsr);
        out.insert(QStringLiteral("dcd"), lines.dcd);
        out.insert(QStringLiteral("ri"), lines.ri);
        out.insert(QStringLiteral("valid"), lines.valid);
        return out;
    }

    if (name == QStringLiteral("save_capture")) {
        const QString path = args.value(QStringLiteral("path")).toString().trimmed();
        if (path.isEmpty())
            return fail(QStringLiteral("save_capture requires a file path."));
        QString format = args.value(QStringLiteral("format")).toString().trimmed().toLower();
        if (format.isEmpty())
            format = path.endsWith(QStringLiteral(".tsv"), Qt::CaseInsensitive) ? QStringLiteral("tsv")
                                                                                 : QStringLiteral("csv");
        if (format != QStringLiteral("csv") && format != QStringLiteral("tsv"))
            return fail(QStringLiteral("save_capture format must be csv or tsv."));
        QString saveError;
        const bool saved = format == QStringLiteral("csv") ? m_session->saveCaptureCsv(path, &saveError)
                                                            : m_session->saveCaptureTsv(path, &saveError);
        if (!saved)
            return fail(saveError.isEmpty() ? QStringLiteral("Cannot write capture file.") : saveError);
        QJsonObject out;
        out.insert(QStringLiteral("saved"), true);
        out.insert(QStringLiteral("path"), path);
        out.insert(QStringLiteral("format"), format);
        out.insert(QStringLiteral("entries"), m_session->bufferedEntries());
        return out;
    }

    if (name == QStringLiteral("list_controller_widgets")) {
        if (!m_controllerLister)
            return fail(QStringLiteral("No controller is configured in the GUI."));
        QJsonObject out;
        out.insert(QStringLiteral("widgets"), m_controllerLister());
        return out;
    }

    if (name == QStringLiteral("controller_invoke")) {
        const QString id = args.value(QStringLiteral("id")).toString().trimmed();
        if (id.isEmpty())
            return fail(QStringLiteral("controller_invoke requires a widget id or name."));
        if (!m_controllerInvoker)
            return fail(QStringLiteral("No controller is configured in the GUI."));
        const QString value = args.value(QStringLiteral("value")).toString();
        QString invokeError;
        if (!m_controllerInvoker(id, value, &invokeError))
            return fail(invokeError.isEmpty() ? QStringLiteral("Controller widget invocation failed.") : invokeError);
        QJsonObject out;
        out.insert(QStringLiteral("invoked"), true);
        out.insert(QStringLiteral("id"), id);
        return out;
    }

    if (name == QStringLiteral("reset_stats")) {
        m_session->resetStats();
        QJsonObject out;
        out.insert(QStringLiteral("reset"), true);
        out.insert(QStringLiteral("stats"), statsObject());
        return out;
    }

    if (name == QStringLiteral("serial_esp32_boot") || name == QStringLiteral("serial_esp32_run")) {
        auto *serialPort = qobject_cast<SerialPortBackend *>(m_session->port());
        if (!serialPort || !m_session->isOpen())
            return fail(QStringLiteral("Serial line control requires an open serial port."));
        const bool boot = name == QStringLiteral("serial_esp32_boot");
        // Canonical esptool auto-reset sequences (blocking ~200 ms total,
        // like serial_send_break). Re-check openness between steps: the
        // cable may have been yanked mid-sequence.
        bool ok = true;
        auto step = [&serialPort, &ok](bool dtr) {
            ok = serialPort->setDtr(dtr) && ok;
        };
        if (boot) {
            step(false); // GPIO0 = HIGH (idle)
            ok = serialPort->setRts(true) && ok; // EN = LOW (hold reset)
            QThread::msleep(100);
            if (!serialPort->isOpen())
                return fail(QStringLiteral("ESP32 sequence aborted: port closed."));
            step(true); // GPIO0 = LOW (sampled on reset release -> download)
            ok = serialPort->setRts(false) && ok; // EN = HIGH (boot)
            QThread::msleep(50);
            if (!serialPort->isOpen())
                return fail(QStringLiteral("ESP32 sequence aborted: port closed."));
            step(false); // release GPIO0 for the flasher
        } else {
            step(false); // GPIO0 = HIGH (normal boot from flash)
            QThread::msleep(50);
            if (!serialPort->isOpen())
                return fail(QStringLiteral("ESP32 sequence aborted: port closed."));
            ok = serialPort->setRts(true) && ok; // EN = LOW (hold reset)
            QThread::msleep(100);
            if (!serialPort->isOpen())
                return fail(QStringLiteral("ESP32 sequence aborted: port closed."));
            ok = serialPort->setRts(false) && ok; // EN = HIGH (run firmware)
        }
        if (!ok)
            return fail(QStringLiteral("ESP32 sequence failed (driver refused)."));
        QJsonObject out;
        out.insert(QStringLiteral("mode"), boot ? QStringLiteral("boot") : QStringLiteral("run"));
        out.insert(QStringLiteral("ok"), true);
        return out;
    }

    if (name == QStringLiteral("start_logging")) {
        const QString path = args.value(QStringLiteral("path")).toString().trimmed();
        if (path.isEmpty())
            return fail(QStringLiteral("start_logging requires a file path."));
        QString logError;
        if (!m_session->startLogging(path, &logError))
            return fail(logError.isEmpty() ? QStringLiteral("Cannot open log file.") : logError);
        QJsonObject out;
        out.insert(QStringLiteral("logging"), true);
        out.insert(QStringLiteral("path"), m_session->logPath());
        return out;
    }

    if (name == QStringLiteral("stop_logging")) {
        m_session->stopLogging();
        QJsonObject out;
        out.insert(QStringLiteral("logging"), false);
        return out;
    }

    *ok = false;
    *error = QStringLiteral("unknown tool: %1").arg(name);
    return QJsonObject{};
}

} // namespace ioview

