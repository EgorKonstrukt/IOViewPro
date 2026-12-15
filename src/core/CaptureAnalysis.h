// SPDX-License-Identifier: MPL-2.0
// IOViewPro — capture analysis helpers: entry diff and traffic-rate buckets.
#pragma once

#include "core/TrafficEntry.h"

#include <QVector>

namespace ioview {

/// Result of comparing two captures entry by entry (direction + payload).
struct CaptureDiff {
    int commonPrefix = 0;          ///< Leading entries identical in both.
    int firstMismatch = -1;        ///< Index of first differing entry (-1 = one is a prefix of the other... or equal).
    int firstDifferingByte = -1;   ///< Byte offset inside firstMismatch (-1 = length/direction differs).
    int entriesOnlyInA = 0;        ///< a.size() - commonPrefix (when no mismatch).
    int entriesOnlyInB = 0;
    bool equal = false;
};

/// Compare `a` (expected) with `b` (actual). Entries match on direction and
/// payload bytes; timestamps and sources are ignored (re-captures differ).
CaptureDiff diffCaptures(const QVector<TrafficEntry> &a, const QVector<TrafficEntry> &b);

/// One time bucket of traffic volume.
struct RateBucket {
    qint64 startMs = 0;   ///< Epoch ms of the bucket start.
    qint64 rxBytes = 0;
    qint64 txBytes = 0;
    int rxEntries = 0;
    int txEntries = 0;
};

/// Bucket entries by timestamp into bucketMs-wide windows starting at the
/// first entry. Empty input yields no buckets.
QVector<RateBucket> trafficRate(const QVector<TrafficEntry> &entries, int bucketMs = 1000);

/// Render the TX entries as a replayable Lua script (ioview.after schedule
/// holding the original relative timings; payloads sent as hex).
QString sendsToLuaScript(const QVector<TrafficEntry> &entries);

} // namespace ioview
