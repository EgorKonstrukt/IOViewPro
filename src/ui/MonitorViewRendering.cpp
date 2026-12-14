// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MonitorView rendering pipeline (batched flush, hex carry, timestamps).
#include "ui/MonitorView.h"

#include "utils/HexCodec.h"
#include "utils/TextCodec.h"
#include "utils/Timestamp.h"

#include <QCheckBox>
#include <QScrollBar>
#include <QTextCharFormat>
#include <QTextCursor>

namespace ioview {

void MonitorView::onFlushTimeout()
{
    if (m_pending.isEmpty() || m_paused)
        return;
    QVector<TrafficEntry> batch;
    batch.swap(m_pending);
    const bool rxOn = m_rxCheck->isChecked();
    const bool txOn = m_txCheck->isChecked();
    const ViewMode mode = viewMode();

    // Rendered text is queued as direction-tagged segments so RX/TX coloring
    // costs one char format per entry, not per byte.
    struct Segment {
        QString text;
        Direction dir;
    };
    QVector<Segment> segments;
    segments.reserve(batch.size());
    auto pushSegment = [&segments](QString text, Direction dir) {
        if (!text.isEmpty())
            segments.push_back({std::move(text), dir});
    };

    // Hex mode renders one continuous dump: consecutive entries of the same
    // direction share rows. A direction change or a hidden/filtered entry
    // flushes the partial row so every offset stays truthful.
    QByteArray carry;
    quint64 carryOffset = 0;
    Direction carryDir = Direction::Rx;
    auto flushCarry = [&] {
        if (carry.isEmpty())
            return;
        pushSegment(HexCodec::toHexDump(carry, m_bytesPerRow, carryOffset), carryDir);
        carryOffset += static_cast<quint64>(carry.size());
        carry.clear();
    };

    for (const TrafficEntry &e : batch) {
        // Advance for every entry (filtered or not) so stream offsets stay
        // continuous across hidden traffic.
        const quint64 entryOffset = m_streamOffset;
        m_streamOffset += static_cast<quint64>(e.payload.size());
        const bool visible = !((e.isRx() && !rxOn) || (!e.isRx() && !txOn)) && passesFilter(e);

        if (mode == ViewMode::Hex) {
            if (!visible) {
                flushCarry();
                continue;
            }
            if (!carry.isEmpty() && e.direction != carryDir)
                flushCarry();
            if (carry.isEmpty()) {
                carryDir = e.direction;
                carryOffset = entryOffset;
                QString header;
                header += timestampPrefix(e);
                header += e.isRx() ? QStringLiteral("RX\n") : QStringLiteral("TX\n");
                pushSegment(header, e.direction);
            }
            carry += e.payload;
            while (carry.size() >= m_bytesPerRow) {
                pushSegment(HexCodec::toHexDump(carry.left(m_bytesPerRow), m_bytesPerRow, carryOffset), carryDir);
                carryOffset += static_cast<quint64>(m_bytesPerRow);
                carry.remove(0, m_bytesPerRow);
            }
            continue;
        }

        if (!visible)
            continue;
        pushSegment(formatEntry(e), e.direction);
    }
    if (mode == ViewMode::Hex)
        flushCarry();
    if (segments.isEmpty())
        return;

    const bool atBottom = autoScroll();
    QTextCharFormat rxFormat;
    rxFormat.setForeground(QColor(QStringLiteral("#1fae5f")));
    QTextCharFormat txFormat;
    txFormat.setForeground(QColor(QStringLiteral("#2f8fe8")));
    m_text->moveCursor(QTextCursor::End);
    QTextCursor cursor = m_text->textCursor();
    for (const Segment &seg : segments)
        cursor.insertText(seg.text, seg.dir == Direction::Rx ? rxFormat : txFormat);
    m_text->setTextCursor(cursor);
    updateFindCount();
    if (atBottom)
        m_text->verticalScrollBar()->setValue(m_text->verticalScrollBar()->maximum());
}

QString MonitorView::timestampPrefix(const TrafficEntry &e) const
{
    if (!m_tsCheck->isChecked())
        return {};
    if (m_relative && m_hasFirst) {
        qint64 ms = m_firstTimestamp.msecsTo(e.timestamp);
        if (ms < 0)
            ms = 0;
        const qint64 hours = ms / 3600000;
        const qint64 minutes = (ms / 60000) % 60;
        const qint64 seconds = (ms / 1000) % 60;
        const qint64 millis = ms % 1000;
        return QStringLiteral("[%1:%2:%3.%4] ")
            .arg(hours, 2, 10, QChar(u'0'))
            .arg(minutes, 2, 10, QChar(u'0'))
            .arg(seconds, 2, 10, QChar(u'0'))
            .arg(millis, 3, 10, QChar(u'0'));
    }
    return QStringLiteral("[%1] ").arg(formatTime(e.timestamp));
}

// Only called for non-Hex modes: onFlushTimeout renders Hex itself via a
// continuous carry buffer, so there is deliberately no Hex arm here.
QString MonitorView::formatEntry(const TrafficEntry &e) const
{
    QString out = timestampPrefix(e);
    out += e.isRx() ? QStringLiteral("RX ") : QStringLiteral("TX ");
    switch (viewMode()) {
    case ViewMode::Text:
        out += TextCodec::toDisplayText(e.payload);
        if (!out.endsWith(QChar(u'\n')))
            out += QChar(u'\n');
        break;
    case ViewMode::Hex:
        break; // unreachable: Hex rendering lives in onFlushTimeout
    case ViewMode::Mixed:
        out += HexCodec::toMixed(e.payload);
        out += QChar(u'\n');
        break;
    }
    return out;
}

} // namespace ioview

