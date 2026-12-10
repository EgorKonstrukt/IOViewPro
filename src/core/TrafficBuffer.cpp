// SPDX-License-Identifier: MIT
// IOViewPro — TrafficBuffer implementation.
#include "core/TrafficBuffer.h"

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
    m_entries.clear();
    m_bytes = 0;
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
    }
    // m_bytes never goes negative (only subtracts bytes already added), so the clamp is dead
}

} // namespace ioview
