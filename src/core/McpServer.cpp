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

namespace ioview {
namespace {

constexpr const char *kDefaultProtocolVersion = "2025-03-26";
constexpr int kMaxRequestBytes = 16 * 1024 * 1024;

QJsonObject rpcError(const QJsonValue &id, int code, const QString &message)
{
    QJsonObject error;
    error.insert(QStringLiteral("code"), code);
    error.insert(QStringLiteral("message"), message);
    QJsonObject out;
    out.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    out.insert(QStringLiteral("id"), id);
    out.insert(QStringLiteral("error"), error);
    return out;
}

QJsonObject rpcResult(const QJsonValue &id, const QJsonObject &result)
{
    QJsonObject out;
    out.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    out.insert(QStringLiteral("id"), id);
    out.insert(QStringLiteral("result"), result);
    return out;
}

QJsonObject schemaObject(QJsonObject properties, QStringList required = {})
{
    QJsonObject schema;
    schema.insert(QStringLiteral("type"), QStringLiteral("object"));
    schema.insert(QStringLiteral("properties"), properties);
    if (!required.isEmpty()) {
        QJsonArray req;
        for (const QString &r : required)
            req.append(r);
        schema.insert(QStringLiteral("required"), req);
    }
    return schema;
}

QJsonObject prop(const QString &type, const QString &description)
{
    QJsonObject p;
    p.insert(QStringLiteral("type"), type);
    p.insert(QStringLiteral("description"), description);
    return p;
}

QJsonObject intProp(const QString &description, double minimum, double maximum, double fallback)
{
    QJsonObject p = prop(QStringLiteral("integer"), description);
    p.insert(QStringLiteral("minimum"), minimum);
    p.insert(QStringLiteral("maximum"), maximum);
    p.insert(QStringLiteral("default"), fallback);
    return p;
}

QJsonObject toolDef(const QString &name, const QString &description, const QJsonObject &schema)
{
    QJsonObject tool;
    tool.insert(QStringLiteral("name"), name);
    tool.insert(QStringLiteral("description"), description);
    tool.insert(QStringLiteral("inputSchema"), schema);
    return tool;
}

int enumFromValue(const QJsonValue &value, const QMap<QString, int> &names, int fallback)
{
    if (value.isDouble())
        return static_cast<int>(value.toDouble());
    if (value.isString()) {
        const QString key = value.toString().trimmed().toLower();
        const auto it = names.constFind(key);
        if (it != names.constEnd())
            return it.value();
    }
    return fallback;
}

QByteArray applyEnding(QByteArray payload, const QJsonValue &endingValue)
{
    QString ending = endingValue.toString().trimmed().toLower();
    if (ending.isEmpty() && endingValue.isDouble()) {
        switch (static_cast<int>(endingValue.toDouble())) {
        case 1: ending = QStringLiteral("lf"); break;
        case 2: ending = QStringLiteral("cr"); break;
        case 3: ending = QStringLiteral("crlf"); break;
        default: ending = QStringLiteral("none"); break;
        }
    }
    if (ending == QStringLiteral("lf"))
        payload += '\n';
    else if (ending == QStringLiteral("cr"))
        payload += '\r';
    else if (ending == QStringLiteral("crlf"))
        payload += "\r\n";
    return payload;
}

QJsonObject entryToJson(const TrafficEntry &e)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("timestamp"), formatDateTime(e.timestamp));
    obj.insert(QStringLiteral("direction"), e.isRx() ? QStringLiteral("rx") : QStringLiteral("tx"));
    obj.insert(QStringLiteral("source"), e.source);
    obj.insert(QStringLiteral("size"), e.payload.size());
    obj.insert(QStringLiteral("hex"), HexCodec::toSpacedHex(e.payload));
    obj.insert(QStringLiteral("text"), QString::fromLatin1(e.payload));
    return obj;
}

bool entryMatches(const TrafficEntry &e, const QString &pattern, bool useRegex, bool caseSensitive,
                  const QRegularExpression &re)
{
    const QString text = QString::fromLatin1(e.payload);
    const QString hex = HexCodec::toSpacedHex(e.payload);
    if (useRegex)
        return text.contains(re) || hex.contains(re);
    if (caseSensitive)
        return text.contains(pattern) || hex.contains(pattern);
    const QString needle = pattern.toLower();
    return text.toLower().contains(needle) || hex.toLower().contains(needle);
}

