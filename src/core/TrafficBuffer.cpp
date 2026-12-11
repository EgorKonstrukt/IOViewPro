// SPDX-License-Identifier: MPL-2.0
// IOViewPro — TrafficBuffer implementation.
#include "core/TrafficBuffer.h"

#include <cstddef>

namespace ioview {

TrafficBuffer::TrafficBuffer(int maxEntries, qint64 maxBytes)
    : m_maxEntries(maxEntries > 0 ? maxEntries : 1)
    , m_maxBytes(maxBytes > 0 ? maxBytes : 1024)
{
}

void TrafficBuffer::append(TrafficEntry entry)
{
    QMutexLocker lock(&m_mutex);
    m_bytes += entry.payload.size();
    m_entries.emplace_back(std::move(entry));
    ++m_appended;
    enforceBounds();
}

int TrafficBuffer::size() const
{
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_entries.size());
}

void TrafficBuffer::clear()
{
    QMutexLocker lock(&m_mutex);
    m_dropped += static_cast<qint64>(m_entries.size());
    m_entries.clear();
    m_bytes = 0;
}

qint64 TrafficBuffer::appendedCount() const
{
    QMutexLocker lock(&m_mutex);
    return m_appended;
}

qint64 TrafficBuffer::droppedCount() const
{
    QMutexLocker lock(&m_mutex);
    return m_dropped;
}

TrafficBuffer::AbsoluteSnapshot TrafficBuffer::snapshotFrom(qint64 from, int maxCount) const
{
    QMutexLocker lock(&m_mutex);
    AbsoluteSnapshot out;
    const qint64 first = qMax(from, m_dropped);
    out.firstIndex = first;
    qint64 take = m_appended - first;
    if (maxCount >= 0)
        take = qMin<qint64>(take, maxCount);
    if (take <= 0)
        return out;
    const auto offset = static_cast<std::ptrdiff_t>(first - m_dropped);
    auto it = m_entries.begin() + offset;
    out.entries.reserve(static_cast<int>(take));
    for (qint64 i = 0; i < take; ++i, ++it)
        out.entries.push_back(*it);
    return out;
}

QVector<TrafficEntry> TrafficBuffer::snapshot(int from, int count) const
{
    QMutexLocker lock(&m_mutex);
    const int n = static_cast<int>(m_entries.size());
    if (from < 0)
        from = 0;
    if (from >= n)
        return {};
    // Wide arithmetic to avoid int overflow when count is large
    if (count < 0 || (qint64)from + count > n)
        count = n - from;
    QVector<TrafficEntry> out;
    out.reserve(count);
    auto it = m_entries.begin() + from;
    for (int i = 0; i < count; ++i, ++it)
        out.push_back(*it);
    return out;
}

void TrafficBuffer::setMaxEntries(int n)
{
    QMutexLocker lock(&m_mutex);
    m_maxEntries = qMax(1, n);
    enforceBounds();
}

void TrafficBuffer::setMaxBytes(qint64 n)
{
    QMutexLocker lock(&m_mutex);
    m_maxBytes = qMax<qint64>(1024, n);
    enforceBounds();
}

void TrafficBuffer::enforceBounds()
{
    // Called with mutex held. Drops oldest entries first.
    while (static_cast<int>(m_entries.size()) > m_maxEntries || m_bytes > m_maxBytes) {
        if (m_entries.empty())
            break;
        m_bytes -= m_entries.front().payload.size();
        m_entries.pop_front();
        ++m_dropped;
    }
    // m_bytes never goes negative (only subtracts bytes already added), so the clamp is dead
}

} // namespace ioview
