// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MainWindow implementation.
#include "ui/MainWindow.h"

#include "app/Application.h"
#include "core/McpServer.h"
#include "core/Session.h"
#include "core/SettingsStore.h"
#include "io/PortFactory.h"
#include "io/SerialPortBackend.h"
#include "ui/ConnectionPanel.h"
#include "ui/ControllerPanel.h"
#include "ui/CrcToolDialog.h"
#include "ui/IconLoader.h"
#include "ui/MonitorView.h"
#include "ui/SendPanel.h"
#include "ui/StatsPanel.h"
#include "ui/UsbPanel.h"

#include <QAction>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>

namespace ioview {

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_session(new Session(this))
    , m_store(new SettingsStore())
{
    setWindowTitle(tr("IOViewPro"));
    setMinimumSize(960, 640);

    m_session->setAutoReconnect(m_store->autoReconnect());
    m_mcp = new McpServer(m_session, this);
    connect(m_mcp, &McpServer::statusChanged, this, [this](bool, quint16) { updateMcpUi(); });

    // -- center: monitor -------------------------------------------------------
    m_monitor = new MonitorView(this);
    setCentralWidget(m_monitor);
    connect(m_session, &Session::entriesReady, m_monitor, &MonitorView::appendEntries);
    connect(m_monitor, &MonitorView::viewModeChanged, this, [this](int m) { m_store->setViewMode(m); });
    connect(m_monitor, &MonitorView::hexBytesPerRowChanged, this, [this](int b) { m_store->setHexBytesPerRow(b); });
    connect(m_monitor, &MonitorView::timestampToggled, this, [this](bool on) { m_store->setShowTimestamp(on); });
    connect(m_monitor, &MonitorView::lineWrapToggled, this, [this](bool on) { m_store->setLineWrap(on); });
    connect(m_monitor, &MonitorView::relativeTimestampToggled, this,
            [this](bool on) { m_store->setRelativeTimestamp(on); });

    // -- docks -----------------------------------------------------------------
    m_conn = new ConnectionPanel(this);
    auto *connDock = new QDockWidget(tr("Connection"), this);
    connDock->setObjectName(QStringLiteral("dockConnection"));
    connDock->setWidget(m_conn);
    addDockWidget(Qt::LeftDockWidgetArea, connDock);
    connect(m_conn, &ConnectionPanel::connectRequested, this, &MainWindow::onConnectRequested);
    connect(m_conn, &ConnectionPanel::disconnectRequested, this, &MainWindow::onDisconnectRequested);
    connect(m_conn, &ConnectionPanel::dtrToggled, this, &MainWindow::onDtrToggled);
    connect(m_conn, &ConnectionPanel::rtsToggled, this, &MainWindow::onRtsToggled);
    connect(m_conn, &ConnectionPanel::breakRequested, this, &MainWindow::onBreakRequested);
    connect(m_conn, &ConnectionPanel::espBootRequested, this, &MainWindow::onEspBootRequested);
    connect(m_conn, &ConnectionPanel::espRunRequested, this, &MainWindow::onEspRunRequested);

    m_modemTimer = new QTimer(this);
    m_modemTimer->setInterval(250);
    connect(m_modemTimer, &QTimer::timeout, this, &MainWindow::onPollModemLines);

    m_send = new SendPanel(m_session, this);
    auto *sendDock = new QDockWidget(tr("Transmit"), this);
    sendDock->setObjectName(QStringLiteral("dockTransmit"));
    sendDock->setWidget(m_send);
    addDockWidget(Qt::BottomDockWidgetArea, sendDock);
    connect(m_send, &SendPanel::transmitError, this, &MainWindow::onTransmitError);
    connect(m_send, &SendPanel::fileTransferProgress, this, [this](qint64 sent, qint64 total) {
        statusBar()->showMessage(tr("Sending file… %1 / %2 bytes").arg(sent).arg(total), 3000);
    });
    connect(m_send, &SendPanel::fileTransferFinished, this, [this](bool ok, qint64 sent) {
        if (ok)
            onStatusMessage(tr("File sent (%1 bytes).").arg(sent));
    });

    m_stats = new StatsPanel(m_session, this);
    auto *statsDock = new QDockWidget(tr("Statistics"), this);
    statsDock->setObjectName(QStringLiteral("dockStats"));
    statsDock->setWidget(m_stats);
    addDockWidget(Qt::RightDockWidgetArea, statsDock);

    m_usb = new UsbPanel(this);
    auto *usbDock = new QDockWidget(tr("USB devices"), this);
    usbDock->setObjectName(QStringLiteral("dockUsb"));
    usbDock->setWidget(m_usb);
    addDockWidget(Qt::RightDockWidgetArea, usbDock);

    m_controller = new ControllerPanel(m_session, m_store, this);
    auto *controllerDock = new QDockWidget(tr("Controller"), this);
    controllerDock->setObjectName(QStringLiteral("dockController"));
    controllerDock->setWidget(m_controller);
    addDockWidget(Qt::RightDockWidgetArea, controllerDock);
    connect(m_controller, &ControllerPanel::transmitError, this, &MainWindow::onTransmitError);
    connect(m_session, &Session::entriesReady, m_controller, &ControllerPanel::onEntries);
    m_mcp->setControllerLister([this] {
        QJsonArray arr;
        for (const ControllerWidget &w : m_controller->widgets()) {
            QJsonObject obj;
            obj.insert(QStringLiteral("id"), w.id);
            obj.insert(QStringLiteral("type"), w.type);
            obj.insert(QStringLiteral("name"), w.name);
            obj.insert(QStringLiteral("value"), w.value);
            obj.insert(QStringLiteral("checked"), w.checked);
            arr.append(obj);
        }
        return arr;
    });
    m_mcp->setControllerInvoker([this](const QString &id, const QString &value, QString *error) {
        return m_controller->activateWidget(id, value, error);
    });

    connect(m_session, &Session::connectionChanged, this, &MainWindow::onConnectionChanged);
    connect(m_session, &Session::statusMessage, this, &MainWindow::onStatusMessage);

    buildMenus();
    buildToolbar();
    buildStatusBar();
    restoreAll();
}

MainWindow::~MainWindow()
{
    delete m_store; // SettingsStore is heap-allocated without QObject parent — must delete manually
}

void MainWindow::restoreAll()
{
    m_conn->loadFromStore(m_store->serial(), m_store->tcpClient(), m_store->tcpServer(),
                          m_store->udp(), m_store->lastPortType(), m_store->autoReconnect());
    m_monitor->setViewMode(static_cast<MonitorView::ViewMode>(m_store->viewMode()));
    m_monitor->setHexBytesPerRow(m_store->hexBytesPerRow());
    m_monitor->setLineWrap(m_store->lineWrap());
    m_monitor->setRelativeTimestamp(m_store->relativeTimestamp());
    m_monitor->setShowTimestamp(m_store->showTimestamp());
    m_send->setMacros(m_store->macros());
    Application::applyTheme(m_store->darkTheme());
    if (m_themeAction) {
        const QSignalBlocker blocker(m_themeAction);
        m_themeAction->setChecked(m_store->darkTheme());
    }
    if (!m_store->windowGeometry().isEmpty())
        restoreGeometry(m_store->windowGeometry());
    if (!m_store->windowState().isEmpty())
        restoreState(m_store->windowState());
    if (m_store->mcpEnabled()) {
        QString error;
        if (!m_mcp->start(m_store->mcpPort(), &error)) {
            m_store->setMcpEnabled(false);
            statusBar()->showMessage(tr("MCP server failed to start: %1").arg(error), 5000);
        }
    }
    updateMcpUi();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    m_session->disconnectPort();
    m_store->setWindowGeometry(saveGeometry());
    m_store->setWindowState(saveState());
    m_store->setLastPortType(m_conn->currentType());
    m_store->setSerial(m_conn->serialSettings());
    m_store->setTcpClient(m_conn->tcpClientSettings());
    m_store->setTcpServer(m_conn->tcpServerSettings());
    m_store->setUdp(m_conn->udpSettings());
    m_store->setAutoReconnect(m_conn->autoReconnect());
    m_store->setViewMode(static_cast<int>(m_monitor->viewMode()));
    m_store->setShowTimestamp(m_monitor->showTimestamp());
    m_store->setMacros(m_send->macros());
    m_store->setMcpEnabled(m_mcp->isListening());
    if (m_mcp->isListening())
        m_store->setMcpPort(m_mcp->port());
    event->accept();
}

void MainWindow::applyStartupOptions(const QString &portName, int baud, bool connectNow, const QString &logPath,
                                     bool mcpOn, int mcpPort)
{
    if (!portName.isEmpty()) {
        m_conn->setSerialSelection(portName, baud);
        if (connectNow)
            onConnectRequested();
    }
    if (!logPath.isEmpty())
        startLoggingTo(logPath);
    if (mcpPort > 0 && mcpPort <= 65535)
        m_store->setMcpPort(static_cast<quint16>(mcpPort));
    if (mcpOn)
        setMcpEnabled(true);
}

void MainWindow::setMcpEnabled(bool enabled)
{
    if (enabled) {
        QString error;
        if (!m_mcp->start(m_store->mcpPort(), &error)) {
            QMessageBox::warning(this, tr("MCP server"), tr("Cannot listen on 127.0.0.1:%1\n\n%2")
                                      .arg(m_store->mcpPort()).arg(error));
            updateMcpUi();
            return;
        }
        m_store->setMcpEnabled(true);
        onStatusMessage(tr("MCP server listening at %1").arg(mcpEndpoint()));
    } else {
        m_mcp->stop();
        m_store->setMcpEnabled(false);
        onStatusMessage(tr("MCP server stopped."));
    }
    updateMcpUi();
}

bool MainWindow::mcpListening() const
{
    return m_mcp && m_mcp->isListening();
}

QString MainWindow::mcpEndpoint() const
{
    return m_mcp ? m_mcp->endpoint() : QString();
}

void MainWindow::updateMcpUi()
{
    const bool listening = mcpListening();
    if (m_mcpAction) {
        const QSignalBlocker blocker(m_mcpAction);
        m_mcpAction->setChecked(listening);
        m_mcpAction->setToolTip(listening ? tr("Listening at %1").arg(mcpEndpoint())
                                          : tr("Serve MCP tools for LLM clients on 127.0.0.1"));
    }
    if (m_mcpLabel) {
        m_mcpLabel->setText(listening ? tr("MCP :%1").arg(m_mcp->port()) : QString());
        m_mcpLabel->setToolTip(listening ? mcpEndpoint() : QString());
    }
}

void MainWindow::rebuildPortFromPanel()
{
    AbstractPort *port = nullptr;
    switch (m_conn->currentType()) {
    case PortType::Serial:
        port = PortFactory::createSerial(m_conn->serialSettings());
        break;
    case PortType::TcpClient:
        port = PortFactory::createTcpClient(m_conn->tcpClientSettings());
        break;
    case PortType::TcpServer:
        port = PortFactory::createTcpServer(m_conn->tcpServerSettings());
        break;
    case PortType::Udp:
        port = PortFactory::createUdp(m_conn->udpSettings());
        break;
    }
    if (!port) {
        onStatusMessage(tr("Failed to create transport."));
        return;
    }
    m_session->setPort(port);
    m_session->setAutoReconnect(m_conn->autoReconnect());
}

void MainWindow::onConnectRequested()
{
    rebuildPortFromPanel();
    if (!m_session->connectPort()) {
        // Error text already published via statusMessage; reflect disconnected UI.
        onConnectionChanged(false);
    }
}

void MainWindow::onDisconnectRequested()
{
    m_session->disconnectPort();
}

void MainWindow::onConnectionChanged(bool open)
{
    const QString label = open ? m_session->displayName() : tr("Disconnected");
    setWindowTitle(open ? tr("IOViewPro — %1").arg(label) : QStringLiteral("IOViewPro"));
    m_conn->setConnected(open, label);
    if (open) {
        // Snapshot the asserted lines so ESP32 sequences restore them after.
        m_lastDtr = m_conn->serialSettings().dtr;
        m_lastRts = m_conn->serialSettings().rts;
        m_modemTimer->start(); // polls modem lines (serial) or peer status (TCP/UDP)
        onPollModemLines();
    } else {
        m_modemTimer->stop();
    }
    m_statusDot->setText(open ? QStringLiteral("●") : QStringLiteral("○"));
    m_statusDot->setStyleSheet(open ? QStringLiteral("color: #3fb950; font-size: 14px;")
                                    : QStringLiteral("color: #848d97; font-size: 14px;"));
    m_statusText->setText(label);
    onStatusMessage(open ? tr("Connected: %1").arg(label) : tr("Disconnected."));
}

void MainWindow::onStatusMessage(const QString &message)
{
    m_statusText->setText(message);
    if (m_session)
        m_statusStats->setText(tr("RX %1 / TX %2").arg(m_session->rxBytes()).arg(m_session->txBytes()));
}

void MainWindow::onTransmitError(const QString &message)
{
    statusBar()->showMessage(message, 5000);
    QMessageBox::warning(this, tr("Transmit"), message);
}

/// Fetch the live serial backend or report why line control is unavailable.
static SerialPortBackend *liveSerial(Session *session, QString *reason = nullptr)
{
    if (!session || !session->isOpen()) {
        if (reason)
            *reason = MainWindow::tr("Connect first — no open port.");
        return nullptr;
    }
    auto *serial = qobject_cast<SerialPortBackend *>(session->port());
    if (!serial && reason)
        *reason = MainWindow::tr("Line control needs a Serial port (not TCP/UDP).");
    return serial;
}

void MainWindow::onDtrToggled(bool on)
{
    QString reason;
    if (auto *serial = liveSerial(m_session, &reason)) {
        if (serial->setDtr(on)) {
            m_lastDtr = on;
            return;
        }
        reason = tr("DTR toggle failed (driver refused).");
    }
    m_conn->syncLineButtons(m_lastDtr, m_lastRts);
    statusBar()->showMessage(reason, 5000);
}

void MainWindow::onRtsToggled(bool on)
{
    QString reason;
    if (auto *serial = liveSerial(m_session, &reason)) {
        if (serial->setRts(on)) {
            m_lastRts = on;
            return;
        }
        reason = tr("RTS toggle failed (driver refused).");
    }
    m_conn->syncLineButtons(m_lastDtr, m_lastRts);
    statusBar()->showMessage(reason, 5000);
}

void MainWindow::onBreakRequested()
{
    QString reason;
    if (auto *serial = liveSerial(m_session, &reason)) {
        if (serial->sendBreak(250)) {
            onStatusMessage(tr("BREAK sent (250 ms)."));
            return;
        }
        reason = tr("BREAK failed (driver refused).");
    }
    statusBar()->showMessage(reason, 5000);
}

void MainWindow::onEspBootRequested()
{
    // Canonical esptool download-entry sequence for classic devkits where
    // DTR drives GPIO0 and RTS drives EN through the auto-reset circuit.
    startEspSequence({{false, true, 100}, {true, false, 50}, {false, false, 0}},
                     tr("ESP32 reset into ROM download mode — flash with esptool now."));
}

void MainWindow::onEspRunRequested()
{
    // GPIO0 stays high (normal boot); pulse EN and release.
    startEspSequence({{false, m_lastRts, 50}, {false, true, 100}, {false, false, 0}},
                     tr("ESP32 reset — running flashed firmware."));
}

void MainWindow::startEspSequence(const QVector<LineStep> &steps, const QString &doneMessage)
{
    QString reason;
    if (!liveSerial(m_session, &reason)) {
        statusBar()->showMessage(reason, 5000);
        return;
    }
    if (!m_espTimer) {
        m_espTimer = new QTimer(this);
        m_espTimer->setSingleShot(true);
        connect(m_espTimer, &QTimer::timeout, this, &MainWindow::onEspStep);
    }
    m_espTimer->stop();
    m_espSteps = steps;
    m_espIndex = 0;
    m_espDoneMessage = doneMessage;
    onEspStep(); // apply the first step immediately
}

void MainWindow::onEspStep()
{
    // Re-check liveness every step: the user may yank the cable mid-sequence.
    auto *serial = qobject_cast<SerialPortBackend *>(m_session ? m_session->port() : nullptr);
    if (!serial || !serial->isOpen())
        return;
    if (m_espIndex >= m_espSteps.size()) {
        m_conn->syncLineButtons(m_lastDtr, m_lastRts);
        onStatusMessage(m_espDoneMessage);
        return;
    }
    const LineStep &step = m_espSteps.at(m_espIndex++);
    serial->setDtr(step.dtr);
    serial->setRts(step.rts);
    m_lastDtr = step.dtr;
    m_lastRts = step.rts;
    if (m_espIndex < m_espSteps.size())
        m_espTimer->start(step.delayMs);
    else
        onEspStep(); // last step applied: sync buttons + status message now
}

void MainWindow::onPollModemLines()
{
    AbstractPort *port = m_session ? m_session->port() : nullptr;
    if (!port || !port->isOpen()) {
        m_conn->setModemLines(false, false, false, false, false);
        m_conn->setExtraStatus(QString());
        return;
    }
    m_conn->setExtraStatus(port->extraStatus()); // "8-N-1", "3 client(s)", …
    auto *serial = qobject_cast<SerialPortBackend *>(port);
    if (!serial) {
        m_conn->setModemLines(false, false, false, false, false);
        return;
    }
    const auto lines = serial->modemLines();
    m_conn->setModemLines(lines.cts, lines.dsr, lines.dcd, lines.ri, lines.valid);
}

void MainWindow::onStartLogging()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Start session log"), QStringLiteral("ioview.tsv"),
                                                     tr("TSV log (*.tsv);;All files (*)"));
    if (!path.isEmpty())
        startLoggingTo(path);
}

