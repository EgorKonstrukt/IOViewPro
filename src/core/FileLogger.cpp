// SPDX-License-Identifier: MIT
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
    // Hex keeps binary-safe round-trip; parsers split on \t (source sanitised).
    QString safeSource = source;
    safeSource.replace(QChar(u'\t'), QChar(u' '));
    m_file.write(timestamp.toUtf8());
    m_file.write("\t", 1);
    m_file.write(QString(direction).toUtf8());
    m_file.write("\t", 1);
    m_file.write(safeSource.toUtf8());
    m_file.write("\t", 1);
    m_file.write(payload.toHex(' ').toUpper());
    m_file.write("\n", 1);
}

void FileLogger::rotateIfNeeded()
{
    if (!m_file.isOpen() || m_file.size() < m_maxBytes)
        return;
    m_file.close();
    QFile::remove(m_path + QStringLiteral(".1"));
    QFile::rename(m_path, m_path + QStringLiteral(".1"));
    m_file.setFileName(m_path);
    m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
}

} // namespace ioview
