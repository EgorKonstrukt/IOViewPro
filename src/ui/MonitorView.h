// SPDX-License-Identifier: MPL-2.0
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
class QLabel;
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
    ViewMode viewMode() const;
    void setViewMode(ViewMode mode);
    int hexBytesPerRow() const { return m_bytesPerRow; }
    void setHexBytesPerRow(int bytes);
    bool showTimestamp() const;
    void setShowTimestamp(bool on);
    bool lineWrap() const;
    void setLineWrap(bool on);
    bool relativeTimestamp() const { return m_relative; }
    void setRelativeTimestamp(bool on);
    QString exportText() const;

signals:
    void viewModeChanged(int mode);
    void hexBytesPerRowChanged(int bytes);
    void timestampToggled(bool on);
    void lineWrapToggled(bool on);
    void relativeTimestampToggled(bool on);
    /// User asked to edit capture trigger rules (MainWindow opens the dialog).
    void triggersRequested();

private slots:
    void onFlushTimeout();
    void onFindNext();
    void onFindPrev();
    void applyFilterText(const QString &text);

private:
    bool autoScroll() const;
    QString formatEntry(const TrafficEntry &e) const;
    QString timestampPrefix(const TrafficEntry &e) const;
    bool passesFilter(const TrafficEntry &e) const;
    bool findText(const QString &needle, bool forward);
    void updateFindCount();

    QPlainTextEdit *m_text = nullptr;
    QComboBox *m_modeBox = nullptr;
    QComboBox *m_rowBox = nullptr;
    QCheckBox *m_tsCheck = nullptr;
    QCheckBox *m_relCheck = nullptr;
    QCheckBox *m_rxCheck = nullptr;
    QCheckBox *m_txCheck = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QLineEdit *m_findEdit = nullptr;
    QLabel *m_findCount = nullptr;
    QPushButton *m_pauseBtn = nullptr;
    QPushButton *m_wrapBtn = nullptr;
    QTimer *m_flushTimer = nullptr;

    QVector<TrafficEntry> m_pending;
    int m_bytesPerRow = 16;
    bool m_relative = false;
    QDateTime m_firstTimestamp;
    bool m_hasFirst = false;
    mutable quint64 m_streamOffset = 0;
    bool m_paused = false;
    QString m_filterLower;
    bool m_filterIsRegex = false;
    QRegularExpression m_filterRe;
};

} // namespace ioview
