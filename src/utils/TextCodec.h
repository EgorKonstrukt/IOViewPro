// SPDX-License-Identifier: MPL-2.0
// IOViewPro — small text helpers for the terminal view and transmitter.
#pragma once

#include <QByteArray>
#include <QString>

namespace ioview {

/// Text utilities shared by MonitorView (rendering) and SendPanel (encoding).
class TextCodec {
public:
    /// Sanitize a byte stream for Text mode: non-printables become '.'.
    /// Line breaks are preserved so terminal output keeps its shape.
    static QString toDisplayText(const QByteArray &data);
};

} // namespace ioview
