// SPDX-License-Identifier: MPL-2.0
// IOViewPro — HexCodec implementation (no QtSerialPort dependency).
#include "utils/HexCodec.h"

namespace ioview {

namespace {
inline bool isHexDigit(QChar c)
{
    return c.isDigit() || (c.toLower() >= QChar(u'a') && c.toLower() <= QChar(u'f'));
}
inline int hexValue(QChar c)
{
    if (c.isDigit())
        return c.digitValue();
    return c.toLower().unicode() - u'a' + 10;
}
} // namespace

HexParseResult HexCodec::parse(const QString &text)
{
    HexParseResult out;
    // Strip optional 0x prefixes first, then split into hex digit runs.
    QString cleaned;
    cleaned.reserve(text.size());
    for (int i = 0; i < text.size();) {
        const QChar c = text.at(i);
        if (c == QChar(u'0') && i + 1 < text.size()
            && (text.at(i + 1) == QChar(u'x') || text.at(i + 1) == QChar(u'X'))) {
            i += 2; // skip "0x", keep following digits attached
            continue;
        }
        if (isHexDigit(c)) {
            cleaned.append(c);
        } else if (c.isSpace() || c == QChar(u',') || c == QChar(u';') || c == QChar(u':')
                   || c == QChar(u'-') || c == QChar(u'_')) {
            cleaned.append(u' '); // canonical separator
        } else {
            out.error = QStringLiteral("Illegal character '%1'").arg(c);
            out.errorPos = i;
            return out;
        }
        ++i;
    }
    // Compact: remove separators, must be an even number of nibbles.
    QString digits;
    digits.reserve(cleaned.size());
    for (const QChar c : cleaned) {
        if (c != QChar(u' '))
            digits.append(c);
    }
    if (digits.isEmpty()) {
        // Bare "0x" prefix with no digits — reject (header says empty input yields success, but prefix-only is invalid)
        if (text.startsWith(QStringLiteral("0x")) || text.startsWith(QStringLiteral("0X"))) {
            out.error = QStringLiteral("Prefix without hex digits");
            out.errorPos = 2; // position after the stripped prefix
            return out;
        }
        out.ok = true; // truly empty input yields empty success per header contract
        return out;
    }
    if (digits.size() % 2 != 0) {
        out.error = QStringLiteral("Odd number of hex digits (%1): pad with a leading 0").arg(digits.size());
        out.errorPos = text.size();
        return out;
    }
    QByteArray bytes;
    bytes.reserve(digits.size() / 2);
    for (int i = 0; i < digits.size(); i += 2) {
        const int hi = hexValue(digits.at(i));
        const int lo = hexValue(digits.at(i + 1));
        bytes.append(static_cast<char>((hi << 4) | lo));
    }
    out.bytes = bytes;
    out.ok = true;
    return out;
}

bool HexCodec::validateHex(const QString &text, QString *error)
{
    // Validate without decoding: walk text, strip prefixes, count digits, check even count + illegal chars.
    int digitCount = 0;
    bool hasPrefix = false;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == QChar(u'0') && i + 1 < text.size()
            && (text.at(i + 1) == QChar(u'x') || text.at(i + 1) == QChar(u'X'))) {
            ++i; // skip 'x'; the for-loop increment skips the '0'
            hasPrefix = true;
            continue;
        }
        if (isHexDigit(c)) {
            ++digitCount;
        } else if (c.isSpace() || c == QChar(u',') || c == QChar(u';') || c == QChar(u':')
                   || c == QChar(u'-') || c == QChar(u'_')) {
            // separator — ignored
        } else {
            if (error)
                *error = QStringLiteral("Illegal character '%1'").arg(c);
            return false;
        }
    }
    if (digitCount == 0 && hasPrefix) {
        if (error)
            *error = QStringLiteral("Prefix without hex digits");
        return false;
    }
    if (digitCount % 2 != 0) {
        if (error)
            *error = QStringLiteral("Odd number of hex digits (%1)").arg(digitCount);
        return false;
    }
    return true;
}

int HexCodec::hexDigitCount(const QString &text)
{
    int count = 0;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == QChar(u'0') && i + 1 < text.size()
            && (text.at(i + 1) == QChar(u'x') || text.at(i + 1) == QChar(u'X'))) {
            ++i; // skip 'x'; the for-loop increment skips the '0'
            continue;
        }
        if (isHexDigit(c))
            ++count;
    }
    return count;
}

