// SPDX-License-Identifier: MPL-2.0
// IOViewPro — TCP client transport (outgoing connection to a device).
#pragma once

#include "core/PortSettings.h"
#include "io/AbstractPort.h"

#include <QTcpSocket>
#include <QTimer>

namespace ioview {

/// Outgoing TCP connection (e.g. ESP32 socket server, networked scope).
///
/// open() starts a non-blocking connect and returns immediately: opened() or
/// errorOccurred() follows asynchronously, so the GUI thread never waits for
/// the network. A connect attempt is bounded by TcpClientSettings::timeoutMs.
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
    void onConnected();
    void onConnectTimeout();

private:
    void abortQuietly();

    TcpClientSettings m_settings;
    QTcpSocket m_socket;
    QTimer m_connectTimer;
    bool m_pending = false; ///< A connect attempt is in flight.
    bool m_openedEmitted = false; ///< opened() was emitted and not yet matched by closed().
    bool m_closing = false; ///< Suppresses errorOccurred() caused by our own abort().
};

} // namespace ioview
