// SPDX-License-Identifier: MPL-2.0
// IOViewPro — RateChart: RX (up, green) / TX (down, blue) traffic bars.
#pragma once

#include "core/CaptureAnalysis.h"

#include <QWidget>

namespace ioview {

class RateChart : public QWidget {
    Q_OBJECT
public:
    explicit RateChart(QWidget *parent = nullptr);

    /// Replace the displayed buckets (newest last). Repaints immediately.
    void setBuckets(QVector<RateBucket> buckets);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<RateBucket> m_buckets;
};

} // namespace ioview
