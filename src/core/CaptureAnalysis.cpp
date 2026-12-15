// SPDX-License-Identifier: MPL-2.0
// IOViewPro — capture analysis helpers implementation.
#include "core/CaptureAnalysis.h"

#include "utils/HexCodec.h"

namespace ioview {

CaptureDiff diffCaptures(const QVector<TrafficEntry> &a, const QVector<TrafficEntry> &b)
{
    CaptureDiff diff;
    const int common = qMin(a.size(), b.size());
    int i = 0;
    for (; i < common; ++i) {
        const TrafficEntry &ea = a[i];
        const TrafficEntry &eb = b[i];
        if (ea.direction == eb.direction && ea.payload == eb.payload)
            continue;
        diff.firstMismatch = i;
        if (ea.direction == eb.direction) {
            const int overlap = qMin(ea.payload.size(), eb.payload.size());
            diff.firstDifferingByte = overlap; // shared prefix identical, lengths (or a later byte) differ
            for (int j = 0; j < overlap; ++j) {
                if (ea.payload[j] != eb.payload[j]) {
                    diff.firstDifferingByte = j;
                    break;
                }
            }
        }
        break;
    }
    diff.commonPrefix = (diff.firstMismatch >= 0) ? diff.firstMismatch : i;
    diff.entriesOnlyInA = a.size() - diff.commonPrefix;
    diff.entriesOnlyInB = b.size() - diff.commonPrefix;
    diff.equal = (diff.firstMismatch < 0 && diff.entriesOnlyInA == 0 && diff.entriesOnlyInB == 0);
    return diff;
}

QVector<RateBucket> trafficRate(const QVector<TrafficEntry> &entries, int bucketMs)
{
    QVector<RateBucket> buckets;
    if (entries.isEmpty() || bucketMs <= 0)
        return buckets;
    const qint64 start = entries.first().timestamp.toMSecsSinceEpoch();
    for (const TrafficEntry &e : entries) {
        const qint64 offset = e.timestamp.toMSecsSinceEpoch() - start;
        const int idx = static_cast<int>(qMax<qint64>(0, offset) / bucketMs);
        while (buckets.size() <= idx) {
            RateBucket bucket;
            bucket.startMs = start + static_cast<qint64>(buckets.size()) * bucketMs;
            buckets.append(bucket);
        }
        RateBucket &bucket = buckets[idx];
        if (e.isRx()) {
            bucket.rxBytes += e.payload.size();
            ++bucket.rxEntries;
        } else {
            bucket.txBytes += e.payload.size();
            ++bucket.txEntries;
        }
    }
    return buckets;
}

QString sendsToLuaScript(const QVector<TrafficEntry> &entries)
{
    QString out = QStringLiteral("-- Recorded sends from IOViewPro (replay via File > Run Lua script, or --lua).\n"
                                 "-- Timings are relative to the first send.\n");
    qint64 firstTxMs = -1;
    for (const TrafficEntry &e : entries) {
        if (e.isRx())
            continue;
        const qint64 ts = e.timestamp.toMSecsSinceEpoch();
        if (firstTxMs < 0)
            firstTxMs = ts;
        const qint64 delta = qMax<qint64>(0, ts - firstTxMs);
        out += QStringLiteral("ioview.after(%1, function() ioview.sendHex(\"%2\") end)\n")
                   .arg(delta)
                   .arg(HexCodec::toSpacedHex(e.payload));
    }
    return out;
}

} // namespace ioview
