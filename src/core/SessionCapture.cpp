// SPDX-License-Identifier: MPL-2.0
// IOViewPro — Session capture export (CSV/TSV serialization of the ring buffer).
#include "core/Session.h"

#include "utils/HexCodec.h"
#include "utils/Timestamp.h"

#include <QFile>

namespace ioview {

namespace {

QString csvField(const QString &value)
{
    if (value.contains(QChar(u',')) || value.contains(QChar(u'"')) || value.contains(QChar(u'\n'))
        || value.contains(QChar(u'\r')))
        return QChar(u'"') + QString(value).replace(QChar(u'"'), QStringLiteral("\"\"")) + QChar(u'"');
    return value;
}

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
    QString out = QStringLiteral("timestamp,direction,source,hex,text\n");
    for (const TrafficEntry &e : m_buffer.snapshotFrom(0).entries) {
        const QStringList fields = {formatDateTime(e.timestamp),
                                    e.isRx() ? QStringLiteral("R") : QStringLiteral("T"), e.source,
                                    HexCodec::toSpacedHex(e.payload), QString::fromLatin1(e.payload)};
        QStringList escaped;
        for (const QString &f : fields)
            escaped.append(csvField(f));
        out += escaped.join(QChar(u',')) + QChar(u'\n');
    }
    return writeTextFile(path, out, error);
}

bool Session::saveCaptureTsv(const QString &path, QString *error)
{
    QString out = QStringLiteral("# IOViewPro session log\n# timestamp\tdir\tsource\thex\n");
    for (const TrafficEntry &e : m_buffer.snapshotFrom(0).entries) {
        QString source = e.source;
        source.replace(QChar(u'\t'), QChar(u' '));
        source.replace(QChar(u'\n'), QChar(u' '));
        source.replace(QChar(u'\r'), QChar(u' '));
        out += formatDateTime(e.timestamp) + QChar(u'\t') + (e.isRx() ? QChar(u'R') : QChar(u'T'))
            + QChar(u'\t') + source + QChar(u'\t') + HexCodec::toSpacedHex(e.payload) + QChar(u'\n');
    }
    return writeTextFile(path, out, error);
}

} // namespace ioview

