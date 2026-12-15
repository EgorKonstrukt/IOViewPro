// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MonitorView implementation (batched rendering, ~12 Hz flush).
#include "ui/MonitorView.h"
#include "ui/Palette.h"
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
    m_findCount->setStyleSheet(QStringLiteral("color: %1;").arg(palette::kMutedText.name()));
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

    auto *triggersBtn = new QPushButton(tr("Triggers…"), this);
    triggersBtn->setToolTip(tr("Capture triggers: save a traffic window when a pattern matches"));
    connect(triggersBtn, &QPushButton::clicked, this, &MonitorView::triggersRequested);
    bar->addWidget(triggersBtn);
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

void MonitorView::setRelativeTimestamp(bool on)
{
    m_relative = on;
    if (m_relCheck && m_relCheck->isChecked() != on) {
        const QSignalBlocker blocker(m_relCheck);
        m_relCheck->setChecked(on);
    }
    emit relativeTimestampToggled(on);
}
} // namespace ioview

