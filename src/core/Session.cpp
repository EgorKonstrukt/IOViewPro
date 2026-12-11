// SPDX-License-Identifier: MPL-2.0
// IOViewPro — Session implementation.
#include "core/Session.h"

#include "utils/HexCodec.h"
#include "utils/Timestamp.h"

#include <QDateTime>
#include <QFile>

namespace ioview {

namespace {

QString csvField(const QString &value)
{
    if (value.contains(QChar(u',')) || value.contains(QChar(u'"')) || value.contains(QChar(u'\n'))
        || value.contains(QChar(u'\r')))
        return QChar(u'"') + QString(value).replace(QChar(u'"'), QStringLiteral("\"\"")) + QChar(u'"');
    return value;
}

bool writeTextFile(const QString &path, const QString &content, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) { // binary: keep our \n line endings verbatim
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray bytes = content.toUtf8();
    if (file.write(bytes) != bytes.size()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

} // namespace

Session::Session(QObject *parent)
    : QObject(parent)
{
    m_batchTimer.setInterval(50);
    m_batchTimer.setSingleShot(false);
    connect(&m_batchTimer, &QTimer::timeout, this, &Session::onBatchTimeout);
    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &Session::onReconnectTimeout);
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

bool Session::saveCaptureCsv(const QString &path, QString *error)
{
    QString out = QStringLiteral("timestamp,direction,source,hex,text\n");
    for (const TrafficEntry &e : m_buffer.snapshotFrom(0).entries) {
        const QStringList fields = {formatDateTime(e.timestamp),
                                    e.isRx() ? QStringLiteral("R") : QStringLiteral("T"), e.source,
                                    HexCodec::toSpacedHex(e.payload), QString::fromLatin1(e.payload)};
        QStringList escaped;
        for (const QString &f : fields)
            escaped.append(csvField(f));
        out += escaped.join(QChar(u',')) + QChar(u'\n');
    }
    return writeTextFile(path, out, error);
}

bool Session::saveCaptureTsv(const QString &path, QString *error)
{
    QString out = QStringLiteral("# IOViewPro session log\n# timestamp\tdir\tsource\thex\n");
    for (const TrafficEntry &e : m_buffer.snapshotFrom(0).entries) {
        QString source = e.source;
        source.replace(QChar(u'\t'), QChar(u' '));
        source.replace(QChar(u'\n'), QChar(u' '));
        source.replace(QChar(u'\r'), QChar(u' '));
        out += formatDateTime(e.timestamp) + QChar(u'\t') + (e.isRx() ? QChar(u'R') : QChar(u'T'))
            + QChar(u'\t') + source + QChar(u'\t') + HexCodec::toSpacedHex(e.payload) + QChar(u'\n');
    }
    return writeTextFile(path, out, error);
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
