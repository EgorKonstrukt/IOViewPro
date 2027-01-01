// SPDX-License-Identifier: MPL-2.0
#include "io/UdpBackend.h"

#include <QHostInfo>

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
    if (m_open || m_lookupPending)
        return true;
    const QString host = m_settings.remoteHost.trimmed();
    if (host.isEmpty()) {
        emit errorOccurred(tr("Remote host is empty."));
        return false;
    }
    if (!m_socket.bind(m_settings.localPort, QUdpSocket::ShareAddress)) {
        emit errorOccurred(tr("Cannot bind UDP port %1: %2").arg(m_settings.localPort).arg(m_socket.errorString()));
        return false;
    }
    m_remote = QHostAddress(host);
    if (!m_remote.isNull()) {
        m_open = true;
        emit opened();
        return true;
    }
    // Host name ("localhost", "esp32.local"): resolve asynchronously so the
    // GUI thread never blocks on DNS. opened() follows resolution; writes
    // while the lookup is pending report it.
    m_lookupPending = true;
    const quint64 gen = ++m_lookupGeneration;
    m_lookupId = QHostInfo::lookupHost(host, this, [this, gen](const QHostInfo &info) {
        if (!m_lookupPending || gen != m_lookupGeneration)
            return;
        m_lookupPending = false;
        m_lookupId = -1;
        const auto addresses = info.addresses();
        QHostAddress resolved;
        // Prefer IPv4 when the host resolves to both families.
        for (const QHostAddress &a : addresses) {
            if (a.protocol() == QAbstractSocket::IPv4Protocol) {
                resolved = a;
                break;
            }
        }
        if (resolved.isNull() && !addresses.isEmpty())
            resolved = addresses.constFirst();
        if (resolved.isNull()) {
            m_socket.close();
            emit errorOccurred(tr("Cannot resolve %1: %2").arg(m_settings.remoteHost, info.errorString()));
            return;
        }
        m_remote = resolved;
        m_open = true;
        emit opened();
    });
    return true;
}

void UdpBackend::close()
{
    if (m_lookupPending) {
        ++m_lookupGeneration; // invalidate any already-queued callback
        QHostInfo::abortHostLookup(m_lookupId);
        m_lookupPending = false;
        m_lookupId = -1;
        m_socket.close();
    }
    if (!m_open)
        return;
    m_open = false;
    m_socket.close();
    emit closed();
}

qint64 UdpBackend::write(const QByteArray &data)
{
    if (!m_open) {
        if (m_lookupPending)
            emit errorOccurred(tr("Remote host %1 is not resolved yet.").arg(m_settings.remoteHost));
        return -1;
    }
    const qint64 n = m_socket.writeDatagram(data, m_remote, m_settings.remotePort);
    if (n < 0)
        emit errorOccurred(m_socket.errorString());
    else
        emit bytesWritten(n);
    return n;
}

void UdpBackend::onReadyRead()
{
    if (!m_open)
        return;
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
