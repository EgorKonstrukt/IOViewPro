// SPDX-License-Identifier: MPL-2.0
#include "ui/StatsPanel.h"

#include "core/CaptureAnalysis.h"
#include "core/Session.h"
#include "ui/RateChart.h"

#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

namespace ioview {

StatsPanel::StatsPanel(Session *session, QWidget *parent)
    : QWidget(parent)
    , m_session(session)
{
    auto *form = new QFormLayout(this);
    form->setContentsMargins(4, 4, 4, 4);
    m_rxLabel = new QLabel(QStringLiteral("—"), this);
    m_txLabel = new QLabel(QStringLiteral("—"), this);
    m_rateLabel = new QLabel(QStringLiteral("—"), this);
    m_pktLabel = new QLabel(QStringLiteral("—"), this);
    m_bufLabel = new QLabel(QStringLiteral("—"), this);
    m_dropLabel = new QLabel(QStringLiteral("—"), this);
    m_errLabel = new QLabel(QStringLiteral("—"), this);
    m_upLabel = new QLabel(QStringLiteral("—"), this);
    for (QLabel *l : {m_rxLabel, m_txLabel, m_rateLabel, m_pktLabel, m_bufLabel, m_dropLabel, m_errLabel, m_upLabel})
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(tr("Received"), m_rxLabel);
    form->addRow(tr("Sent"), m_txLabel);
    form->addRow(tr("Rate RX/TX"), m_rateLabel);
    form->addRow(tr("Packets RX/TX"), m_pktLabel);
    form->addRow(tr("Buffered"), m_bufLabel);
    form->addRow(tr("Dropped"), m_dropLabel);
    form->addRow(tr("Errors"), m_errLabel);
    form->addRow(tr("Uptime"), m_upLabel);

    m_chart = new RateChart(this);
    form->addRow(tr("Rate (1 s)"), m_chart);

    auto *resetBtn = new QPushButton(tr("Reset counters"), this);
    resetBtn->setToolTip(tr("Zero RX/TX counters and restart uptime (capture buffer is kept)"));
    connect(resetBtn, &QPushButton::clicked, this, [this] {
        if (m_session) {
            m_session->resetStats();
            m_lastRx = 0;
            m_lastTx = 0;
            refresh();
        }
    });
    form->addRow(QString(), resetBtn);

    m_timer = new QTimer(this);
    m_timer->setInterval(500);
    connect(m_timer, &QTimer::timeout, this, &StatsPanel::refresh);
    if (m_session) {
        m_lastRx = m_session->rxBytes();
        m_lastTx = m_session->txBytes();
    }
    m_timer->start();
    refresh();
}

QString StatsPanel::humanBytes(qint64 bytes)
{
    if (bytes < 1024)
        return tr("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return tr("%1 KiB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024 * 1024)
        return tr("%1 MiB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 2);
    return tr("%1 GiB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

void StatsPanel::refresh()
{
    if (!m_session)
        return;
    const qint64 rx = m_session->rxBytes();
    const qint64 tx = m_session->txBytes();
    m_rxLabel->setText(humanBytes(rx));
    m_txLabel->setText(humanBytes(tx));
    // Rates over the 500 ms poll window, smoothed to B/s (clamped: a counter
    // reset must not render as a negative rate).
    const qint64 rxRate = qMax<qint64>(0, (rx - m_lastRx) * 2);
    const qint64 txRate = qMax<qint64>(0, (tx - m_lastTx) * 2);
    m_lastRx = rx;
    m_lastTx = tx;
    m_rateLabel->setText(tr("%1/s / %2/s").arg(humanBytes(rxRate), humanBytes(txRate)));
    m_pktLabel->setText(tr("%1 / %2").arg(m_session->rxPackets()).arg(m_session->txPackets()));
    // Ring-buffer state: "Dropped" > 0 means the capture was lossy (oldest entries evicted).
    m_bufLabel->setText(tr("%1 entries / %2").arg(m_session->bufferedEntries()).arg(humanBytes(m_session->bufferedBytes())));
    // Rate chart: last 60 one-second buckets from the retained buffer.
    {
        QVector<RateBucket> buckets = trafficRate(m_session->buffer().snapshotFrom(0).entries, 1000);
        if (buckets.size() > 60)
            buckets = buckets.mid(buckets.size() - 60);
        m_chart->setBuckets(buckets);
    }
    m_dropLabel->setText(QString::number(m_session->droppedEntries()));
    m_errLabel->setText(QString::number(m_session->errors()));
    const qint64 up = m_session->uptimeMs() / 1000;
    m_upLabel->setText(m_session->isOpen() ? tr("%1:%2:%3").arg(up / 3600, 2, 10, QChar(u'0')).arg((up / 60) % 60, 2, 10, QChar(u'0')).arg(up % 60, 2, 10, QChar(u'0')) : tr("—"));
}

} // namespace ioview
