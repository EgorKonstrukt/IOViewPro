// SPDX-License-Identifier: MPL-2.0
// IOViewPro — UDP transport (bound socket, datagram = one traffic entry).
#pragma once

#include "core/PortSettings.h"
#include "io/AbstractPort.h"

#include <QHostAddress>
#include <QUdpSocket>

namespace ioview {

/// Connectionless UDP: receives from any sender on the bound port, transmits
/// to the configured default remote. Each datagram becomes one TrafficEntry.
class UdpBackend : public AbstractPort {
    Q_OBJECT
public:
    explicit UdpBackend(UdpSettings settings, QObject *parent = nullptr);

    QString displayName() const override;
    PortType type() const override { return PortType::Udp; }
    bool isOpen() const override;

    bool open() override;
    void close() override;
    qint64 write(const QByteArray &data) override;

private slots:
    void onReadyRead();

private:
    UdpSettings m_settings;
    QUdpSocket m_socket;
    QHostAddress m_remote; ///< Resolved remote (IP given directly, or looked up).
    bool m_open = false;
    int m_lookupId = -1;
    bool m_lookupPending = false;
    quint64 m_lookupGeneration = 0;
};

} // namespace ioview
