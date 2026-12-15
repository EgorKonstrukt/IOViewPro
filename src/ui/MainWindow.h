// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MainWindow: docks, menus, session wiring, persistence.
#pragma once

#include "core/CaptureTrigger.h"

#include <QMainWindow>
#include <QVector>

class QAction;
class QLabel;
class QTimer;

namespace ioview {

class ConnectionPanel;
class ControllerPanel;
class EspPanel;
class LuaEngine;
class ProgrammerPanel;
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
    void onStartLogging();
    void onStopLogging();
    void onExportView();
    void onSaveCaptureCsv();
    void onSaveCaptureTsv();
    void onSaveCaptureBinary();
    void onLoadCapture();
    void onExportSendsAsLua();
    void onRunLuaScript();
    void onClearAll();
    void onTriggersRequested();
    void onShowCrcTools();
    void onShowAbout();

private:
    void buildDocks();
    void buildMenus();
    void buildToolbar();
    void buildStatusBar();
    void restoreAll();
    /// 2.0 clean-slate prompt shown while legacy v1/ settings exist.
    void checkLegacySettings();
    void rebuildPortFromPanel();
    void startLoggingTo(const QString &path);
    void saveCaptureDialog(bool csv);
    void updateMcpUi();

    Session *m_session = nullptr;
    SettingsStore *m_store = nullptr;
    McpServer *m_mcp = nullptr;
    LuaEngine *m_lua = nullptr; ///< Lazily created for File > Run Lua script.
    QAction *m_mcpAction = nullptr;
    // Shared by the menus and the toolbar (one QAction per command).
    QAction *m_connectAction = nullptr;
    QAction *m_disconnectAction = nullptr;
    QAction *m_clearAction = nullptr;
    QAction *m_startLogAction = nullptr;
    QAction *m_crcAction = nullptr;
    ConnectionPanel *m_conn = nullptr;
    ControllerPanel *m_controller = nullptr;
    EspPanel *m_espPanel = nullptr;
    ProgrammerPanel *m_programmerPanel = nullptr;
    MonitorView *m_monitor = nullptr;
    SendPanel *m_send = nullptr;
    StatsPanel *m_stats = nullptr;
    UsbPanel *m_usb = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusText = nullptr;
    QLabel *m_statusStats = nullptr;
    QLabel *m_logLabel = nullptr; ///< Persistent "● REC <file>" while logging.
    QLabel *m_mcpLabel = nullptr; ///< Persistent "MCP :4721" while the MCP server listens.
    QVector<CaptureTriggerRule> m_triggerRules;
};

} // namespace ioview
