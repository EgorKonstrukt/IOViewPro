// SPDX-License-Identifier: MPL-2.0
// IOViewPro — append-only TSV session logger with size-based rotation.
#pragma once

#include <QFile>
#include <QMutex>
#include <QString>

namespace ioview {

/// Writes "timestamp \t direction \t source \t hex" lines.
///
/// Rotation: when the file exceeds maxBytes, it is renamed to ".1" (single
/// backup) and a fresh file starts. All methods are thread-safe; the session
/// calls log() from the port thread without blocking the UI.
class FileLogger {
public:
    FileLogger() = default;
    ~FileLogger() { close(); }

    FileLogger(const FileLogger &) = delete;
    FileLogger &operator=(const FileLogger &) = delete;

    /// Open (or re-open) the log file. Returns false with error string set.
    bool open(const QString &path, qint64 maxBytes = 10 * 1024 * 1024, QString *error = nullptr);
    void close();
    bool isOpen() const;

    /// Append one chunk. Silently drops when closed (view-only mode).
    void log(const QString &timestamp, QChar direction, const QString &source, const QByteArray &payload);

    QString path() const { QMutexLocker lock(&m_mutex); return m_path; }

private:
    void rotateIfNeeded();

    mutable QMutex m_mutex;
    QFile m_file;
    QString m_path;
    qint64 m_maxBytes = 10 * 1024 * 1024;
};

} // namespace ioview
