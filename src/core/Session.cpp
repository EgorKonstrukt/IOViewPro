// SPDX-License-Identifier: MPL-2.0
// IOViewPro — Session implementation.
#include "core/Session.h"

#include "utils/Timestamp.h"

#include <QDateTime>

namespace ioview {

Session::Session(QObject *parent)
    : QObject(parent)
{
    m_batchTimer.setInterval(50);
    m_batchTimer.setSingleShot(false);
    connect(&m_batchTimer, &QTimer::timeout, this, &Session::onBatchTimeout);
    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &Session::onReconnectTimeout);
    m_replayTimer.setSingleShot(false);
    connect(&m_replayTimer, &QTimer::timeout, this, &Session::onReplayTimeout);
    m_triggers.setCallback([this](const QString &, const QString &error) {
        if (!error.isEmpty())
            setStatus(tr("Capture trigger failed: %1").arg(error));
    });
}

void Session::setCaptureTriggers(QVector<CaptureTriggerRule> rules)
{
    m_triggers.setRules(std::move(rules));
    m_triggers.reset();
}

bool Session::replayEntries(const QVector<TrafficEntry> &entries, int intervalMs)
{
    if (!isOpen() || entries.isEmpty())
        return false;
    stopReplay();
    m_replayQueue = entries;
    m_replayIndex = 0;
    m_replaying = true;
    if (intervalMs <= 0) {
        while (m_replayIndex < m_replayQueue.size()) {
            if (!send(m_replayQueue[m_replayIndex++].payload)) {
                stopReplay();
                return false;
            }
        }
        m_replaying = false;
        m_replayQueue.clear();
        return true;
    }
    m_replayTimer.setInterval(intervalMs);
    onReplayTimeout(); // first entry now, the rest paced
    if (m_replaying)
        m_replayTimer.start();
    return true;
}

void Session::stopReplay()
{
    m_replayTimer.stop();
    m_replaying = false;
    m_replayQueue.clear();
    m_replayIndex = 0;
}

void Session::onReplayTimeout()
{
    if (!m_replaying || m_replayIndex >= m_replayQueue.size() || !isOpen()) {
        stopReplay();
        return;
    }
    if (!send(m_replayQueue[m_replayIndex++].payload)) {
        stopReplay();
        return;
    }
    if (m_replayIndex >= m_replayQueue.size())
        stopReplay();
}

void Session::setPort(AbstractPort *port)
{
    // Swapping the transport is deliberate: never let the close of the old
    // port arm the auto-reconnect timer for the new one.
    m_manualClose = true;
    m_reconnectTimer.stop();
    if (m_port)
        m_port->close(); // also cancels an in-flight asynchronous connect
    if (m_port)
        m_port->deleteLater();
    m_port = port;
    if (m_port) {
        m_port->setParent(this);
        connect(m_port, &AbstractPort::opened, this, &Session::onPortOpened);
        connect(m_port, &AbstractPort::closed, this, &Session::onPortClosed);
        connect(m_port, &AbstractPort::errorOccurred, this, &Session::onPortError);
        connect(m_port, &AbstractPort::bytesReceived, this, &Session::onPortBytes);
        connect(m_port, &AbstractPort::bytesWritten, this, [this](qint64) { emit statsChanged(); });
    }
    m_seen = 0;
    m_buffer.clear();
}

bool Session::isOpen() const
{
    return m_port && m_port->isOpen();
}

QString Session::displayName() const
{
    return m_port ? m_port->displayName() : tr("No port");
}

qint64 Session::uptimeMs() const
{
    const qint64 since = m_connectedSinceMs.load(); // atomic read for thread-safe stats
    if (!isOpen() || since == 0)
        return 0;
    return QDateTime::currentMSecsSinceEpoch() - since;
}

void Session::resetStats()
{
    m_rxBytes.store(0);
    m_txBytes.store(0);
    m_rxPackets.store(0);
    m_txPackets.store(0);
    m_errors.store(0);
    m_connectedSinceMs.store(isOpen() ? QDateTime::currentMSecsSinceEpoch() : 0);
    emit statsChanged();
}

bool Session::connectPort()
{
    if (!m_port) {
        setStatus(tr("No port configured."));
        return false;
    }
    m_manualClose = false;
    m_reconnectAttempt = 0;
    m_reconnectTimer.stop();
    if (m_port->isOpen())
        return true;
    return m_port->open(); // result signalled via opened()/errorOccurred()
}

