// SPDX-License-Identifier: MPL-2.0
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
    /// Drop everything. The monotonic counters below keep advancing.
    void clear();
    /// Copy entries in [from, from+count). Out-of-range slices are clamped.
    QVector<TrafficEntry> snapshot(int from = 0, int count = -1) const;

    /// Monotonic number of entries ever appended (never resets, even on clear()).
    qint64 appendedCount() const;
    /// Monotonic number of entries discarded from the front (bounds or clear()).
    qint64 droppedCount() const;

    /// One absolute-index snapshot.
    struct AbsoluteSnapshot {
        qint64 firstIndex = 0; ///< Absolute sequence number of entries[0].
        QVector<TrafficEntry> entries;
    };

    /// Snapshot by absolute sequence number.
    ///
    /// `from` is clamped to [droppedCount(), appendedCount()]. Because the
    /// returned firstIndex says where the data actually starts, a consumer can
    /// advance without losing entries when the ring dropped old ones between
    /// two calls: next = firstIndex + entries.size().
    AbsoluteSnapshot snapshotFrom(qint64 from, int maxCount = -1) const;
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
    qint64 m_appended = 0; ///< Monotonic total appended.
    qint64 m_dropped = 0;  ///< Monotonic total dropped from the front.
};

} // namespace ioview
