// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP (Model Context Protocol) server for LLM clients.
//
// Streamable-HTTP flavoured JSON-RPC 2.0 endpoint bound to 127.0.0.1 only:
// initialize / ping / tools/list / tools/call. The server is opt-in (see
// SettingsStore::mcpEnabled) because tools can drive a real port.
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QTcpServer>

class QTcpSocket;

namespace ioview {

class Session;

class McpServer : public QObject {
    Q_OBJECT
public:
    explicit McpServer(Session *session, QObject *parent = nullptr);

    /// Listen on 127.0.0.1:port (0 = OS-assigned ephemeral port).
    bool start(quint16 port = 4721, QString *error = nullptr);
    void stop();
    bool isListening() const;
    quint16 port() const; ///< Actual bound port, 0 when not listening.
    QString endpoint() const; ///< e.g. http://127.0.0.1:4721/mcp

    /// Handle one decoded JSON-RPC request object. Notifications (no "id")
    /// return an empty object and must not be answered. Exposed for tests.
    QJsonObject handleRequest(const QJsonObject &request);

signals:
    void statusChanged(bool listening, quint16 port);

private slots:
    void onNewConnection();
    void onSocketReadyRead(QTcpSocket *socket);
    void onSocketDisconnected(QTcpSocket *socket);

private:
    QJsonObject handleSingle(const QJsonObject &request, bool *isNotification) const;
    QJsonObject makeToolsList() const;
    QJsonObject callTool(const QString &name, const QJsonObject &args, bool *ok, QString *error) const;
    QJsonObject statusObject() const;
    QJsonObject statsObject() const;
    static QJsonObject toolErrorResult(const QString &message);
    static QJsonObject toolResult(const QJsonObject &structured);

    void processBuffer(QTcpSocket *socket);
    static void respond(QTcpSocket *socket, const QString &status, const QByteArray &body);

    Session *m_session = nullptr;
    QTcpServer m_server;
    QMap<QTcpSocket *, QByteArray> m_buffers;
};

} // namespace ioview
