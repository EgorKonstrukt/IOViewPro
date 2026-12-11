// SPDX-License-Identifier: MPL-2.0
#include "utils/TextCodec.h"

namespace ioview {

bool TextCodec::isPrintableAscii(quint8 b)
{
    return (b >= 32 && b < 127) || b == '\r' || b == '\n' || b == '\t';
}

QString TextCodec::toDisplayText(const QByteArray &data)
{
    QString out;
    out.reserve(data.size());
    for (char ch : data) {
        const auto b = static_cast<quint8>(ch);
        if (b >= 32 && b < 127)
            out.append(QChar(b));
        else if (b == '\r' || b == '\n' || b == '\t')
            out.append(QChar(b));
        else
            out.append(QChar(u'.'));
    }
    return out;
}

QString TextCodec::normalizeLineEndings(const QString &text)
{
    QString out = text;
    out.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    out.replace(QChar(u'\r'), QChar(u'\n'));
    return out;
}

} // namespace ioview