void MainWindow::startLoggingTo(const QString &path)
{
    QString error;
    if (!m_session->startLogging(path, &error)) {
        QMessageBox::warning(this, tr("Logging"), tr("Cannot open log: %1").arg(error));
        return;
    }
    m_logLabel->setText(tr("● REC %1").arg(QFileInfo(path).fileName()));
    m_logLabel->setToolTip(path);
    onStatusMessage(tr("Logging to %1").arg(path));
}

void MainWindow::onStopLogging()
{
    m_session->stopLogging();
    m_logLabel->clear();
    m_logLabel->setToolTip(QString());
    onStatusMessage(tr("Logging stopped."));
}

void MainWindow::onExportView()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Export view"), QStringLiteral("ioview.txt"),
                                                     tr("Text (*.txt);;CSV (*.csv);;All files (*)"));
    if (path.isEmpty())
        return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Export"), tr("Cannot write %1").arg(path));
        return;
    }
    const QByteArray data = m_monitor->exportText().toUtf8();
    const qint64 written = f.write(data);
    if (written != data.size()) {
        const QString why = f.errorString().isEmpty()
            ? tr("%1 of %2 bytes written (disk full?)").arg(written).arg(data.size())
            : f.errorString();
        QMessageBox::warning(this, tr("Export"), tr("Cannot write %1: %2").arg(path, why));
    }
}

