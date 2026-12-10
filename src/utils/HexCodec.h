// SPDX-License-Identifier: MIT
// IOViewPro — tolerant hex codec (parsing user input + rendering dumps).
#pragma once

#include <QByteArray>
#include <QString>

namespace ioview {

/// Result of parsing user-supplied hex text.
struct HexParseResult {
    QByteArray bytes;   ///< Decoded payload on success.
    bool ok = false;    ///< False when input contains illegal tokens.
    QString error;      ///< Human-readable reason when !ok.
    int errorPos = -1;  ///< Character offset of the offending token (or input length for odd-nibble cases).
};

/// Hex encoding / decoding utilities.
///
/// Accepted input forms (all equivalent): "48 65 6C", "48,65,6C",
/// "0x48 0x65", "48656C", "48-65-6C". Whitespace, commas, semicolons,
/// colons and dashes are treated as separators and ignored.
class HexCodec {
public:
    /// Parse free-form hex text. Empty input yields empty success.
    static HexParseResult parse(const QString &text);

    /// Encode as space-separated uppercase hex: "48 65 6C".
    static QString toSpacedHex(const QByteArray &data);

    /// Classic 16-bytes-per-row dump with offset and ASCII gutter:
    /// "00000010  48 65 ...  |Hello...|". Offset is the stream offset.
    static QString toHexDump(const QByteArray &data, quint64 baseOffset = 0);

    /// Decode C-style escapes (\\r \\n \\t \\\\ \\0 \\xNN) into bytes.
    /// Used for ASCII-mode transmission.
    static QByteArray fromEscapedAscii(const QString &text);

    /// Encode bytes for Mixed view: printable ASCII as-is, rest as <XX>.
    static QString toMixed(const QByteArray &data);
};

} // namespace ioview
