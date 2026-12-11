// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MonitorView implementation (batched rendering, ~12 Hz flush).
#include "ui/MonitorView.h"
#include "ui/IconLoader.h"

#include "utils/HexCodec.h"
#include "utils/TextCodec.h"
#include "utils/Timestamp.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QShortcut>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

namespace ioview {

MonitorView::MonitorView(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);

    auto *bar = new QHBoxLayout();
    bar->setContentsMargins(0, 0, 0, 0);
    m_modeBox = new QComboBox(this);
    m_modeBox->addItems({tr("Text"), tr("Hex dump"), tr("Mixed")});
    m_modeBox->setToolTip(tr("Rendering mode (does not affect capture or log)"));
    // The stream offset intentionally keeps counting across mode switches:
    // old text stays in the view, so restarting at 0 would mislabel new dumps.
    connect(m_modeBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &MonitorView::viewModeChanged);
    bar->addWidget(m_modeBox);

    m_rowBox = new QComboBox(this);
    m_rowBox->addItem(tr("16/row"), 16);
    m_rowBox->addItem(tr("8/row"), 8);
    m_rowBox->addItem(tr("32/row"), 32);
    m_rowBox->addItem(tr("64/row"), 64);
    m_rowBox->setToolTip(tr("Hex dump bytes per row"));
    connect(m_rowBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            [this](int) { setHexBytesPerRow(m_rowBox->currentData().toInt()); });
    bar->addWidget(m_rowBox);

    m_tsCheck = new QCheckBox(tr("Timestamp"), this);
    m_tsCheck->setChecked(true);
    connect(m_tsCheck, &QCheckBox::toggled, this, [this](bool on) { emit timestampToggled(on); });
    bar->addWidget(m_tsCheck);

    m_relCheck = new QCheckBox(tr("Relative"), this);
    m_relCheck->setToolTip(tr("Show elapsed time since the first displayed entry instead of wall-clock"));
    connect(m_relCheck, &QCheckBox::toggled, this, [this](bool on) { setRelativeTimestamp(on); });
    bar->addWidget(m_relCheck);

    m_rxCheck = new QCheckBox(QStringLiteral("RX"), this);
    m_rxCheck->setChecked(true);
    m_txCheck = new QCheckBox(QStringLiteral("TX"), this);
    m_txCheck->setChecked(true);
    bar->addWidget(m_rxCheck);
    bar->addWidget(m_txCheck);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText(tr("Filter (text or /regex/)"));
    m_filterEdit->setClearButtonEnabled(true);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &MonitorView::applyFilterText);
    bar->addWidget(m_filterEdit, 1);

    m_findEdit = new QLineEdit(this);
    m_findEdit->setPlaceholderText(tr("Find… (Shift+Enter = back, /regex/)"));
    m_findEdit->setMaximumWidth(220);
    connect(m_findEdit, &QLineEdit::returnPressed, this, &MonitorView::onFindNext);
    connect(m_findEdit, &QLineEdit::textChanged, this, [this](const QString &) { updateFindCount(); });
    bar->addWidget(m_findEdit);
    m_findCount = new QLabel(this);
    m_findCount->setMinimumWidth(64);
    m_findCount->setStyleSheet(QStringLiteral("color: #848d97;"));
    bar->addWidget(m_findCount);
    // Ctrl+F focuses the find box; Shift+Enter searches backwards.
    auto *findShortcut = new QShortcut(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, this, [this] {
        m_findEdit->setFocus();
        m_findEdit->selectAll();
    });
    auto *findPrevShortcut = new QShortcut(QKeySequence(QStringLiteral("Shift+Return")), m_findEdit);
    connect(findPrevShortcut, &QShortcut::activated, this, &MonitorView::onFindPrev);

    m_pauseBtn = new QPushButton(this);
    m_pauseBtn->setIcon(IconLoader::icon(QStringLiteral("pause")));
    m_pauseBtn->setCheckable(true);
    m_pauseBtn->setToolTip(tr("Pause rendering (capture continues)"));
    connect(m_pauseBtn, &QPushButton::toggled, this, [this](bool on) {
        m_paused = on;
        m_pauseBtn->setIcon(IconLoader::icon(on ? QStringLiteral("play") : QStringLiteral("pause")));
    });
    bar->addWidget(m_pauseBtn);

    m_wrapBtn = new QPushButton(tr("Wrap"), this);
    m_wrapBtn->setCheckable(true);
    m_wrapBtn->setChecked(true);
    m_wrapBtn->setToolTip(tr("Wrap long lines (off = horizontal scrolling)"));
    connect(m_wrapBtn, &QPushButton::toggled, this, [this](bool on) { setLineWrap(on); });
    bar->addWidget(m_wrapBtn);
    root->addLayout(bar);

    m_text = new QPlainTextEdit(this);
    m_text->setReadOnly(true);
    m_text->setMaximumBlockCount(5000); // bounds memory; log file keeps everything
    m_text->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    QFont mono(QStringLiteral("Cascadia Mono"), 10);
    mono.setStyleHint(QFont::Monospace);
    m_text->setFont(mono);
    root->addWidget(m_text, 1);

    m_flushTimer = new QTimer(this);
    m_flushTimer->setInterval(80);
    connect(m_flushTimer, &QTimer::timeout, this, &MonitorView::onFlushTimeout);
    m_flushTimer->start();
}

