// SPDX-License-Identifier: MIT
// IOViewPro — bounded, thread-safe ring buffer for captured traffic.
#pragma once

#include "core/TrafficEntry.h"

#include <QMutex>
#include <QMutexLocker>
#include <QVector>
#include <deque>

namespace ioview {

/// Thread-safe bounded FIFO of traffic entries.
///
/// Any thread may call append(); only the GUI thread should call snapshot().
/// Bounds keep a 3 Mbit/s flood from exhausting RAM: oldest entries are
/// discarded first. Clearing the view does not affect the open log file.
class TrafficBuffer {
public:
    explicit TrafficBuffer(int maxEntries = 20000, qint64 maxBytes = 8 * 1024 * 1024);

    /// Append one entry (thread-safe, O(1) amortised).
    void append(TrafficEntry entry);
    /// Number of retained entries.
    int size() const;
    /// Drop everything.
    void clear();
    /// Copy entries in [from, from+count). Out-of-range slices are clamped.
    QVector<TrafficEntry> snapshot(int from = 0, int count = -1) const;
    /// Total payload bytes currently retained (thread-safe, locks mutex).
    qint64 retainedBytes() const { QMutexLocker lock(&m_mutex); return m_bytes; }

    void setMaxEntries(int n);
    void setMaxBytes(qint64 n);

private:
    void enforceBounds();

    mutable QMutex m_mutex;
    std::deque<TrafficEntry> m_entries;
    int m_maxEntries;
    qint64 m_maxBytes;
    qint64 m_bytes = 0;
};

} // namespace ioview
