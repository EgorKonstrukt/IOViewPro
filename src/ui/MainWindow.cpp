// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MainWindow implementation.
#include "ui/MainWindow.h"
#include "ui/Palette.h"

#include "app/Application.h"
#include "core/McpServer.h"
#include "core/Session.h"
#include "core/SettingsStore.h"
#include "io/PortFactory.h"
#include "ui/ConnectionPanel.h"
#include "ui/ControllerPanel.h"
#include "ui/EspPanel.h"
#include "ui/CrcToolDialog.h"
#include "ui/IconLoader.h"
#include "ui/MonitorView.h"
#include "ui/SendPanel.h"
#include "ui/StatsPanel.h"
#include "ui/UsbPanel.h"

#include <QAbstractButton>
#include <QAction>
#include <QCloseEvent>
#include <QDockWidget>
#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStatusBar>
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
    // Backend one-liner (line format, peer/client state) refreshes with traffic stats.
    connect(m_session, &Session::statsChanged, this, [this] {
        AbstractPort *port = m_session->port();
        m_conn->setExtraStatus(port && port->isOpen() ? port->extraStatus() : QString());
    });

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

    // RealTerm-style skeleton: monitor dominates the center, transmit stays
    // pinned at the bottom, and the secondary panels share one tabbed
    // right dock instead of stacking three full-height columns.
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
    tabifyDockWidget(statsDock, usbDock);

    m_controller = new ControllerPanel(m_session, m_store, this);
    auto *controllerDock = new QDockWidget(tr("Controller"), this);
    controllerDock->setObjectName(QStringLiteral("dockController"));
    controllerDock->setWidget(m_controller);
    addDockWidget(Qt::RightDockWidgetArea, controllerDock);
    tabifyDockWidget(statsDock, controllerDock);

    m_espPanel = new EspPanel(this);
    auto *espDock = new QDockWidget(tr("ESP tools"), this);
    espDock->setObjectName(QStringLiteral("dockEsp"));
    espDock->setWidget(m_espPanel);
    addDockWidget(Qt::RightDockWidgetArea, espDock);
    tabifyDockWidget(statsDock, espDock);
    statsDock->raise();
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
    // DefaultRealTerm proportions; a saved window state (restoreAll) wins.
    resizeDocks({connDock, statsDock}, {320, 340}, Qt::Horizontal);
    resizeDocks({sendDock}, {190}, Qt::Vertical);
    restoreAll();

    // 2.0 clean slate: 1.x settings ("v1/") are not migrated. Ask on every
    // launch until the user confirms; confirming deletes the legacy keys.
    if (m_store->hasLegacyData()) {
        QMessageBox box(this);
        box.setWindowTitle(tr("IOViewPro 2.0 — new settings format"));
        box.setIcon(QMessageBox::Information);
        box.setText(tr("This version uses a new settings format. Your previous settings "
                       "(ports, macros, window layout, controller widgets) were not migrated "
                       "and still take up space on this computer."));
        box.setInformativeText(tr("Choose \"Start fresh\" to delete the old settings now. "
                                  "Choose \"Later\" and this question will be asked again "
                                  "on the next launch; until then the app runs with defaults."));
        QAbstractButton *freshBtn = box.addButton(tr("Start fresh"), QMessageBox::AcceptRole);
        box.addButton(tr("Later"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == freshBtn) {
            m_store->clearLegacyData();
            onStatusMessage(tr("Old settings deleted. Starting with defaults."));
        }
    }
}

MainWindow::~MainWindow()
{
    delete m_store; // SettingsStore is heap-allocated without QObject parent — must delete manually
}

void MainWindow::restoreAll()
{
    m_conn->loadUsbFromStore(m_store->usb());
    m_conn->loadFromStore(m_store->serial(), m_store->tcpClient(), m_store->tcpServer(),
                          m_store->udp(), m_store->lastPortType(), m_store->autoReconnect());
    m_monitor->setViewMode(static_cast<MonitorView::ViewMode>(m_store->viewMode()));
    m_monitor->setHexBytesPerRow(m_store->hexBytesPerRow());
    m_monitor->setLineWrap(m_store->lineWrap());
    m_monitor->setRelativeTimestamp(m_store->relativeTimestamp());
    m_monitor->setShowTimestamp(m_store->showTimestamp());
    m_send->setMacros(m_store->macros());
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
    m_store->setUsb(m_conn->usbSettings());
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
    case PortType::Usb:
        port = PortFactory::createUsb(m_conn->usbSettings());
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
    m_statusDot->setText(open ? QStringLiteral("●") : QStringLiteral("○"));
    m_statusDot->setStyleSheet(open ? QStringLiteral("color: %1; font-size: 14px;").arg(palette::kOk.name())
                                    : QStringLiteral("color: %1; font-size: 14px;").arg(palette::kMutedText.name()));
    m_statusText->setText(label);
    onStatusMessage(open ? tr("Connected: %1").arg(label) : tr("Disconnected."));
}

void MainWindow::onStatusMessage(const QString &message)
{
    m_statusText->setText(message);
    if (m_session)
        m_statusStats->setText(tr("RX %1 / TX %2").arg(m_session->rxBytes()).arg(m_session->txBytes()));
}

} // namespace ioview

