// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MainWindow: docks, menus, session wiring, persistence.
#pragma once

#include <QMainWindow>
#include <QVector>

class QAction;
class QLabel;
class QTimer;

namespace ioview {

class ConnectionPanel;
class ControllerPanel;
class McpServer;
class MonitorView;
class SendPanel;
class SerialPortBackend;
class Session;
class SettingsStore;
class StatsPanel;
class UsbPanel;

/// Application shell.
///
/// Owns the Session and all docks, wires panel signals to session slots,
/// persists geometry/settings/macros on close. Transport specifics stay
/// behind AbstractPort, except the serial-only line controls
/// (DTR/RTS/BREAK/modem lines), which cast to SerialPortBackend explicitly.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    /// Apply command-line startup options (empty/false values are ignored):
    /// preselect a serial port, optionally connect and start logging at once.
    void applyStartupOptions(const QString &portName, int baud, bool connectNow, const QString &logPath,
                             bool mcpOn = false, int mcpPort = 0);

    /// Start/stop the localhost MCP server and persist the preference.
    void setMcpEnabled(bool enabled);
    bool mcpListening() const;
    QString mcpEndpoint() const;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onConnectRequested();
    void onDisconnectRequested();
    void onConnectionChanged(bool open);
    void onStatusMessage(const QString &message);
    void onTransmitError(const QString &message);
    void onDtrToggled(bool on);
    void onRtsToggled(bool on);
    void onBreakRequested();
    void onEspBootRequested();
    void onEspRunRequested();
    void onEspStep();
    void onPollModemLines();
    void onStartLogging();
    void onStopLogging();
    void onExportView();
    void onSaveCaptureCsv();
    void onSaveCaptureTsv();
    void onClearAll();
    void onShowCrcTools();
    void onShowAbout();

private:
    void buildMenus();
    void buildToolbar();
    void buildStatusBar();
    void restoreAll();
    void rebuildPortFromPanel();
    void startLoggingTo(const QString &path);
    void saveCaptureDialog(bool csv);
    void updateMcpUi();

    /// One DTR/RTS state applied after `delayMs` before the next step.
    struct LineStep {
        bool dtr = false;
        bool rts = false;
        int delayMs = 0;
    };
    void startEspSequence(const QVector<LineStep> &steps, const QString &doneMessage);

    Session *m_session = nullptr;
    SettingsStore *m_store = nullptr;
    McpServer *m_mcp = nullptr;
    QAction *m_mcpAction = nullptr;
    QAction *m_themeAction = nullptr;
    // Shared by the menus and the toolbar (one QAction per command).
    QAction *m_connectAction = nullptr;
    QAction *m_disconnectAction = nullptr;
    QAction *m_clearAction = nullptr;
    QAction *m_startLogAction = nullptr;
    QAction *m_crcAction = nullptr;
    ConnectionPanel *m_conn = nullptr;
    ControllerPanel *m_controller = nullptr;
    MonitorView *m_monitor = nullptr;
    SendPanel *m_send = nullptr;
    StatsPanel *m_stats = nullptr;
    UsbPanel *m_usb = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusText = nullptr;
    QLabel *m_statusStats = nullptr;
    QLabel *m_logLabel = nullptr; ///< Persistent "● REC <file>" while logging.
    QLabel *m_mcpLabel = nullptr; ///< Persistent "MCP :4721" while the MCP server listens.
    QTimer *m_modemTimer = nullptr;
    QTimer *m_espTimer = nullptr; ///< Drives the non-blocking ESP32 reset sequences.
    QVector<LineStep> m_espSteps;
    int m_espIndex = 0;
    QString m_espDoneMessage;
    bool m_lastDtr = true;
    bool m_lastRts = false;
};

} // namespace ioview