void Session::disconnectPort()
{
    m_manualClose = true;
    m_reconnectTimer.stop();
    if (m_port)
        m_port->close(); // also cancels an in-flight asynchronous connect
}

bool Session::send(const QByteArray &data)
{
    if (!isOpen() || data.isEmpty())
        return false;
    const qint64 n = m_port->write(data);
    if (n < 0) {
        m_errors.fetch_add(1);
        emit statsChanged();
        return false;
    }
    if (n == 0)
        return false; // nothing accepted: no empty TX entry, no fake packet count
    m_txBytes.fetch_add(n);
    m_txPackets.fetch_add(1);
    TrafficEntry e;
    e.direction = Direction::Tx;
    e.payload = data.left(static_cast<int>(n));
    e.source = m_port->displayName();
    m_buffer.append(e);
    if (m_logger.isOpen())
        m_logger.log(formatDateTime(e.timestamp), QChar(u'T'), e.source, e.payload);
    m_triggers.feed(e);
    emit statsChanged();
    return true;
}

void Session::clear()
{
    m_buffer.clear();
    m_seen = 0;
}

bool Session::startLogging(const QString &path, QString *error)
{
    return m_logger.open(path, 10 * 1024 * 1024, error);
}

void Session::stopLogging()
{
    m_logger.close();
}

bool Session::isLogging() const
{
    return m_logger.isOpen();
}

QString Session::logPath() const
{
    return m_logger.path();
}


void Session::onPortOpened()
{
    m_connectedSinceMs.store(QDateTime::currentMSecsSinceEpoch()); // atomic store for thread-safe stats
    m_reconnectAttempt = 0;
    m_reconnectTimer.stop();
    m_batchTimer.start();
    setStatus(tr("Connected: %1").arg(displayName()));
    emit connectionChanged(true);
}

void Session::onPortClosed()
{
    stopReplay();
    m_batchTimer.stop();
    onBatchTimeout(); // flush trailing bytes before announcing the close
    setStatus(tr("Disconnected."));
    emit connectionChanged(false);
    emit statsChanged();
    if (!m_manualClose && m_autoReconnect)
        scheduleReconnect();
}

void Session::onPortError(const QString &message)
{
    m_errors.fetch_add(1);
    setStatus(message);
    emit statsChanged();
}

void Session::onPortBytes(const QByteArray &data, const QString &source)
{
    if (data.isEmpty())
        return;
    m_rxBytes.fetch_add(data.size());
    m_rxPackets.fetch_add(1);
    TrafficEntry e;
    e.direction = Direction::Rx;
    e.payload = data;
    e.source = source.isEmpty() && m_port ? m_port->displayName() : source;
    m_buffer.append(e);
    if (m_logger.isOpen())
        m_logger.log(formatDateTime(e.timestamp), QChar(u'R'), e.source, e.payload);
    m_triggers.feed(e);
    emit statsChanged();
}

void Session::onBatchTimeout()
{
    // Absolute sequence numbers: if the ring dropped entries between two
    // snapshots, firstIndex jumps forward instead of silently skipping the
    // newest entries (the old relative-index scheme lost them).
    const TrafficBuffer::AbsoluteSnapshot snap = m_buffer.snapshotFrom(m_seen);
    if (snap.entries.isEmpty()) {
        m_seen = qMax(m_seen, snap.firstIndex);
        return;
    }
    m_seen = snap.firstIndex + snap.entries.size();
    emit entriesReady(snap.entries);
}

void Session::onReconnectTimeout()
{
    if (m_manualClose || !m_autoReconnect || !m_port || m_port->isOpen())
        return;
    ++m_reconnectAttempt;
    setStatus(tr("Reconnecting… (attempt %1)").arg(m_reconnectAttempt));
    if (!m_port->open())
        scheduleReconnect(); // back off again; error text already published
}

void Session::scheduleReconnect()
{
    // 1s, 2s, 5s, then 10s ceiling — persistent but polite.
    int delayMs = 1000;
    if (m_reconnectAttempt == 1)
        delayMs = 2000;
    else if (m_reconnectAttempt == 2)
        delayMs = 5000;
    else if (m_reconnectAttempt >= 3)
        delayMs = 10000;
    m_reconnectTimer.start(delayMs);
}

void Session::setStatus(const QString &message)
{
    emit statusMessage(message);
}

} // namespace ioview
