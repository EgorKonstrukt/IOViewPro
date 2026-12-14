// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP (Model Context Protocol) server for LLM clients.
//
// Streamable-HTTP flavoured JSON-RPC 2.0 endpoint bound to 127.0.0.1 only:
// initialize / ping / tools/list / tools/call. The server is opt-in (see
// SettingsStore::mcpEnabled) because tools can drive a real port.
#pragma once

#include "core/TrafficEntry.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QTcpServer>
#include <QTimer>
#include <QVector>

#include <atomic>
#include <functional>
#include <thread>

class QTcpSocket;

namespace ioview {

class LuaEngine;
class Session;

class McpServer : public QObject {
    Q_OBJECT
public:
    explicit McpServer(Session *session, QObject *parent = nullptr);
    ~McpServer() override;

    /// Listen on 127.0.0.1:port (0 = OS-assigned ephemeral port).
    bool start(quint16 port = 4721, QString *error = nullptr);
    void stop();
    bool isListening() const;
    quint16 port() const; ///< Actual bound port, 0 when not listening.
    QString endpoint() const; ///< e.g. http://127.0.0.1:4721/mcp

    /// Hooks into the GUI's custom controller (set by MainWindow). Without
    /// them the controller tools report that no controller is configured.
    using ControllerLister = std::function<QJsonArray()>;
    using ControllerInvoker = std::function<bool(const QString &, const QString &, QString *)>;
    void setControllerLister(ControllerLister lister) { m_controllerLister = std::move(lister); }
    void setControllerInvoker(ControllerInvoker invoker) { m_controllerInvoker = std::move(invoker); }

    /// Handle one decoded JSON-RPC request object. Notifications (no "id")
    /// return an empty object and must not be answered. Exposed for tests.
    QJsonObject handleRequest(const QJsonObject &request);

    /// Handle one raw JSON-RPC line (stdio transport). Returns the compact
    /// response line, or an empty string for notifications and for deferred
    /// wait_for_pattern calls (answered later). Exposed for tests.
    QString handleLine(const QString &line, QTcpSocket *socket = nullptr);

    /// Serve JSON-RPC lines from stdin on a reader thread (the transport
    /// standard MCP clients launch). Responses are written to stdout by the
    /// main thread. Requires an event loop in the receiving thread.
    bool startStdio();
    void stopStdio();

signals:
    void statusChanged(bool listening, quint16 port);
    void stdioLineReceived(const QString &line);
    void stdioClosed(); ///< stdin reached EOF: the client went away.

private slots:
    void onNewConnection();
    void onSocketReadyRead(QTcpSocket *socket);
    void onSocketDisconnected(QTcpSocket *socket);
    void onStdioLine(const QString &line);

private:
    struct PendingWait {
        QTcpSocket *socket = nullptr; ///< nullptr => stdio transport
        QJsonValue id;
        QString pattern;
        bool regex = false;
        bool caseSensitive = false;
        int limit = 50;
        qint64 deadlineMs = 0;
    };

    QJsonObject handleSingle(const QJsonObject &request, bool *isNotification);
    QJsonObject searchCaptureObject(const QString &pattern, bool useRegex, bool caseSensitive, int limit,
                                    qint64 *totalOut = nullptr) const;
    void completePendingWaits(const QVector<TrafficEntry> *newEntries);
    void checkWaitDeadlines();
    QJsonObject makeToolsList() const;
    /// Capture-analysis tool definitions (appended by makeToolsList).
    void appendCaptureTools(QJsonArray &tools) const;
    /// Lua automation tool definitions (appended by makeToolsList).
    void appendAutomationTools(QJsonArray &tools) const;
    /// Lazily created Lua engine bound to this server's session.
    LuaEngine *luaEngine() const;
    QJsonObject callTool(const QString &name, const QJsonObject &args, bool *ok, QString *error) const;
    // Tool groups, chained by callTool: each sets *handled when the name is its own.
    QJsonObject callConnectionTool(const QString &name, const QJsonObject &args, bool *handled, bool *ok,
                                   QString *error) const;
    QJsonObject callDataTool(const QString &name, const QJsonObject &args, bool *handled, bool *ok,
                             QString *error) const;
    QJsonObject callLuaTool(const QString &name, const QJsonObject &args, bool *handled, bool *ok,
                            QString *error) const;
    QJsonObject callSerialLineTool(const QString &name, const QJsonObject &args, bool *handled, bool *ok,
                                   QString *error) const;
    QJsonObject callSessionTool(const QString &name, const QJsonObject &args, bool *handled, bool *ok,
                                QString *error) const;
    QJsonObject statusObject() const;
    QJsonObject statsObject() const;
    static QJsonObject toolErrorResult(const QString &message);
    static QJsonObject toolResult(const QJsonObject &structured);

    void processBuffer(QTcpSocket *socket);
    static void respond(QTcpSocket *socket, const QString &status, const QByteArray &body);
    void stdioReaderLoop();
    static void writeStdioLine(const QString &line);

    Session *m_session = nullptr;
    mutable LuaEngine *m_lua = nullptr; ///< Created on first run_lua call.
    ControllerLister m_controllerLister;
    ControllerInvoker m_controllerInvoker;
    QTcpServer m_server;
    QTimer m_waitTimer;
    QVector<PendingWait> m_pendingWaits;
    QTcpSocket *m_activeSocket = nullptr; ///< Socket of the request being handled (HTTP).
    QMap<QTcpSocket *, QByteArray> m_buffers;
    std::thread m_stdioThread;
    std::atomic<bool> m_stdioStop{false};
};

} // namespace ioview