QRegularExpression makePatternRegex(const QString &pattern, bool caseSensitive)
{
    return QRegularExpression(pattern, caseSensitive ? QRegularExpression::NoPatternOption
                                                     : QRegularExpression::CaseInsensitiveOption);
}

} // namespace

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

bool McpServer::start(quint16 requestedPort, QString *error)
{
    if (m_server.isListening())
        return true;
    if (!m_server.listen(QHostAddress::LocalHost, requestedPort)) {
        if (error)
            *error = m_server.errorString();
        return false;
    }
    emit statusChanged(true, port());
    return true;
}

void McpServer::stop()
{
    if (!m_server.isListening())
        return;
    m_server.close();
    const auto sockets = m_buffers.keys();
    for (QTcpSocket *socket : sockets) {
        socket->disconnectFromHost();
        socket->deleteLater();
    }
    m_buffers.clear();
    emit statusChanged(false, 0);
}

bool McpServer::isListening() const
{
    return m_server.isListening();
}

quint16 McpServer::port() const
{
    return m_server.isListening() ? m_server.serverPort() : 0;
}

QString McpServer::endpoint() const
{
    return QStringLiteral("http://127.0.0.1:%1/mcp").arg(port());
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

bool McpServer::startStdio()
{
    if (m_stdioThread.joinable())
        return true;
    m_stdioStop.store(false);
    connect(this, &McpServer::stdioLineReceived, this, &McpServer::onStdioLine, Qt::QueuedConnection);
    m_stdioThread = std::thread(&McpServer::stdioReaderLoop, this);
    return true;
}

void McpServer::stopStdio()
{
    m_stdioStop.store(true);
    if (m_stdioThread.joinable())
        m_stdioThread.join();
}

void McpServer::stdioReaderLoop()
{
    QByteArray buffer;
    char chunk[4096];
    while (!m_stdioStop.load()) {
        qint64 n = 0;
#ifdef Q_OS_WIN
        DWORD readBytes = 0;
        const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
        if (input == INVALID_HANDLE_VALUE || input == nullptr)
            break;
        if (!ReadFile(input, chunk, sizeof(chunk), &readBytes, nullptr) || readBytes == 0)
            break;
        n = static_cast<qint64>(readBytes);
#else
        n = ::read(STDIN_FILENO, chunk, sizeof(chunk));
        if (n <= 0)
            break;
#endif
        buffer.append(chunk, static_cast<qsizetype>(n));
        int newline = -1;
        while ((newline = buffer.indexOf('\n')) >= 0) {
            const QString line = QString::fromUtf8(buffer.left(newline)).trimmed();
            buffer.remove(0, newline + 1);
            if (!line.isEmpty())
                emit stdioLineReceived(line);
        }
        if (buffer.size() > kMaxRequestBytes)
            buffer.clear();
    }
    emit stdioClosed();
}

void McpServer::onStdioLine(const QString &line)
{
    const QString response = handleLine(line);
    if (!response.isEmpty())
        writeStdioLine(response);
}

void McpServer::writeStdioLine(const QString &line)
{
    const QByteArray bytes = line.toUtf8() + '\n';
#ifdef Q_OS_WIN
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (output != INVALID_HANDLE_VALUE && output != nullptr) {
        DWORD written = 0;
        if (WriteFile(output, bytes.constData(), static_cast<DWORD>(bytes.size()), &written, nullptr)
            && written == static_cast<DWORD>(bytes.size()))
            return;
    }
#endif
    std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stdout);
    std::fflush(stdout);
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

QJsonObject McpServer::toolResult(const QJsonObject &structured)
{
    QJsonObject content;
    content.insert(QStringLiteral("type"), QStringLiteral("text"));
    content.insert(QStringLiteral("text"), QString::fromUtf8(QJsonDocument(structured).toJson(QJsonDocument::Compact)));
    QJsonObject result;
    result.insert(QStringLiteral("content"), QJsonArray{content});
    result.insert(QStringLiteral("structuredContent"), structured);
    result.insert(QStringLiteral("isError"), false);
    return result;
}

QJsonObject McpServer::toolErrorResult(const QString &message)
{
    QJsonObject content;
    content.insert(QStringLiteral("type"), QStringLiteral("text"));
    content.insert(QStringLiteral("text"), message);
    QJsonObject result;
    result.insert(QStringLiteral("content"), QJsonArray{content});
    result.insert(QStringLiteral("isError"), true);
    return result;
}

QJsonObject McpServer::makeToolsList() const
{
    QJsonArray tools;

    tools.append(toolDef(QStringLiteral("get_status"),
                         QStringLiteral("Current connection, statistics, buffer and logging state."),
                         schemaObject({})));
    tools.append(toolDef(QStringLiteral("list_serial_ports"),
                         QStringLiteral("Enumerate serial ports present on this host."),
                         schemaObject({})));
    tools.append(toolDef(QStringLiteral("list_usb_devices"),
                         QStringLiteral("Enumerate USB devices reported by the OS."),
                         schemaObject({})));

    {
        QJsonObject props;
        props.insert(QStringLiteral("port"), prop(QStringLiteral("string"), QStringLiteral("Serial port name, e.g. COM26 or /dev/ttyUSB0")));
        props.insert(QStringLiteral("baudRate"), intProp(QStringLiteral("Baud rate"), 110, 4000000, 115200));
        props.insert(QStringLiteral("dataBits"), intProp(QStringLiteral("Data bits 5..8"), 5, 8, 8));
        props.insert(QStringLiteral("parity"), prop(QStringLiteral("string"), QStringLiteral("none|odd|even|mark|space (or 0..4)")));
        props.insert(QStringLiteral("stopBits"), prop(QStringLiteral("string"), QStringLiteral("1, 1.5 or 2")));
        props.insert(QStringLiteral("flowControl"), prop(QStringLiteral("string"), QStringLiteral("none|rtscts|xonlyxoff (or 0..2)")));
        props.insert(QStringLiteral("dtr"), prop(QStringLiteral("boolean"), QStringLiteral("Assert DTR on open")));
        props.insert(QStringLiteral("rts"), prop(QStringLiteral("boolean"), QStringLiteral("Assert RTS on open")));
        props.insert(QStringLiteral("autoReconnect"), prop(QStringLiteral("boolean"), QStringLiteral("Reconnect after unexpected close")));
        tools.append(toolDef(QStringLiteral("connect_serial"),
                             QStringLiteral("Open a serial port through the normal session pipeline."),
                             schemaObject(props, {QStringLiteral("port")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("host"), prop(QStringLiteral("string"), QStringLiteral("Remote host or IP")));
        props.insert(QStringLiteral("port"), intProp(QStringLiteral("Remote TCP port"), 1, 65535, 3333));
        props.insert(QStringLiteral("timeoutMs"), intProp(QStringLiteral("Connect timeout"), 0, 60000, 3000));
        tools.append(toolDef(QStringLiteral("connect_tcp_client"),
                             QStringLiteral("Start an asynchronous TCP client connection; poll get_status for completion."),
                             schemaObject(props, {QStringLiteral("host"), QStringLiteral("port")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("listenPort"), intProp(QStringLiteral("Local listen port"), 1, 65535, 3333));
        props.insert(QStringLiteral("maxClients"), intProp(QStringLiteral("Maximum simultaneous clients"), 1, 256, 8));
        tools.append(toolDef(QStringLiteral("connect_tcp_server"),
                             QStringLiteral("Listen for TCP clients; their traffic enters the same capture."),
                             schemaObject(props, {QStringLiteral("listenPort")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("localPort"), intProp(QStringLiteral("Local UDP bind port"), 0, 65535, 4444));
        props.insert(QStringLiteral("remoteHost"), prop(QStringLiteral("string"), QStringLiteral("Default remote host")));
        props.insert(QStringLiteral("remotePort"), intProp(QStringLiteral("Default remote port"), 1, 65535, 4444));
        tools.append(toolDef(QStringLiteral("connect_udp"),
                             QStringLiteral("Bind a UDP socket with a default remote endpoint."),
                             schemaObject(props, {QStringLiteral("localPort"), QStringLiteral("remoteHost"), QStringLiteral("remotePort")})));
    }

    tools.append(toolDef(QStringLiteral("disconnect"),
                         QStringLiteral("Disconnect the current transport and cancel retries."),
                         schemaObject({})));
    {
        QJsonObject props;
        props.insert(QStringLiteral("text"), prop(QStringLiteral("string"), QStringLiteral("Text to send")));
        props.insert(QStringLiteral("escapes"), prop(QStringLiteral("boolean"), QStringLiteral("Interpret \\r \\n \\t \\\\ \\xNN escapes (default true)")));
        props.insert(QStringLiteral("ending"), prop(QStringLiteral("string"), QStringLiteral("none|lf|cr|crlf")));
        tools.append(toolDef(QStringLiteral("send_text"),
                             QStringLiteral("Send text/ASCII through the active transport."),
                             schemaObject(props, {QStringLiteral("text")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("hex"), prop(QStringLiteral("string"), QStringLiteral("Hex bytes, e.g. '48 65 6C' or '0x48,0x65'")));
        props.insert(QStringLiteral("ending"), prop(QStringLiteral("string"), QStringLiteral("none|lf|cr|crlf")));
        tools.append(toolDef(QStringLiteral("send_hex"),
                             QStringLiteral("Send raw bytes decoded from hex text."),
                             schemaObject(props, {QStringLiteral("hex")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("limit"), intProp(QStringLiteral("Most recent entries to return"), 1, 1000, 100));
        tools.append(toolDef(QStringLiteral("read_recent"),
                             QStringLiteral("Return the most recent captured traffic entries (oldest first)."),
                             schemaObject(props)));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("pattern"), prop(QStringLiteral("string"), QStringLiteral("Text or hex pattern to search for in captured entries")));
        props.insert(QStringLiteral("regex"), prop(QStringLiteral("boolean"), QStringLiteral("Treat pattern as a regular expression")));
        props.insert(QStringLiteral("caseSensitive"), prop(QStringLiteral("boolean"), QStringLiteral("Case-sensitive matching (default false)")));
        props.insert(QStringLiteral("limit"), intProp(QStringLiteral("Maximum matches to return"), 1, 1000, 50));
        tools.append(toolDef(QStringLiteral("search_capture"),
                             QStringLiteral("Search retained capture entries by text or hex pattern; returns matching entries."),
                             schemaObject(props, {QStringLiteral("pattern")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("pattern"), prop(QStringLiteral("string"), QStringLiteral("Text or hex pattern to wait for in captured entries")));
        props.insert(QStringLiteral("timeoutMs"), intProp(QStringLiteral("Max wait in milliseconds (0 = return immediately)"), 0, 300000, 10000));
        props.insert(QStringLiteral("regex"), prop(QStringLiteral("boolean"), QStringLiteral("Treat pattern as a regular expression")));
        props.insert(QStringLiteral("caseSensitive"), prop(QStringLiteral("boolean"), QStringLiteral("Case-sensitive matching (default false)")));
        props.insert(QStringLiteral("limit"), intProp(QStringLiteral("Maximum matches to return"), 1, 1000, 50));
        tools.append(toolDef(QStringLiteral("wait_for_pattern"),
                             QStringLiteral("Wait until a captured entry matches the pattern (or timeout). Returns found/timedOut plus matches."),
                             schemaObject(props, {QStringLiteral("pattern")})));
    }
    tools.append(toolDef(QStringLiteral("clear_capture"),
                         QStringLiteral("Drop all retained capture entries (the log file is unaffected)."),
                         schemaObject({})));
    {
        QJsonObject props;
        props.insert(QStringLiteral("enabled"), prop(QStringLiteral("boolean"), QStringLiteral("Enable auto-reconnect")));
        tools.append(toolDef(QStringLiteral("set_auto_reconnect"),
                             QStringLiteral("Toggle session auto-reconnect."),
                             schemaObject(props, {QStringLiteral("enabled")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("on"), prop(QStringLiteral("boolean"), QStringLiteral("Line asserted (true) or deasserted (false)")));
        tools.append(toolDef(QStringLiteral("serial_set_dtr"),
                             QStringLiteral("Assert or drop DTR on the connected serial port (ESP/Arduino reset circuits)."),
                             schemaObject(props, {QStringLiteral("on")})));
        tools.append(toolDef(QStringLiteral("serial_set_rts"),
                             QStringLiteral("Assert or drop RTS on the connected serial port."),
                             schemaObject(props, {QStringLiteral("on")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("ms"), intProp(QStringLiteral("BREAK duration in milliseconds (max 1000: the call blocks the UI thread)"), 1, 1000, 250));
        tools.append(toolDef(QStringLiteral("serial_send_break"),
                             QStringLiteral("Assert BREAK on the connected serial port."),
                             schemaObject(props)));
        tools.append(toolDef(QStringLiteral("serial_modem_lines"),
                             QStringLiteral("Read live modem input lines (CTS/DSR/DCD/RI) of the connected serial port."),
                             schemaObject({})));
        tools.append(toolDef(QStringLiteral("serial_esp32_boot"),
                             QStringLiteral("Reset a classic ESP32/ESP8266 devkit into ROM download mode (DTR=GPIO0, RTS=EN sequence)."),
                             schemaObject({})));
        tools.append(toolDef(QStringLiteral("serial_esp32_run"),
                             QStringLiteral("Reset a classic ESP32/ESP8266 devkit into flashed firmware (DTR=GPIO0, RTS=EN sequence)."),
                             schemaObject({})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("TSV log file path")));
        tools.append(toolDef(QStringLiteral("start_logging"),
                             QStringLiteral("Start appending captured traffic to a TSV log file."),
                             schemaObject(props, {QStringLiteral("path")})));
    }
    tools.append(toolDef(QStringLiteral("stop_logging"),
                         QStringLiteral("Stop TSV session logging."),
                         schemaObject({})));
    tools.append(toolDef(QStringLiteral("reset_stats"),
                         QStringLiteral("Zero RX/TX counters and restart uptime (capture buffer is kept)."),
                         schemaObject({})));
    tools.append(toolDef(QStringLiteral("list_controller_widgets"),
                         QStringLiteral("List the user's custom controller widgets (id, type, name, state)."),
                         schemaObject({})));
    {
        QJsonObject props;
        props.insert(QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("Widget id or name (case-insensitive)")));
        props.insert(QStringLiteral("value"), prop(QStringLiteral("string"), QStringLiteral("Value: number for slider/spin, 0/1/true/false/on/off for toggles, text for lineedit")));
        tools.append(toolDef(QStringLiteral("controller_invoke"),
                             QStringLiteral("Invoke a custom controller widget as if the user operated it."),
                             schemaObject(props, {QStringLiteral("id")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("Destination file path")));
        props.insert(QStringLiteral("format"), prop(QStringLiteral("string"), QStringLiteral("csv|tsv (default: inferred from path suffix, else csv)")));
        tools.append(toolDef(QStringLiteral("save_capture"),
                             QStringLiteral("Write the retained capture buffer to a CSV or TSV file."),
                             schemaObject(props, {QStringLiteral("path")})));
    }

    QJsonObject result;
    result.insert(QStringLiteral("tools"), tools);
    return result;
}

QJsonObject McpServer::statusObject() const
{
    QJsonObject out;
    const bool open = m_session && m_session->isOpen();
    out.insert(QStringLiteral("connected"), open);
    out.insert(QStringLiteral("version"), QStringLiteral(IOVIEW_VERSION));
    out.insert(QStringLiteral("uptimeMs"), m_session ? m_session->uptimeMs() : 0);
    out.insert(QStringLiteral("autoReconnect"), m_session ? m_session->autoReconnect() : false);
    out.insert(QStringLiteral("listening"), isListening());
    out.insert(QStringLiteral("mcpEndpoint"), endpoint());

    QJsonObject port;
    if (m_session && m_session->port()) {
        port.insert(QStringLiteral("type"), portTypeName(m_session->port()->type()));
        port.insert(QStringLiteral("displayName"), m_session->port()->displayName());
        port.insert(QStringLiteral("extraStatus"), m_session->port()->extraStatus());
    }
    out.insert(QStringLiteral("port"), port);
    out.insert(QStringLiteral("displayName"), m_session ? m_session->displayName() : QString());
    out.insert(QStringLiteral("stats"), statsObject());

    QJsonObject logging;
    logging.insert(QStringLiteral("active"), m_session ? m_session->isLogging() : false);
    logging.insert(QStringLiteral("path"), m_session ? m_session->logPath() : QString());
    out.insert(QStringLiteral("logging"), logging);
    return out;
}

QJsonObject McpServer::statsObject() const
{
    QJsonObject stats;
    if (m_session) {
        stats.insert(QStringLiteral("rxBytes"), m_session->rxBytes());
        stats.insert(QStringLiteral("txBytes"), m_session->txBytes());
        stats.insert(QStringLiteral("rxPackets"), m_session->rxPackets());
        stats.insert(QStringLiteral("txPackets"), m_session->txPackets());
        stats.insert(QStringLiteral("errors"), m_session->errors());
        stats.insert(QStringLiteral("bufferedEntries"), m_session->bufferedEntries());
        stats.insert(QStringLiteral("bufferedBytes"), m_session->bufferedBytes());
        stats.insert(QStringLiteral("droppedEntries"), m_session->droppedEntries());
        stats.insert(QStringLiteral("appendedEntries"), m_session->buffer().appendedCount());
    }
    return stats;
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

void McpServer::onNewConnection()
{
    while (m_server.hasPendingConnections()) {
        QTcpSocket *socket = m_server.nextPendingConnection();
        m_buffers.insert(socket, QByteArray());
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onSocketReadyRead(socket); });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] { onSocketDisconnected(socket); });
    }
}

void McpServer::onSocketReadyRead(QTcpSocket *socket)
{
    m_buffers[socket] += socket->readAll();
    if (m_buffers.value(socket).size() > kMaxRequestBytes) {
        respond(socket, QStringLiteral("413 Payload Too Large"), QByteArray());
        return;
    }
    processBuffer(socket);
}

void McpServer::onSocketDisconnected(QTcpSocket *socket)
{
    for (int i = m_pendingWaits.size() - 1; i >= 0; --i) {
        if (m_pendingWaits.at(i).socket == socket)
            m_pendingWaits.removeAt(i);
    }
    if (m_pendingWaits.isEmpty())
        m_waitTimer.stop();
    m_buffers.remove(socket);
    socket->deleteLater();
}

void McpServer::processBuffer(QTcpSocket *socket)
{
    QByteArray &buffer = m_buffers[socket];
    int headerEnd = buffer.indexOf("\r\n\r\n");
    int separatorLength = 4;
    if (headerEnd < 0) {
        headerEnd = buffer.indexOf("\n\n");
        separatorLength = 2;
    }
    if (headerEnd < 0)
        return; // headers incomplete

    const QString header = QString::fromUtf8(buffer.left(headerEnd));
    const QStringList lines = header.split(QChar(u'\n'));
    const QStringList requestLine = lines.value(0).trimmed().split(QChar(u' '), Qt::SkipEmptyParts);
    const QString method = requestLine.value(0);
    QString path = requestLine.value(1);
    const int queryPos = path.indexOf(QChar(u'?'));
    if (queryPos >= 0)
        path = path.left(queryPos);

    qint64 contentLength = 0;
    for (int i = 1; i < lines.size(); ++i) {
        const QString line = lines.at(i).trimmed();
        const int colon = line.indexOf(QChar(u':'));
        if (colon > 0 && line.left(colon).compare(QStringLiteral("Content-Length"), Qt::CaseInsensitive) == 0)
            contentLength = line.mid(colon + 1).trimmed().toLongLong();
    }
    if (contentLength < 0 || contentLength > kMaxRequestBytes) {
        respond(socket, QStringLiteral("413 Payload Too Large"), QByteArray());
        return;
    }

    const qint64 bodyStart = headerEnd + separatorLength;
    if (buffer.size() < bodyStart + contentLength)
        return; // body incomplete

    const QByteArray body = buffer.mid(static_cast<int>(bodyStart), static_cast<int>(contentLength));
    buffer.remove(0, static_cast<int>(bodyStart + contentLength)); // consumed (deferred waits keep the socket open)

    if (method == QStringLiteral("GET") && path == QStringLiteral("/health")) {
        respond(socket, QStringLiteral("200 OK"),
                QJsonDocument(statusObject()).toJson(QJsonDocument::Compact));
        return;
    }
    if (method != QStringLiteral("POST") || (path != QStringLiteral("/mcp") && path != QStringLiteral("/"))) {
        respond(socket, QStringLiteral("404 Not Found"),
                QJsonDocument(rpcError(QJsonValue::Null, -32600, QStringLiteral("Not found"))).toJson(QJsonDocument::Compact));
        return;
    }

    const QString responseLine = handleLine(QString::fromUtf8(body), socket);
    bool deferredForSocket = false;
    for (const PendingWait &w : m_pendingWaits)
        if (w.socket == socket)
            deferredForSocket = true;
    if (!responseLine.isEmpty())
        respond(socket, QStringLiteral("200 OK"), responseLine.toUtf8());
    else if (!deferredForSocket)
        respond(socket, QStringLiteral("204 No Content"), QByteArray());
    // else: deferred wait_for_pattern — completed later by completePendingWaits().
}

void McpServer::respond(QTcpSocket *socket, const QString &status, const QByteArray &body)
{
    QByteArray response = QStringLiteral("HTTP/1.1 %1\r\n").arg(status).toUtf8();
    if (!body.isEmpty())
        response += "Content-Type: application/json\r\n";
    response += QStringLiteral("Content-Length: %1\r\nConnection: close\r\n\r\n").arg(body.size()).toUtf8();
    response += body;
    socket->write(response);
    socket->disconnectFromHost();
}

} // namespace ioview
