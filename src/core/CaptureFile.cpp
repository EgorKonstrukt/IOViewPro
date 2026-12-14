// SPDX-License-Identifier: MPL-2.0
// IOViewPro — binary capture container + text export formatting.
#include "core/CaptureFile.h"

#include "utils/HexCodec.h"
#include "utils/Timestamp.h"

#include <QFile>

namespace ioview {

namespace {
constexpr char kMagic[] = "IOVCAP";
constexpr quint32 kFormatVersion = 1;
constexpr quint32 kMaxSourceBytes = 1024 * 1024;
constexpr quint32 kMaxPayloadBytes = 64 * 1024 * 1024;

void putU32(QByteArray &out, quint32 v)
{
    out.append(static_cast<char>(v & 0xFF));
    out.append(static_cast<char>((v >> 8) & 0xFF));
    out.append(static_cast<char>((v >> 16) & 0xFF));
    out.append(static_cast<char>((v >> 24) & 0xFF));
}

void putU64(QByteArray &out, quint64 v)
{
    putU32(out, static_cast<quint32>(v & 0xFFFFFFFFu));
    putU32(out, static_cast<quint32>(v >> 32));
}

bool takeBytes(const QByteArray &data, qint64 &offset, qint64 count, QByteArray *out, QString *error,
               const char *what)
{
    if (offset + count > data.size()) {
        if (error)
            *error = QStringLiteral("Truncated capture file while reading %1 at offset %2.").arg(QString::fromLatin1(what)).arg(offset);
        return false;
    }
    if (out)
        *out = data.mid(static_cast<int>(offset), static_cast<int>(count));
    offset += count;
    return true;
}

bool takeU32(const QByteArray &data, qint64 &offset, quint32 *out, QString *error, const char *what)
{
    QByteArray b;
    if (!takeBytes(data, offset, 4, &b, error, what))
        return false;
    *out = static_cast<quint8>(b[0]) | (static_cast<quint32>(static_cast<quint8>(b[1])) << 8)
        | (static_cast<quint32>(static_cast<quint8>(b[2])) << 16) | (static_cast<quint32>(static_cast<quint8>(b[3])) << 24);
    return true;
}

QString csvField(const QString &value)
{
    if (value.contains(QChar(u',')) || value.contains(QChar(u'"')) || value.contains(QChar(u'\n'))
        || value.contains(QChar(u'\r')))
        return QChar(u'"') + QString(value).replace(QChar(u'"'), QStringLiteral("\"\"")) + QChar(u'"');
    return value;
}

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}
} // namespace

bool writeCaptureFile(const QString &path, const QVector<TrafficEntry> &entries, QString *error)
{
    QByteArray out;
    out.append(kMagic, 6);
    putU32(out, kFormatVersion);
    for (const TrafficEntry &e : entries) {
        putU64(out, static_cast<quint64>(e.timestamp.toMSecsSinceEpoch()));
        out.append(static_cast<char>(e.direction == Direction::Tx ? 1 : 0));
        const QByteArray source = e.source.toUtf8();
        putU32(out, static_cast<quint32>(source.size()));
        out += source;
        putU32(out, static_cast<quint32>(e.payload.size()));
        out += e.payload;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, file.errorString());
        return false;
    }
    if (file.write(out) != out.size()) {
        setError(error, file.errorString());
        return false;
    }
    return true;
}

bool readCaptureFile(const QString &path, QVector<TrafficEntry> *out, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, file.errorString());
        return false;
    }
    const QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        setError(error, file.errorString());
        return false;
    }

    qint64 offset = 0;
    QByteArray magic;
    if (!takeBytes(data, offset, 6, &magic, error, "magic") || magic != kMagic) {
        if (magic != kMagic)
            setError(error, QStringLiteral("Not an IOViewPro capture file (bad magic)."));
        return false;
    }
    quint32 version = 0;
    if (!takeU32(data, offset, &version, error, "version"))
        return false;
    if (version != kFormatVersion) {
        setError(error, QStringLiteral("Unsupported capture format version %1.").arg(version));
        return false;
    }

    QVector<TrafficEntry> entries;
    while (offset < data.size()) {
        TrafficEntry e;
        QByteArray tsBytes;
        if (!takeBytes(data, offset, 8, &tsBytes, error, "timestamp"))
            return false;
        quint64 ts = 0;
        for (int i = 0; i < 8; ++i)
            ts |= static_cast<quint64>(static_cast<quint8>(tsBytes[i])) << (8 * i); // little-endian
        e.timestamp = QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(ts));

        QByteArray dirByte;
        if (!takeBytes(data, offset, 1, &dirByte, error, "direction"))
            return false;
        e.direction = (static_cast<quint8>(dirByte[0]) == 1) ? Direction::Tx : Direction::Rx;

        quint32 sourceLen = 0;
        if (!takeU32(data, offset, &sourceLen, error, "source length"))
            return false;
        if (sourceLen > kMaxSourceBytes) {
            setError(error, QStringLiteral("Corrupt capture: source length %1 at offset %2.").arg(sourceLen).arg(offset));
            return false;
        }
        QByteArray source;
        if (!takeBytes(data, offset, sourceLen, &source, error, "source"))
            return false;
        e.source = QString::fromUtf8(source);

        quint32 payloadLen = 0;
        if (!takeU32(data, offset, &payloadLen, error, "payload length"))
            return false;
        if (payloadLen > kMaxPayloadBytes) {
            setError(error, QStringLiteral("Corrupt capture: payload length %1 at offset %2.").arg(payloadLen).arg(offset));
            return false;
        }
        if (!takeBytes(data, offset, payloadLen, &e.payload, error, "payload"))
            return false;
        entries.append(e);
    }
    if (out)
        *out = entries;
    return true;
}

QString captureToCsv(const QVector<TrafficEntry> &entries)
{
    QString out = QStringLiteral("timestamp,direction,source,hex,text\n");
    for (const TrafficEntry &e : entries) {
        const QStringList fields = {formatDateTime(e.timestamp),
                                    e.isRx() ? QStringLiteral("R") : QStringLiteral("T"), e.source,
                                    HexCodec::toSpacedHex(e.payload), QString::fromLatin1(e.payload)};
        QStringList escaped;
        for (const QString &f : fields)
            escaped.append(csvField(f));
        out += escaped.join(QChar(u',')) + QChar(u'\n');
    }
    return out;
}

QString captureToTsv(const QVector<TrafficEntry> &entries)
{
    QString out = QStringLiteral("# IOViewPro session log\n# timestamp\tdir\tsource\thex\n");
    for (const TrafficEntry &e : entries) {
        QString source = e.source;
        source.replace(QChar(u'\t'), QChar(u' '));
        source.replace(QChar(u'\n'), QChar(u' '));
        source.replace(QChar(u'\r'), QChar(u' '));
        out += formatDateTime(e.timestamp) + QChar(u'\t') + (e.isRx() ? QChar(u'R') : QChar(u'T'))
            + QChar(u'\t') + source + QChar(u'\t') + HexCodec::toSpacedHex(e.payload) + QChar(u'\n');
    }
    return out;
}

} // namespace ioview
