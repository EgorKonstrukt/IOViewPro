// SPDX-License-Identifier: MPL-2.0
#include "utils/TextCodec.h"

namespace ioview {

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

} // namespace ioview
