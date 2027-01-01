// SPDX-License-Identifier: MPL-2.0
// IOViewPro — Session: owns one port, buffers traffic, reconnects, logs.
#pragma once

#include "core/CaptureTrigger.h"
#include "core/FileLogger.h"
#include "core/TrafficBuffer.h"
#include "core/TrafficEntry.h"
#include "io/AbstractPort.h"

#include <QObject>
#include <QTimer>
#include <QVector>
#include <atomic>

namespace ioview {

/// Owns exactly one AbstractPort and turns its raw signal stream into a
/// UI-friendly batched model plus statistics and an optional TSV log.
///
/// Lifetime: MainWindow creates one Session and swaps the port via setPort().
/// All port signals are safe from worker threads; UI signals always fire on
/// the GUI thread (batchTimer).
class Session : public QObject {
    Q_OBJECT
public:
    explicit Session(QObject *parent = nullptr);

    /// Replace the transport (deletes the previous one). Session must be closed first.
    void setPort(AbstractPort *port);
    AbstractPort *port() const { return m_port; }

    bool isOpen() const;
    QString displayName() const;

    // -- statistics (atomics: readable from any thread) -----------------------
    qint64 rxBytes() const { return m_rxBytes.load(); }
    qint64 txBytes() const { return m_txBytes.load(); }
    qint64 rxPackets() const { return m_rxPackets.load(); }
    qint64 txPackets() const { return m_txPackets.load(); }
    qint64 errors() const { return m_errors.load(); }
    qint64 uptimeMs() const;
    /// Zero all counters (and restart the uptime clock when connected).
    void resetStats();

    TrafficBuffer &buffer() { return m_buffer; }
    /// Capture-state readouts for the statistics panel (thread-safe).
    qint64 bufferedEntries() const { return m_buffer.size(); }
    qint64 bufferedBytes() const { return m_buffer.retainedBytes(); }
    qint64 droppedEntries() const { return m_buffer.droppedCount(); }

    void setAutoReconnect(bool on) { m_autoReconnect = on; }
    bool autoReconnect() const { return m_autoReconnect; }

    // -- logging ----------------------------------------------------------------
    bool startLogging(const QString &path, QString *error = nullptr);
    void stopLogging();
    bool isLogging() const;
    QString logPath() const;

    // -- capture export (ring buffer, not the filtered view) ---------------------
    bool saveCaptureCsv(const QString &path, QString *error = nullptr);
    bool saveCaptureTsv(const QString &path, QString *error = nullptr);
    bool saveCaptureBinary(const QString &path, QString *error = nullptr);
    /// Append a binary capture file's entries to the buffer (view + diff/replay source).
    bool loadCaptureFile(const QString &path, QString *error = nullptr);

    // -- capture triggers ---------------------------------------------------------
    /// Replace trigger rules; empty clears. Matches save binary capture windows.
    void setCaptureTriggers(QVector<CaptureTriggerRule> rules);
    int captureTriggerCount() const { return m_triggers.triggerCount(); }

    // -- replay ---------------------------------------------------------------------
    /// Send captured payloads back to the device at intervalMs pace (0 = all at once).
    bool replayEntries(const QVector<TrafficEntry> &entries, int intervalMs = 0);
    void stopReplay();
    bool isReplaying() const { return m_replaying; }

public slots:
    bool connectPort();
    void disconnectPort();
    /// Transmit bytes; returns false when closed or the write fails.
    bool send(const QByteArray &data);
    void clear();

signals:
    /// Coalesced batch for MonitorView (GUI thread, ~20 Hz max).
    void entriesReady(const QVector<TrafficEntry> &entries);
    void connectionChanged(bool open);
    void statusMessage(const QString &message);
    void statsChanged();

private slots:
    void onPortOpened();
    void onPortClosed();
    void onPortError(const QString &message);
    void onPortBytes(const QByteArray &data, const QString &source);
    void onBatchTimeout();
    void onReconnectTimeout();
    void onReplayTimeout();

private:
    void scheduleReconnect();
    void setStatus(const QString &message);

    AbstractPort *m_port = nullptr;
    TrafficBuffer m_buffer;
    FileLogger m_logger;
    CaptureTriggerEngine m_triggers;
    QTimer m_batchTimer;
    QTimer m_reconnectTimer;
    QTimer m_replayTimer;
    QVector<TrafficEntry> m_replayQueue;
    int m_replayIndex = 0;
    bool m_replaying = false;
    qint64 m_seen = 0; ///< absolute sequence number of the next entry to forward to the UI.
    bool m_autoReconnect = true;
    bool m_manualClose = true;
    int m_reconnectAttempt = 0;
    std::atomic<qint64> m_connectedSinceMs{0}; ///< thread-safe via atomic

    std::atomic<qint64> m_rxBytes{0};
    std::atomic<qint64> m_txBytes{0};
    std::atomic<qint64> m_rxPackets{0};
    std::atomic<qint64> m_txPackets{0};
    std::atomic<qint64> m_errors{0};
    std::atomic<int> m_portErrorEvents{0}; ///< errorOccurred() signals to dedupe send() failures
};

} // namespace ioview
