// SPDX-License-Identifier: MPL-2.0
#include "core/McpServer.h"

#include "core/Session.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTcpSocket>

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
    if (!m_session) {
        *ok = false;
        *error = QStringLiteral("No session configured.");
        return QJsonObject{};
    }
    bool handled = false;
    QJsonObject result = callConnectionTool(name, args, &handled, ok, error);
    if (handled)
        return result;
    result = callDataTool(name, args, &handled, ok, error);
    if (handled)
        return result;
    result = callSerialLineTool(name, args, &handled, ok, error);
    if (handled)
        return result;
    result = callSessionTool(name, args, &handled, ok, error);
    if (handled)
        return result;
    *ok = false;
    *error = QStringLiteral("unknown tool: %1").arg(name);
    return QJsonObject{};
}

} // namespace ioview

