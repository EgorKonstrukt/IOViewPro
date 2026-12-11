// SPDX-License-Identifier: MPL-2.0
// IOViewPro — TCP server transport (device connects to us; N clients multiplexed).
#pragma once

#include "core/PortSettings.h"
#include "io/AbstractPort.h"

#include <QTcpServer>
#include <QTcpSocket>
#include <QVector>

namespace ioview {

/// Listening socket: every accepted peer streams into the same session with
/// its endpoint as the entry source. Write() broadcasts to all peers.
class TcpServerBackend : public AbstractPort {
    Q_OBJECT
public:
    explicit TcpServerBackend(TcpServerSettings settings, QObject *parent = nullptr);

    QString displayName() const override;
    PortType type() const override { return PortType::TcpServer; }
    bool isOpen() const override;
    QString extraStatus() const override;

    bool open() override;
    void close() override;
    qint64 write(const QByteArray &data) override;

private slots:
    void onNewConnection();

private:
    TcpServerSettings m_settings;
    QTcpServer m_server;
    QVector<QTcpSocket *> m_clients;
};

} // namespace ioview
