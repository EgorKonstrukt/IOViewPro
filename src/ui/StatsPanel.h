// SPDX-License-Identifier: MPL-2.0
// IOViewPro — StatsPanel: RX/TX counters, rates, uptime, error count.
#pragma once

#include <QWidget>

class QLabel;
class QTimer;

namespace ioview {

class RateChart;
class Session;

/// Compact statistics dock: totals, rates, ring-buffer occupancy/drops,
/// session uptime and errors. Polls Session on a 500 ms timer — no per-byte
/// signal traffic.
class StatsPanel : public QWidget {
    Q_OBJECT
public:
    explicit StatsPanel(Session *session, QWidget *parent = nullptr);

private slots:
    void refresh();

private:
    static QString humanBytes(qint64 bytes);

    Session *m_session = nullptr;
    QLabel *m_rxLabel = nullptr;
    QLabel *m_txLabel = nullptr;
    QLabel *m_rateLabel = nullptr;
    QLabel *m_pktLabel = nullptr;
    QLabel *m_bufLabel = nullptr;  ///< Ring-buffer entries / bytes.
    QLabel *m_dropLabel = nullptr; ///< Entries evicted by the ring bound.
    QLabel *m_errLabel = nullptr;
    QLabel *m_upLabel = nullptr;
    RateChart *m_chart = nullptr;
    QTimer *m_timer = nullptr;
    qint64 m_lastRx = 0;
    qint64 m_lastTx = 0;
};

} // namespace ioview
