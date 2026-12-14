// SPDX-License-Identifier: MPL-2.0
// IOViewPro — Session capture export (ring buffer -> CSV/TSV/binary files).
// Formatting lives in CaptureFile.cpp; this file only writes it out.
#include "core/Session.h"

#include "core/CaptureFile.h"

#include <QFile>

namespace ioview {

namespace {

bool writeTextFile(const QString &path, const QString &content, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) { // binary: keep our \n line endings verbatim
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray bytes = content.toUtf8();
    if (file.write(bytes) != bytes.size()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

} // namespace

bool Session::saveCaptureCsv(const QString &path, QString *error)
{
    return writeTextFile(path, captureToCsv(m_buffer.snapshotFrom(0).entries), error);
}

bool Session::saveCaptureTsv(const QString &path, QString *error)
{
    return writeTextFile(path, captureToTsv(m_buffer.snapshotFrom(0).entries), error);
}

bool Session::saveCaptureBinary(const QString &path, QString *error)
{
    return writeCaptureFile(path, m_buffer.snapshotFrom(0).entries, error);
}

bool Session::loadCaptureFile(const QString &path, QString *error)
{
    QVector<TrafficEntry> entries;
    if (!readCaptureFile(path, &entries, error))
        return false;
    for (const TrafficEntry &e : entries)
        m_buffer.append(e);
    emit statsChanged();
    return true; // entriesReady follows from the batch timer (m_seen tracking)
}

} // namespace ioview