void MainWindow::onSaveCaptureCsv()
{
    saveCaptureDialog(true);
}

void MainWindow::onSaveCaptureTsv()
{
    saveCaptureDialog(false);
}

void MainWindow::saveCaptureDialog(bool csv)
{
    const QString path = QFileDialog::getSaveFileName(
        this, csv ? tr("Save capture (CSV)") : tr("Save capture (TSV)"),
        csv ? QStringLiteral("capture.csv") : QStringLiteral("capture.tsv"),
        csv ? tr("CSV (*.csv)") : tr("TSV log (*.tsv)"));
    if (path.isEmpty())
        return;
    QString error;
    const bool ok = csv ? m_session->saveCaptureCsv(path, &error) : m_session->saveCaptureTsv(path, &error);
    if (!ok) {
        QMessageBox::warning(this, tr("Save capture"), tr("Cannot write %1: %2").arg(path, error));
        return;
    }
    onStatusMessage(tr("Capture saved to %1").arg(path));
}

void MainWindow::onClearAll()
{
    m_session->clear();
    m_monitor->clearView();
}

void MainWindow::onShowCrcTools()
{
    CrcToolDialog dlg(this);
    dlg.exec();
}

void MainWindow::onShowAbout()
{
    QMessageBox box(this);
    box.setWindowTitle(tr("About IOViewPro"));
    box.setIconPixmap(QIcon(QStringLiteral(":/app/app-icon.svg")).pixmap(64, 64));
    box.setTextFormat(Qt::RichText);
    box.setText(tr("<b>IOViewPro %1</b><br>Professional low-level USB / COM / TCP / UDP debugger.<br><br>"
                   "Serial: native Win32/termios backend (no QtSerialPort needed).<br>"
                   "Icons: <a href=\"https://github.com/oclero/qlementine-icons\">qlementine-icons</a> (MIT).<br>"
                   "License: MPL-2.0.")
                    .arg(QStringLiteral(IOVIEW_VERSION)));
    box.exec();
}

