// SPDX-License-Identifier: MIT
// IOViewPro — TCP client transport (outgoing connection to a device).
#pragma once

#include "core/PortSettings.h"
#include "io/AbstractPort.h"

#include <QTcpSocket>

namespace ioview {

/// Outgoing TCP connection (e.g. ESP32 socket server, networked scope).
class TcpClientBackend : public AbstractPort {
    Q_OBJECT
public:
    explicit TcpClientBackend(TcpClientSettings settings, QObject *parent = nullptr);

    QString displayName() const override;
    PortType type() const override { return PortType::TcpClient; }
    bool isOpen() const override;

    bool open() override;
    void close() override;
    qint64 write(const QByteArray &data) override;

private slots:
    void onReadyRead();
    void onError(QAbstractSocket::SocketError code);

private:
    TcpClientSettings m_settings;
    QTcpSocket m_socket;
};

} // namespace ioview
