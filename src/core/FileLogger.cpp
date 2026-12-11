// SPDX-License-Identifier: MPL-2.0
#include "core/FileLogger.h"

#include <QFileInfo>

namespace ioview {

bool FileLogger::open(const QString &path, qint64 maxBytes, QString *error)
{
    QMutexLocker lock(&m_mutex);
    if (m_file.isOpen())
        m_file.close();
    m_path = path;
    m_maxBytes = qMax<qint64>(64 * 1024, maxBytes);
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        if (error)
            *error = m_file.errorString();
        return false;
    }
    // Header for fresh files aids later analysis.
    if (m_file.size() == 0)
        m_file.write("# IOViewPro session log\n# timestamp\tdir\tsource\thex\n");
    return true;
}

void FileLogger::close()
{
    QMutexLocker lock(&m_mutex);
    if (m_file.isOpen())
        m_file.close();
}

bool FileLogger::isOpen() const
{
    QMutexLocker lock(&m_mutex);
    return m_file.isOpen();
}

void FileLogger::log(const QString &timestamp, QChar direction, const QString &source, const QByteArray &payload)
{
    QMutexLocker lock(&m_mutex);
    if (!m_file.isOpen())
        return;
    rotateIfNeeded();
    if (!m_file.isOpen()) // rotation may have failed to reopen
        return;
    // Sanitise source: replace tabs, newlines, and CR with space to keep TSV rows intact
    QString safeSource = source;
    safeSource.replace(QChar(u'\t'), QChar(u' '));
    safeSource.replace(QChar(u'\n'), QChar(u' '));
    safeSource.replace(QChar(u'\r'), QChar(u' '));
    // Build the whole row first and write it once: a disk-full error can no
    // longer leave a half-written TSV line behind.
    QByteArray line;
    line.reserve(timestamp.size() + safeSource.size() + payload.size() * 3 + 8);
    line += timestamp.toUtf8();
    line += '\t';
    line += direction.toLatin1();
    line += '\t';
    line += safeSource.toUtf8();
    line += '\t';
    line += payload.toHex(' ').toUpper();
    line += '\n';
    const qint64 pos = m_file.pos();
    if (m_file.write(line) != line.size()) {
        m_file.resize(pos); // roll back the torn row so the log stays parseable
        return;
    }
}

void FileLogger::rotateIfNeeded()
{
    if (!m_file.isOpen() || m_file.size() < m_maxBytes)
        return;
    m_file.close();
    // QFile::rename never overwrites an existing target on Windows: remove the
    // previous backup first, otherwise rotation would fail forever after the
    // first one and the log would grow without bound.
    QFile::remove(m_path + QStringLiteral(".1"));
    if (!QFile::rename(m_path, m_path + QStringLiteral(".1"))) {
        // Rename failed (target locked, permissions, cross-volume) — keep
        // appending to the original file instead of losing the stream.
        m_file.setFileName(m_path);
        m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
        return;
    }
    m_file.setFileName(m_path);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return; // open failed — silently drop
    // Write header for fresh rotated files (same as open() lines 22-23)
    if (m_file.size() == 0)
        m_file.write("# IOViewPro session log\n# timestamp\tdir\tsource\thex\n");
}

} // namespace ioview