void MainWindow::buildMenus()
{
    auto *file = menuBar()->addMenu(tr("&File"));
    auto *startLog = file->addAction(tr("Start logging…"));
    startLog->setIcon(IconLoader::icon(QStringLiteral("save")));
    startLog->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));
    connect(startLog, &QAction::triggered, this, &MainWindow::onStartLogging);
    auto *stopLog = file->addAction(tr("Stop logging"));
    connect(stopLog, &QAction::triggered, this, &MainWindow::onStopLogging);
    auto *exportView = file->addAction(tr("Export view…"));
    exportView->setIcon(IconLoader::icon(QStringLiteral("folder-open")));
    connect(exportView, &QAction::triggered, this, &MainWindow::onExportView);
    auto *saveCsv = file->addAction(tr("Save capture as CSV…"));
    connect(saveCsv, &QAction::triggered, this, &MainWindow::onSaveCaptureCsv);
    auto *saveTsv = file->addAction(tr("Save capture as TSV…"));
    connect(saveTsv, &QAction::triggered, this, &MainWindow::onSaveCaptureTsv);
    file->addSeparator();
    auto *quit = file->addAction(tr("E&xit"));
    quit->setShortcut(QKeySequence::Quit);
    connect(quit, &QAction::triggered, this, &QMainWindow::close);

    auto *conn = menuBar()->addMenu(tr("&Connection"));
    auto *go = conn->addAction(tr("&Connect"));
    go->setShortcut(QKeySequence(QStringLiteral("Ctrl+O")));
    connect(go, &QAction::triggered, this, &MainWindow::onConnectRequested);
    auto *stop = conn->addAction(tr("&Disconnect"));
    stop->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    connect(stop, &QAction::triggered, this, &MainWindow::onDisconnectRequested);

    auto *tools = menuBar()->addMenu(tr("&Tools"));
    auto *crc = tools->addAction(tr("&CRC calculator…"));
    crc->setIcon(IconLoader::icon(QStringLiteral("calculator")));
    connect(crc, &QAction::triggered, this, &MainWindow::onShowCrcTools);
    auto *clear = tools->addAction(tr("&Clear view"));
    clear->setIcon(IconLoader::icon(QStringLiteral("clear")));
    clear->setShortcut(QKeySequence(QStringLiteral("Ctrl+L")));
    connect(clear, &QAction::triggered, this, &MainWindow::onClearAll);
    m_themeAction = tools->addAction(tr("Dark theme"));
    m_themeAction->setCheckable(true);
    m_themeAction->setChecked(true);
    m_themeAction->setToolTip(tr("Toggle the dark interface theme"));
    connect(m_themeAction, &QAction::toggled, this, [this](bool dark) {
        m_store->setDarkTheme(dark);
        Application::applyTheme(dark);
        onStatusMessage(dark ? tr("Dark theme on.") : tr("Light theme on."));
    });
    tools->addSeparator();
    m_mcpAction = tools->addAction(tr("MCP server (127.0.0.1)"));
    m_mcpAction->setCheckable(true);
    m_mcpAction->setIcon(IconLoader::icon(QStringLiteral("settings")));
    m_mcpAction->setToolTip(tr("Serve MCP tools for LLM clients on 127.0.0.1"));
    connect(m_mcpAction, &QAction::toggled, this, &MainWindow::setMcpEnabled);

    auto *help = menuBar()->addMenu(tr("&Help"));
    auto *about = help->addAction(tr("&About IOViewPro"));
    about->setIcon(IconLoader::icon(QStringLiteral("info")));
    connect(about, &QAction::triggered, this, &MainWindow::onShowAbout);
}

