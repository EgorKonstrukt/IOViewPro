// SPDX-License-Identifier: MIT
#include "io/TcpClientBackend.h"

namespace ioview {

TcpClientBackend::TcpClientBackend(TcpClientSettings settings, QObject *parent)
    : AbstractPort(parent)
    , m_settings(settings)
{
    connect(&m_socket, &QTcpSocket::readyRead, this, &TcpClientBackend::onReadyRead);
    connect(&m_socket, &QTcpSocket::disconnected, this, [this] { emit closed(); });
    connect(&m_socket, &QTcpSocket::errorOccurred, this, &TcpClientBackend::onError);
}

QString TcpClientBackend::displayName() const
{
    return QStringLiteral("TCP %1:%2").arg(m_settings.host).arg(m_settings.port);
}

bool TcpClientBackend::isOpen() const
{
    return m_socket.state() == QAbstractSocket::ConnectedState;
}

bool TcpClientBackend::open()
{
    if (isOpen())
        return true;
    m_socket.connectToHost(m_settings.host, m_settings.port);
    if (!m_socket.waitForConnected(m_settings.timeoutMs)) {
        emit errorOccurred(tr("TCP connect to %1 failed: %2").arg(displayName(), m_socket.errorString()));
        return false;
    }
    emit opened();
    return true;
}

void TcpClientBackend::close()
{
    const bool was = isOpen();
    m_socket.disconnectFromHost();
    if (m_socket.state() != QAbstractSocket::UnconnectedState)
        m_socket.waitForDisconnected(1000);
    if (was)
        emit closed();
}

qint64 TcpClientBackend::write(const QByteArray &data)
{
    if (!isOpen())
        return -1;
    const qint64 n = m_socket.write(data);
    if (n < 0)
        emit errorOccurred(m_socket.errorString());
    else
        emit bytesWritten(n);
    return n;
}

void TcpClientBackend::onReadyRead()
{
    const QByteArray chunk = m_socket.readAll();
    if (!chunk.isEmpty())
        emit bytesReceived(chunk, displayName());
}

void TcpClientBackend::onError(QAbstractSocket::SocketError code)
{
    Q_UNUSED(code);
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        emit errorOccurred(m_socket.errorString());
}

} // namespace ioview
