// SPDX-License-Identifier: MIT
// IOViewPro — ConnectionPanel: backend picker + per-transport settings.
#pragma once

#include "core/PortSettings.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;

namespace ioview {

/// Left-dock control: transport selector, stacked config pages, connect
/// button, auto-reconnect and DTR/RTS. Emits ready-to-use settings structs;
/// MainWindow builds the backend via PortFactory (panel never owns I/O).
class ConnectionPanel : public QWidget {
    Q_OBJECT
public:
    explicit ConnectionPanel(QWidget *parent = nullptr);

    PortType currentType() const;
    SerialSettings serialSettings() const;
    TcpClientSettings tcpClientSettings() const;
    TcpServerSettings tcpServerSettings() const;
    UdpSettings udpSettings() const;
    bool autoReconnect() const;

    void setConnected(bool connected, const QString &status);
    void refreshPorts();

    void loadFromStore(const SerialSettings &s, const TcpClientSettings &tc,
                       const TcpServerSettings &ts, const UdpSettings &u,
                       PortType last, bool autoRe);

signals:
    void connectRequested();
    void disconnectRequested();

private:
    void buildSerialPage();
    void buildTcpClientPage();
    void buildTcpServerPage();
    void buildUdpPage();

    QComboBox *m_typeBox = nullptr;
    QStackedWidget *m_stack = nullptr;
    QPushButton *m_connectBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QCheckBox *m_autoRe = nullptr;

    // Serial page.
    QComboBox *m_portBox = nullptr;
    QComboBox *m_baudBox = nullptr;
    QComboBox *m_dataBox = nullptr;
    QComboBox *m_parityBox = nullptr;
    QComboBox *m_stopBox = nullptr;
    QComboBox *m_flowBox = nullptr;
    QCheckBox *m_dtrBox = nullptr;
    QCheckBox *m_rtsBox = nullptr;

    // TCP client page.
    QLineEdit *m_tcHost = nullptr;
    QSpinBox *m_tcPort = nullptr;

    // TCP server page.
    QSpinBox *m_tsPort = nullptr;
    QSpinBox *m_tsMax = nullptr;

    // UDP page.
    QSpinBox *m_udpLocal = nullptr;
    QLineEdit *m_udpHost = nullptr;
    QSpinBox *m_udpRemote = nullptr;

    bool m_connected = false;
};

} // namespace ioview