void MainWindow::buildToolbar()
{
    auto *bar = addToolBar(tr("Main"));
    bar->setObjectName(QStringLiteral("mainToolbar"));
    auto *connectAct = bar->addAction(IconLoader::icon(QStringLiteral("connect")), tr("Connect"));
    connect(connectAct, &QAction::triggered, this, &MainWindow::onConnectRequested);
    auto *discAct = bar->addAction(IconLoader::icon(QStringLiteral("disconnect")), tr("Disconnect"));
    connect(discAct, &QAction::triggered, this, &MainWindow::onDisconnectRequested);
    bar->addSeparator();
    auto *clearAct = bar->addAction(IconLoader::icon(QStringLiteral("clear")), tr("Clear"));
    connect(clearAct, &QAction::triggered, this, &MainWindow::onClearAll);
    auto *saveAct = bar->addAction(IconLoader::icon(QStringLiteral("save")), tr("Log…"));
    connect(saveAct, &QAction::triggered, this, &MainWindow::onStartLogging);
    bar->addSeparator();
    auto *crcAct = bar->addAction(IconLoader::icon(QStringLiteral("calculator")), tr("CRC"));
    connect(crcAct, &QAction::triggered, this, &MainWindow::onShowCrcTools);
}

void MainWindow::buildStatusBar()
{
    m_statusDot = new QLabel(QStringLiteral("○"), this);
    m_statusDot->setStyleSheet(QStringLiteral("color: #848d97; font-size: 14px;"));
    m_statusText = new QLabel(tr("Disconnected."), this);
    m_statusStats = new QLabel(this);
    m_logLabel = new QLabel(this);
    m_mcpLabel = new QLabel(this);
    statusBar()->addWidget(m_statusDot);
    statusBar()->addWidget(m_statusText, 1);
    statusBar()->addPermanentWidget(m_mcpLabel);
    statusBar()->addPermanentWidget(m_logLabel);
    statusBar()->addPermanentWidget(m_statusStats);
}

} // namespace ioview