void MonitorView::appendEntries(const QVector<TrafficEntry> &entries)
{
    if (entries.isEmpty())
        return;
    if (!m_hasFirst) {
        m_firstTimestamp = entries.first().timestamp;
        m_hasFirst = true;
    }
    m_pending += entries;
    // While paused the flush timer does not drain m_pending: cap it so a flood
    // cannot exhaust RAM (capture, ring buffer and log keep the authoritative data).
    static constexpr int kMaxPending = 20000;
    if (m_pending.size() > kMaxPending)
        m_pending.remove(0, m_pending.size() - kMaxPending);
}

void MonitorView::clearView()
{
    m_pending.clear();
    m_text->clear();
    m_streamOffset = 0;
    m_hasFirst = false;
    updateFindCount();
}

void MonitorView::updateFindCount()
{
    if (!m_findCount || !m_findEdit)
        return;
    const QString needle = m_findEdit->text().trimmed();
    if (needle.isEmpty()) {
        m_findCount->clear();
        return;
    }
    const QString plain = m_text->toPlainText();
    const bool isRegex = needle.size() >= 2 && needle.startsWith(QChar(u'/')) && needle.endsWith(QChar(u'/'));
    if (isRegex) {
        const QRegularExpression re(needle.mid(1, needle.size() - 2), QRegularExpression::CaseInsensitiveOption);
        if (!re.isValid()) {
            m_findCount->setText(tr("invalid regex"));
            return;
        }
        int count = 0;
        QRegularExpressionMatchIterator it = re.globalMatch(plain);
        while (it.hasNext()) {
            it.next();
            ++count;
        }
        m_findCount->setText(tr("%1 found").arg(count));
        return;
    }
    m_findCount->setText(tr("%1 found").arg(plain.count(needle)));
}

void MonitorView::setPaused(bool paused)
{
    if (m_pauseBtn->isChecked() != paused) {
        const QSignalBlocker blocker(m_pauseBtn);
        m_pauseBtn->setChecked(paused);
        m_pauseBtn->setIcon(IconLoader::icon(paused ? QStringLiteral("play") : QStringLiteral("pause")));
    }
    m_paused = paused;
}

bool MonitorView::autoScroll() const
{
    return m_text->verticalScrollBar()->value() >= m_text->verticalScrollBar()->maximum() - 4;
}

MonitorView::ViewMode MonitorView::viewMode() const
{
    return static_cast<ViewMode>(m_modeBox->currentIndex());
}

void MonitorView::setViewMode(ViewMode mode)
{
    m_modeBox->setCurrentIndex(static_cast<int>(mode));
}

void MonitorView::setHexBytesPerRow(int bytes)
{
    const int valid = (bytes == 8 || bytes == 16 || bytes == 32 || bytes == 64) ? bytes : 16;
    const bool changed = valid != m_bytesPerRow;
    m_bytesPerRow = valid;
    if (m_rowBox) {
        const QSignalBlocker blocker(m_rowBox);
        const int idx = m_rowBox->findData(valid);
        if (idx >= 0)
            m_rowBox->setCurrentIndex(idx);
    }
    if (changed)
        emit hexBytesPerRowChanged(valid);
}

bool MonitorView::lineWrap() const
{
    return m_text->lineWrapMode() == QPlainTextEdit::WidgetWidth;
}

