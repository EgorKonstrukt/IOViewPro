// SPDX-License-Identifier: MPL-2.0
// IOViewPro — EspTransport over any AbstractPort (caller owns the backend).
// RX bytes are queued from the backend reader thread for blocking reads.
#pragma once

#include "core/EspTransport.h"

#include <QByteArray>
#include <QMutex>
#include <QObject>
#include <QWaitCondition>

namespace ioview {

class AbstractPort;

class BytePipeTransport : public QObject, public EspTransport {
    Q_OBJECT
public:
    explicit BytePipeTransport(QObject *parent = nullptr);

    /// Attach a backend (not owned). Disconnects any previous one.
    void attach(AbstractPort *port);
    void detach();

    bool writeAll(const QByteArray &data) override;
    int readSome(QByteArray &out, int maxBytes, int timeoutMs) override;

private:
    void onBytes(const QByteArray &data);
    void drainRx();

    AbstractPort *m_port = nullptr;
    QMutex m_rxMutex;
    QWaitCondition m_rxReady;
    QByteArray m_rxQueue;
};

} // namespace ioview
