// SPDX-License-Identifier: MPL-2.0
// IOViewPro — the single contract every transport backend implements.
#pragma once

#include "core/PortSettings.h"

#include <QByteArray>
#include <QObject>
#include <QString>

namespace ioview {

/// Uniform interface for Serial / TCP-client / TCP-server / UDP transports.
///
/// Threading: implementations may emit bytesReceived() from a worker thread.
/// Session (the only consumer) is thread-safe for that path; all other calls
/// happen on the GUI thread.
class AbstractPort : public QObject {
    Q_OBJECT
public:
    explicit AbstractPort(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    /// Human label for the view and logs, e.g. "COM3 @ 115200" or "TCP 10.0.0.5:3333".
    virtual QString displayName() const = 0;
    virtual PortType type() const = 0;
    virtual bool isOpen() const = 0;

    /// Extra one-line state for the status bar (line states, peer list...).
    virtual QString extraStatus() const { return {}; }

    // -- serial line control (serial transports only; defaults refuse) -------
    /// Live modem-input states (CTS/DSR/DCD/RI). valid=false when unsupported.
    struct ModemLines {
        bool cts = false;
        bool dsr = false;
        bool dcd = false;
        bool ri = false;
        bool valid = false;
    };
    virtual bool setDtr(bool /*on*/) { return false; }
    virtual bool setRts(bool /*on*/) { return false; }
    /// Assert BREAK for ms milliseconds (blocking, short).
    virtual bool sendBreak(int /*ms*/ = 250) { return false; }
    virtual ModemLines modemLines() const { return {}; }

public slots:
    /// Open with the settings supplied at construction. Emits opened() or
    /// errorOccurred() exactly once per call (false return + signal).
    virtual bool open() = 0;
    virtual void close() = 0;
    /// Queue bytes for transmission. Returns bytes accepted, -1 on failure.
    /// Backends that emit errorOccurred() for a failed write MUST emit it
    /// synchronously before returning so Session can count the failure once.
    /// A positive return may accompany a synchronous errorOccurred() when only
    /// part of the buffer was accepted. A 0 return means no bytes were accepted
    /// and no error was reported.
    virtual qint64 write(const QByteArray &data) = 0;

signals:
    void opened();
    void closed();
    /// Fatal or notable condition; Session shows it, auto-reconnect reacts to closes.
    void errorOccurred(const QString &message);
    /// Raw chunk from the device/peer. May be emitted from any thread.
    void bytesReceived(const QByteArray &data, const QString &source = {});
    void bytesWritten(qint64 bytes);
};

} // namespace ioview
