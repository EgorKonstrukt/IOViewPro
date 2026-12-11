// SPDX-License-Identifier: MPL-2.0
// IOViewPro — small text helpers for the terminal view and transmitter.
#pragma once

#include <QByteArray>
#include <QString>

namespace ioview {

/// Text utilities shared by MonitorView (rendering) and SendPanel (encoding).
class TextCodec {
public:
    /// True for bytes safely shown in Text mode (printable ASCII + \r\n\t).
    static bool isPrintableAscii(quint8 b);

    /// Sanitize a byte stream for Text mode: non-printables become '.'.
    /// Line breaks are preserved so terminal output keeps its shape.
    static QString toDisplayText(const QByteArray &data);

    /// Normalize any line-ending mix to "\n" for internal handling.
    static QString normalizeLineEndings(const QString &text);
};

} // namespace ioview
