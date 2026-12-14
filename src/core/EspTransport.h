// SPDX-License-Identifier: MPL-2.0
// IOViewPro — byte transport abstraction for the ESP ROM loader client.
// The UI binds a real serial backend; tests bind a scripted fake.
#pragma once

#include <QByteArray>

namespace ioview {

/// Minimal blocking byte pipe used by EspLoader.
class EspTransport {
public:
    virtual ~EspTransport() = default;

    /// Write all bytes (blocking). False when the transport is broken/closed.
    virtual bool writeAll(const QByteArray &data) = 0;
    /// Append up to `maxBytes` received bytes within timeoutMs.
    /// Returns bytes appended (0 on timeout), or -1 on transport error.
    virtual int readSome(QByteArray &out, int maxBytes, int timeoutMs) = 0;
};

} // namespace ioview
