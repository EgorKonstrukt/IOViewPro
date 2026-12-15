// SPDX-License-Identifier: MPL-2.0
// IOViewPro — RateChart implementation.
#include "ui/RateChart.h"

#include "ui/Palette.h"

#include <QPainter>

namespace ioview {

RateChart::RateChart(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(90);
    setToolTip(tr("Traffic rate: RX up (green), TX down (blue), 1 s buckets"));
}

void RateChart::setBuckets(QVector<RateBucket> buckets)
{
    m_buckets = std::move(buckets);
    update();
}

void RateChart::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette().color(QPalette::Base));
    if (m_buckets.isEmpty()) {
        painter.setPen(palette::kMutedText);
        painter.drawText(rect(), Qt::AlignCenter, tr("No traffic yet"));
        return;
    }
    qint64 peak = 1;
    for (const RateBucket &b : m_buckets)
        peak = qMax(peak, qMax(b.rxBytes, b.txBytes));

    const int w = width();
    const int h = height();
    const int mid = h / 2;
    const double slot = static_cast<double>(w) / static_cast<double>(m_buckets.size());
    const int barW = qMax(1, static_cast<int>(slot) - 1);
    painter.setPen(Qt::NoPen);
    for (int i = 0; i < m_buckets.size(); ++i) {
        const RateBucket &b = m_buckets[i];
        const int x = static_cast<int>(i * slot);
        const int rxH = static_cast<int>(static_cast<double>(mid - 2) * b.rxBytes / peak);
        const int txH = static_cast<int>(static_cast<double>(h - mid - 2) * b.txBytes / peak);
        painter.fillRect(x, mid - rxH, barW, rxH, palette::kRx);
        painter.fillRect(x, mid + 1, barW, txH, palette::kTx);
    }
    painter.setPen(palette::kBorder);
    painter.drawLine(0, mid, w, mid);
}

} // namespace ioview
