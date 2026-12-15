// SPDX-License-Identifier: MPL-2.0
// IOViewPro — BytePipeTransport implementation.
#include "io/BytePipeTransport.h"

#include "io/AbstractPort.h"

#include <QMutexLocker>

namespace ioview {

BytePipeTransport::BytePipeTransport(QObject *parent)
    : QObject(parent)
{
}

void BytePipeTransport::attach(AbstractPort *port)
{
    detach();
    m_port = port;
    drainRx();
    if (m_port) {
        // Direct connection: runs on the backend reader thread, just queues.
        connect(m_port, &AbstractPort::bytesReceived, this,
                [this](const QByteArray &data, const QString &) { onBytes(data); }, Qt::DirectConnection);
    }
}

void BytePipeTransport::detach()
{
    if (m_port)
        disconnect(m_port, &AbstractPort::bytesReceived, this, nullptr);
    m_port = nullptr;
    drainRx();
}

void BytePipeTransport::onBytes(const QByteArray &data)
{
    QMutexLocker lock(&m_rxMutex);
    m_rxQueue += data;
    m_rxReady.wakeAll();
}

void BytePipeTransport::drainRx()
{
    QMutexLocker lock(&m_rxMutex);
    m_rxQueue.clear();
}

bool BytePipeTransport::writeAll(const QByteArray &data)
{
    if (!m_port || !m_port->isOpen())
        return false;
    qint64 sent = 0;
    while (sent < data.size()) {
        const qint64 n = m_port->write(data.mid(static_cast<int>(sent)));
        if (n <= 0)
            return false;
        sent += n;
    }
    return true;
}

int BytePipeTransport::readSome(QByteArray &out, int maxBytes, int timeoutMs)
{
    if (!m_port)
        return -1;
    QMutexLocker lock(&m_rxMutex);
    if (m_rxQueue.isEmpty())
        m_rxReady.wait(&m_rxMutex, timeoutMs);
    const int n = qMin(maxBytes, m_rxQueue.size());
    out.append(m_rxQueue.left(n));
    m_rxQueue.remove(0, n);
    return n;
}

} // namespace ioview
