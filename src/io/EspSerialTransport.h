// SPDX-License-Identifier: MPL-2.0
// IOViewPro — EspTransport over a dedicated SerialPortBackend.
// Used by the ESP utilities panel; owns its backend (recreated on baud switch).
#pragma once

#include "core/EspTransport.h"
#include "core/PortSettings.h"

#include <QByteArray>
#include <QMutex>
#include <QObject>
#include <QWaitCondition>

namespace ioview {

class SerialPortBackend;

/// Blocking EspTransport backed by a serial port. RX bytes arrive via the
/// backend's signal on its reader thread and are queued for readSome().
/// All methods are safe to call from one worker thread at a time.
class EspSerialTransport : public QObject, public EspTransport {
    Q_OBJECT
public:
    explicit EspSerialTransport(QObject *parent = nullptr);
    ~EspSerialTransport() override;

    /// (Re)open with the given line settings (baud included). Closes any
    /// previous port first. Returns false with *error on failure.
    bool open(const SerialSettings &settings, QString *error = nullptr);
    void close();
    bool isOpen() const { return m_backend != nullptr; }
    SerialPortBackend *backend() const { return m_backend; }

    bool writeAll(const QByteArray &data) override;
    int readSome(QByteArray &out, int maxBytes, int timeoutMs) override;

private:
    void onBytes(const QByteArray &data);
    void drainRx();

    SerialSettings m_settings;
    SerialPortBackend *m_backend = nullptr; // owned via QObject parentage
    QMutex m_rxMutex;
    QWaitCondition m_rxReady;
    QByteArray m_rxQueue;
};

} // namespace ioview
