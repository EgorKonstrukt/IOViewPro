// SPDX-License-Identifier: MPL-2.0
// IOViewPro — EspSerialTransport implementation.
#include "io/EspSerialTransport.h"

#include "io/SerialPortBackend.h"

#include <QMutexLocker>

namespace ioview {

EspSerialTransport::EspSerialTransport(QObject *parent)
    : QObject(parent)
{
}

EspSerialTransport::~EspSerialTransport()
{
    close();
}

bool EspSerialTransport::open(const SerialSettings &settings, QString *error)
{
    close();
    m_settings = settings;
    drainRx();
    m_backend = new SerialPortBackend(settings, this);
    // Direct connection: runs on the backend reader thread, just queues bytes.
    connect(m_backend, &AbstractPort::bytesReceived, this,
            [this](const QByteArray &data, const QString &) { onBytes(data); }, Qt::DirectConnection);
    if (!m_backend->open()) {
        if (error)
            *error = m_backend->extraStatus();
        delete m_backend;
        m_backend = nullptr;
        return false;
    }
    return true;
}

void EspSerialTransport::close()
{
    if (m_backend) {
        m_backend->close();
        delete m_backend;
        m_backend = nullptr;
    }
    drainRx();
}

void EspSerialTransport::onBytes(const QByteArray &data)
{
    QMutexLocker lock(&m_rxMutex);
    m_rxQueue += data;
    m_rxReady.wakeAll();
}

void EspSerialTransport::drainRx()
{
    QMutexLocker lock(&m_rxMutex);
    m_rxQueue.clear();
}

bool EspSerialTransport::writeAll(const QByteArray &data)
{
    if (!m_backend)
        return false;
    qint64 sent = 0;
    while (sent < data.size()) {
        const qint64 n = m_backend->write(data.mid(static_cast<int>(sent)));
        if (n <= 0)
            return false;
        sent += n;
    }
    return true;
}

int EspSerialTransport::readSome(QByteArray &out, int maxBytes, int timeoutMs)
{
    if (!m_backend)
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