void MonitorView::setLineWrap(bool on)
{
    m_text->setLineWrapMode(on ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    if (m_wrapBtn && m_wrapBtn->isChecked() != on) {
        const QSignalBlocker blocker(m_wrapBtn);
        m_wrapBtn->setChecked(on);
    }
    emit lineWrapToggled(on);
}

bool MonitorView::showTimestamp() const
{
    return m_tsCheck->isChecked();
}

void MonitorView::setShowTimestamp(bool on)
{
    m_tsCheck->setChecked(on);
}

QString MonitorView::exportText() const
{
    return m_text->toPlainText();
}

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
        pushSegment(formatEntry(e, entryOffset), e.direction);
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

bool MonitorView::findText(const QString &needle, bool forward)
{
    const QString t = needle.trimmed();
    if (t.size() >= 2 && t.startsWith(QChar(u'/')) && t.endsWith(QChar(u'/'))) {
        const QRegularExpression re(t.mid(1, t.size() - 2), QRegularExpression::CaseInsensitiveOption);
        if (!re.isValid())
            return false;
        return m_text->find(re, forward ? QTextDocument::FindFlags() : QTextDocument::FindBackward);
    }
    return forward ? m_text->find(needle) : m_text->find(needle, QTextDocument::FindBackward);
}

void MonitorView::onFindNext()
{
    const QString needle = m_findEdit->text();
    if (needle.isEmpty())
        return;
    // Wrap to the top when the cursor is already at the end.
    if (!findText(needle, true)) {
        m_text->moveCursor(QTextCursor::Start);
        findText(needle, true);
    }
}

void MonitorView::onFindPrev()
{
    const QString needle = m_findEdit->text();
    if (needle.isEmpty())
        return;
    if (!findText(needle, false)) {
        m_text->moveCursor(QTextCursor::End);
        findText(needle, false);
    }
}

void MonitorView::applyFilterText(const QString &text)
{
    const QString t = text.trimmed();
    m_filterIsRegex = t.size() >= 2 && t.startsWith(QChar(u'/')) && t.endsWith(QChar(u'/'));
    if (m_filterIsRegex) {
        m_filterRe = QRegularExpression(t.mid(1, t.size() - 2), QRegularExpression::CaseInsensitiveOption);
        m_filterLower.clear();
        // Invalid regex shows everything (passesFilter) but the field turns red
        // and explains why, so a typo is never silently ignored.
        if (m_filterRe.isValid()) {
            m_filterEdit->setStyleSheet(QString());
            m_filterEdit->setToolTip(tr("Filter (text or /regex/)"));
        } else {
            m_filterEdit->setStyleSheet(QStringLiteral("background: #5a1d1d;"));
            m_filterEdit->setToolTip(tr("Invalid regex: %1").arg(m_filterRe.errorString()));
        }
    } else {
        m_filterLower = t.toLower();
        m_filterEdit->setStyleSheet(QString());
        m_filterEdit->setToolTip(tr("Filter (text or /regex/)"));
    }
}

bool MonitorView::passesFilter(const TrafficEntry &e) const
{
    if (m_filterIsRegex) {
        if (!m_filterRe.isValid())
            return true;
        // Match against ASCII rendering (binary protocols filtered by hex text).
        return QString::fromLatin1(e.payload).contains(m_filterRe)
            || HexCodec::toSpacedHex(e.payload).contains(m_filterRe);
    }
    if (m_filterLower.isEmpty())
        return true;
    return QString::fromLatin1(e.payload).toLower().contains(m_filterLower)
        || HexCodec::toSpacedHex(e.payload).toLower().contains(m_filterLower);
}

void MonitorView::setRelativeTimestamp(bool on)
{
    m_relative = on;
    if (m_relCheck && m_relCheck->isChecked() != on) {
        const QSignalBlocker blocker(m_relCheck);
        m_relCheck->setChecked(on);
    }
    emit relativeTimestampToggled(on);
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

QString MonitorView::formatEntry(const TrafficEntry &e, quint64 streamOffset) const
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
        out += QStringLiteral("(%1 bytes)\n").arg(e.payload.size());
        out += HexCodec::toHexDump(e.payload, m_bytesPerRow, streamOffset);
        break;
    case ViewMode::Mixed:
        out += HexCodec::toMixed(e.payload);
        out += QChar(u'\n');
        break;
    }
    // Stream offset is now advanced separately in onFlushTimeout for every entry (filtered or not),
    // so formatEntry no longer advances it — avoids double-counting rendered entries.
    return out;
}

} // namespace ioview
