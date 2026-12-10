// SPDX-License-Identifier: MIT
#include "io/UdpBackend.h"

namespace ioview {

UdpBackend::UdpBackend(UdpSettings settings, QObject *parent)
    : AbstractPort(parent)
    , m_settings(settings)
{
    connect(&m_socket, &QUdpSocket::readyRead, this, &UdpBackend::onReadyRead);
}

QString UdpBackend::displayName() const
{
    return QStringLiteral("UDP :%1 -> %2:%3")
        .arg(m_settings.localPort)
        .arg(m_settings.remoteHost)
        .arg(m_settings.remotePort);
}

bool UdpBackend::isOpen() const
{
    return m_open;
}

bool UdpBackend::open()
{
    if (m_open)
        return true;
    if (!m_socket.bind(m_settings.localPort, QUdpSocket::ShareAddress)) {
        emit errorOccurred(tr("Cannot bind UDP port %1: %2").arg(m_settings.localPort).arg(m_socket.errorString()));
        return false;
    }
    m_open = true;
    emit opened();
    return true;
}

void UdpBackend::close()
{
    if (!m_open)
        return;
    m_open = false;
    m_socket.close();
    emit closed();
}

qint64 UdpBackend::write(const QByteArray &data)
{
    if (!m_open)
        return -1;
    const qint64 n = m_socket.writeDatagram(data, QHostAddress(m_settings.remoteHost), m_settings.remotePort);
    if (n < 0)
        emit errorOccurred(m_socket.errorString());
    else
        emit bytesWritten(n);
    return n;
}

void UdpBackend::onReadyRead()
{
    while (m_socket.hasPendingDatagrams()) {
        QByteArray buf;
        buf.resize(static_cast<int>(m_socket.pendingDatagramSize()));
        QHostAddress sender;
        quint16 senderPort = 0;
        const qint64 n = m_socket.readDatagram(buf.data(), buf.size(), &sender, &senderPort);
        if (n < 0) {
            emit errorOccurred(m_socket.errorString());
            continue;
        }
        // Shrink buf to the datagram's actual length so trailing garbage isn't emitted.
        buf.resize(static_cast<int>(n));
        const QString src = QStringLiteral("%1:%2").arg(sender.toString()).arg(senderPort);
        emit bytesReceived(buf, src);
    }
}

} // namespace ioview
