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

