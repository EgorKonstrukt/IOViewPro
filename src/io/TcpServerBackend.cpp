// SPDX-License-Identifier: MIT
#include "io/TcpServerBackend.h"

namespace ioview {

TcpServerBackend::TcpServerBackend(TcpServerSettings settings, QObject *parent)
    : AbstractPort(parent)
    , m_settings(settings)
{
    connect(&m_server, &QTcpServer::newConnection, this, &TcpServerBackend::onNewConnection);
}

QString TcpServerBackend::displayName() const
{
    return QStringLiteral("TCP server :%1").arg(m_settings.listenPort);
}

bool TcpServerBackend::isOpen() const
{
    return m_server.isListening();
}

QString TcpServerBackend::extraStatus() const
{
    return tr("%n client(s)", nullptr, m_clients.size());
}

bool TcpServerBackend::open()
{
    if (isOpen())
        return true;
    if (!m_server.listen(QHostAddress::Any, m_settings.listenPort)) {
        emit errorOccurred(tr("Cannot listen on port %1: %2").arg(m_settings.listenPort).arg(m_server.errorString()));
        return false;
    }
    emit opened();
    return true;
}

void TcpServerBackend::close()
{
    const bool was = isOpen() || !m_clients.isEmpty();
    qDeleteAll(m_clients);
    m_clients.clear();
    m_server.close();
    if (was)
        emit closed();
}

qint64 TcpServerBackend::write(const QByteArray &data)
{
    if (m_clients.isEmpty())
        return -1;
    qint64 total = 0;
    for (QTcpSocket *c : m_clients) {
        const qint64 n = c->write(data);
        if (n > 0)
            total += n;
    }
    emit bytesWritten(total);
    return total;
}

void TcpServerBackend::onNewConnection()
{
    while (m_server.hasPendingConnections()) {
        QTcpSocket *client = m_server.nextPendingConnection();
        if (m_clients.size() >= m_settings.maxClients) {
            // Rejected clients must learn why: emit errorOccurred before dropping them.
            emit errorOccurred(tr("Connection from %1:%2 rejected: client limit (%3) reached")
                                   .arg(client->peerAddress().toString())
                                   .arg(client->peerPort())
                                   .arg(m_settings.maxClients));
            client->disconnectFromHost();
            client->deleteLater();
            continue;
        }
        m_clients.push_back(client);
        const QString peer = QStringLiteral("%1:%2").arg(client->peerAddress().toString()).arg(client->peerPort());
        connect(client, &QTcpSocket::readyRead, this, [this, client, peer] {
            const QByteArray chunk = client->readAll();
            if (!chunk.isEmpty())
                emit bytesReceived(chunk, peer);
        });
        connect(client, &QTcpSocket::disconnected, this, [this, client] {
            m_clients.removeAll(client);
            client->deleteLater();
        });
    }
}

} // namespace ioview
