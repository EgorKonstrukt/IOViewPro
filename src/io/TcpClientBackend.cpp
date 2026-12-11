// SPDX-License-Identifier: MPL-2.0
#include "io/TcpClientBackend.h"

namespace ioview {

TcpClientBackend::TcpClientBackend(TcpClientSettings settings, QObject *parent)
    : AbstractPort(parent)
    , m_settings(settings)
{
    connect(&m_socket, &QTcpSocket::readyRead, this, &TcpClientBackend::onReadyRead);
    connect(&m_socket, &QTcpSocket::connected, this, &TcpClientBackend::onConnected);
    // A remote close emits closed() exactly once: the flag is cleared here.
    connect(&m_socket, &QTcpSocket::disconnected, this, [this] {
        if (!m_openedEmitted)
            return;
        m_openedEmitted = false;
        emit closed();
    });
    connect(&m_socket, &QTcpSocket::errorOccurred, this, &TcpClientBackend::onError);
    m_connectTimer.setSingleShot(true);
    connect(&m_connectTimer, &QTimer::timeout, this, &TcpClientBackend::onConnectTimeout);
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
    if (m_pending)
        return true; // already connecting; the attempt reports via signals
    m_pending = true;
    abortQuietly(); // discard any half-open state from a previous attempt
    m_socket.connectToHost(m_settings.host, m_settings.port);
    if (m_settings.timeoutMs > 0)
        m_connectTimer.start(m_settings.timeoutMs);
    // opened()/errorOccurred() follow asynchronously.
    return true;
}

void TcpClientBackend::close()
{
    m_connectTimer.stop();
    m_pending = false;
    const bool wasOpen = m_openedEmitted;
    m_openedEmitted = false;
    abortQuietly(); // immediate: never wait for the network on the GUI thread
    if (wasOpen)
        emit closed();
}

void TcpClientBackend::abortQuietly()
{
    // abort() can emit errorOccurred(OperationError); a deliberate close is
    // not an error the user should see.
    m_closing = true;
    m_socket.abort();
    m_closing = false;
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

void TcpClientBackend::onConnected()
{
    m_connectTimer.stop();
    if (!m_pending)
        return; // late signal after close()
    m_pending = false;
    m_openedEmitted = true;
    emit opened();
}

void TcpClientBackend::onConnectTimeout()
{
    if (!m_pending)
        return;
    m_pending = false;
    abortQuietly();
    emit errorOccurred(tr("TCP connect to %1 timed out after %2 ms").arg(displayName()).arg(m_settings.timeoutMs));
}

void TcpClientBackend::onError(QAbstractSocket::SocketError code)
{
    Q_UNUSED(code);
    if (m_closing)
        return;
    if (m_pending) {
        // Failure of the in-flight attempt: report once, no closed() (the port
        // was never opened, matching the serial backend's contract).
        m_pending = false;
        m_connectTimer.stop();
        emit errorOccurred(tr("TCP connect to %1 failed: %2").arg(displayName(), m_socket.errorString()));
        return;
    }
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        emit errorOccurred(m_socket.errorString());
}

} // namespace ioview
