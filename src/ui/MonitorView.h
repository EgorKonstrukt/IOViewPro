// SPDX-License-Identifier: MIT
// IOViewPro — MonitorView: throttled, filterable traffic terminal.
#pragma once

#include "core/TrafficEntry.h"

#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTimer>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QPushButton;

namespace ioview {

/// Read-only terminal showing RX/TX traffic.
///
/// Design notes:
/// - appendEntries() is cheap: it queues to a pending list; a 80 ms timer
///   drains the queue in one document update (no per-byte layout passes).
/// - Text mode preserves line breaks; Hex mode renders classic hexdumps with
///   stream offsets; Mixed shows printable text with <XX> for the rest.
/// - Filtering hides rendering only — capture and logging continue.
class MonitorView : public QWidget {
    Q_OBJECT
public:
    enum class ViewMode { Text = 0, Hex = 1, Mixed = 2 };

    explicit MonitorView(QWidget *parent = nullptr);

    void appendEntries(const QVector<TrafficEntry> &entries);
    void clearView();
    bool autoScroll() const;
    void setPaused(bool paused) { m_paused = paused; }
    bool isPaused() const { return m_paused; }
    ViewMode viewMode() const;
    void setViewMode(ViewMode mode);
    bool showTimestamp() const;
    void setShowTimestamp(bool on);
    QString exportText() const;

signals:
    void viewModeChanged(int mode);
    void timestampToggled(bool on);

private slots:
    void onFlushTimeout();
    void onFindNext();
    void onFindPrev();
    void applyFilterText(const QString &text);

private:
    QString formatEntry(const TrafficEntry &e, quint64 streamOffset) const;
    bool passesFilter(const TrafficEntry &e) const;
    void appendHtmlChunk(const QString &text, bool isRx);

    QPlainTextEdit *m_text = nullptr;
    QComboBox *m_modeBox = nullptr;
    QCheckBox *m_tsCheck = nullptr;
    QCheckBox *m_rxCheck = nullptr;
    QCheckBox *m_txCheck = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QLineEdit *m_findEdit = nullptr;
    QPushButton *m_pauseBtn = nullptr;
    QTimer *m_flushTimer = nullptr;

    QVector<TrafficEntry> m_pending;
    mutable quint64 m_streamOffset = 0;
    bool m_paused = false;
    bool m_autoScroll = true;
    QString m_filterLower;
    bool m_filterIsRegex = false;
    QRegularExpression m_filterRe;
};

} // namespace ioview
