// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ConnectionPanel: backend picker + per-transport settings.
#pragma once

#include "core/PortSettings.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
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
    /// Switch to the Serial page and preselect a port/baud (CLI startup).
    void setSerialSelection(const QString &portName, int baud);
    /// Backend-specific one-liner (line format, TCP client count, …).
    void setExtraStatus(const QString &text);

    /// Live modem-input LEDs (CTS/DSR/DCD/RI). valid=false greys them out.
    void setModemLines(bool cts, bool dsr, bool dcd, bool ri, bool valid);
    /// Reflect externally changed DTR/RTS (e.g. after ESP32 sequences).
    void syncLineButtons(bool dtr, bool rts);

    void loadFromStore(const SerialSettings &s, const TcpClientSettings &tc,
                       const TcpServerSettings &ts, const UdpSettings &u,
                       PortType last, bool autoRe);

signals:
    void connectRequested();
    void disconnectRequested();
    void dtrToggled(bool on);
    void rtsToggled(bool on);
    void breakRequested();
    void espBootRequested(); ///< ESP32: GPIO0=LOW + reset → ROM download mode.
    void espRunRequested();  ///< ESP32: reset into flashed firmware.

private:
    /// Select the combo item whose data() equals value (no-op when absent).
    static void selectByData(QComboBox *box, int value);

    void buildSerialPage();
    void buildTcpClientPage();
    void buildTcpServerPage();
    void buildUdpPage();
    void refreshPorts();

    QComboBox *m_typeBox = nullptr;
    QStackedWidget *m_stack = nullptr;
    QPushButton *m_connectBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QCheckBox *m_autoRe = nullptr;
    QLabel *m_extraLabel = nullptr; ///< extraStatus() of the live backend.

    // Serial page.
    QComboBox *m_presetBox = nullptr;
    QComboBox *m_portBox = nullptr;
    QComboBox *m_baudBox = nullptr;
    QComboBox *m_dataBox = nullptr;
    QComboBox *m_parityBox = nullptr;
    QComboBox *m_stopBox = nullptr;
    QComboBox *m_flowBox = nullptr;
    QCheckBox *m_dtrBox = nullptr;
    QCheckBox *m_rtsBox = nullptr;
    QPushButton *m_dtrBtn = nullptr;    ///< Live DTR toggle (connected only).
    QPushButton *m_rtsBtn = nullptr;    ///< Live RTS toggle (connected only).
    QPushButton *m_breakBtn = nullptr;  ///< Momentary BREAK (connected only).
    QPushButton *m_espBootBtn = nullptr;
    QPushButton *m_espRunBtn = nullptr;
    QLabel *m_ctsLed = nullptr;
    QLabel *m_dsrLed = nullptr;
    QLabel *m_dcdLed = nullptr;
    QLabel *m_riLed = nullptr;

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
