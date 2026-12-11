// SPDX-License-Identifier: MPL-2.0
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

    /// Validate hex text without decoding — returns true when valid; false with error string set.
    /// Useful for UI feedback before committing to a decode.
    static bool validateHex(const QString &text, QString *error = nullptr);

    /// Count hex digits in text (for length checks / validation without decoding).
    static int hexDigitCount(const QString &text);

    /// Encode as space-separated uppercase hex: "48 65 6C".
    static QString toSpacedHex(const QByteArray &data);

    /// Encode bytes with configurable separator (default space): "48 65 6C" or "48,65,6C".
    static QString toHex(const QByteArray &data, QChar separator = QChar(u' '));

    /// Configurable bytes-per-row dump with offset and ASCII gutter (default 16; can be 8/32/64).
    /// "00000010  48 65 ...  |Hello...|". Offset is the stream offset.
    static QString toHexDump(const QByteArray &data, int bytesPerRow = 16, quint64 baseOffset = 0);

    /// Decode C-style escapes (\r \n \t \\ \0 \a \b \f \v \\xNN) into bytes.
    /// Used for ASCII-mode transmission.
    static QByteArray fromEscapedAscii(const QString &text);

    /// Encode bytes for Mixed view: printable ASCII as-is, rest as <XX>.
    /// Configurable printable range (default 32–127).
    static QString toMixed(const QByteArray &data, int lo = 32, int hi = 127);
};

} // namespace ioview