QString HexCodec::toSpacedHex(const QByteArray &data)
{
    QString out;
    out.reserve(data.size() * 3);
    for (int i = 0; i < data.size(); ++i) {
        if (i > 0)
            out.append(u' ');
        out.append(QStringLiteral("%1").arg(static_cast<quint8>(data.at(i)), 2, 16, QChar(u'0')).toUpper());
    }
    return out;
}

QString HexCodec::toHex(const QByteArray &data, QChar separator)
{
    QString out;
    out.reserve(data.size() * 3);
    for (int i = 0; i < data.size(); ++i) {
        if (i > 0)
            out.append(separator);
        out.append(QStringLiteral("%1").arg(static_cast<quint8>(data.at(i)), 2, 16, QChar(u'0')).toUpper());
    }
    return out;
}

QString HexCodec::toHexDump(const QByteArray &data, int bytesPerRow, quint64 baseOffset)
{
    QString out;
    bytesPerRow = qMax(1, bytesPerRow); // a zero/negative row width would divide by zero
    const int n = data.size();
    const int rowCount = (n + bytesPerRow - 1) / bytesPerRow;
    out.reserve(rowCount * (bytesPerRow * 3 + 16));
    for (int row = 0; row < n; row += bytesPerRow) {
        const int rowLen = qMin(bytesPerRow, n - row);
        // Offset.
        out.append(QStringLiteral("%1  ").arg(baseOffset + static_cast<quint64>(row), 8, 16, QChar(u'0')).toUpper());
        // Hex cells with group separator every 8 bytes (i == 7).
        for (int i = 0; i < bytesPerRow; ++i) {
            if (i < rowLen)
                out.append(QStringLiteral("%1 ").arg(static_cast<quint8>(data.at(row + i)), 2, 16, QChar(u'0')).toUpper());
            else
                out.append(QStringLiteral("   "));
            if (i == 7)  // 8-byte group boundary
                out.append(u' ');
        }
        out.append(QStringLiteral(" |"));
        for (int i = 0; i < rowLen; ++i) {
            const auto ch = static_cast<quint8>(data.at(row + i));
            out.append((ch >= 32 && ch < 127) ? QChar(ch) : QChar(u'.'));
        }
        out.append(QStringLiteral("|\n"));
    }
    return out;
}

QByteArray HexCodec::fromEscapedAscii(const QString &text)
{
    QByteArray out;
    out.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == QChar(u'\\') && i + 1 < text.size()) {
            const QChar e = text.at(++i);
            switch (e.unicode()) {
            case u'r':
                out.append('\r');
                break;
            case u'n':
                out.append('\n');
                break;
            case u't':
                out.append('\t');
                break;
            case u'0':
                out.append('\0');
                break;
            case u'a':  // alert (0x07)
                out.append('\a');
                break;
            case u'b':  // backspace (0x08)
                out.append('\b');
                break;
            case u'f':  // formfeed (0x0C)
                out.append('\f');
                break;
            case u'v':  // vertical tab (0x0B)
                out.append('\v');
                break;
            case u'\\':
                out.append('\\');
                break;
            case u'x': {
                // \xNN — exactly two hex digits.
                if (i + 2 < text.size() && isHexDigit(text.at(i + 1)) && isHexDigit(text.at(i + 2))) {
                    const int hi = hexValue(text.at(++i));
                    const int lo = hexValue(text.at(++i));
                    out.append(static_cast<char>((hi << 4) | lo));
                } else {
                    out.append("\\x"); // keep invalid escape verbatim
                }
                break;
            }
            default:
                out.append('\\');
                out.append(e.toLatin1());
                break;
            }
        } else {
            out.append(c.toLatin1());
        }
    }
    return out;
}

QString HexCodec::toMixed(const QByteArray &data, int lo, int hi)
{
    QString out;
    out.reserve(data.size());
    for (char ch : data) {
        const auto b = static_cast<quint8>(ch);
        if ((b >= lo && b < hi) || b == '\r' || b == '\n' || b == '\t')
            out.append(QChar(b));
        else
            out.append(QStringLiteral("<%1>").arg(b, 2, 16, QChar(u'0')).toUpper());
    }
    return out;
}

} // namespace ioview
