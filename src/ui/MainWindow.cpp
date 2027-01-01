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
#include "ui/ProgrammerPanel.h"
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
    connect(m_monitor, &MonitorView::triggersRequested, this, &MainWindow::onTriggersRequested);
    connect(m_monitor, &MonitorView::relativeTimestampToggled, this,
            [this](bool on) { m_store->setRelativeTimestamp(on); });

    buildDocks();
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
    m_conn->loadUsbFromStore(m_store->usb());
    m_conn->loadFromStore(m_store->serial(), m_store->tcpClient(), m_store->tcpServer(),
                          m_store->udp(), m_store->lastPortType(), m_store->autoReconnect());
    m_monitor->setViewMode(static_cast<MonitorView::ViewMode>(m_store->viewMode()));
    m_monitor->setHexBytesPerRow(m_store->hexBytesPerRow());
    m_monitor->setLineWrap(m_store->lineWrap());
    m_monitor->setRelativeTimestamp(m_store->relativeTimestamp());
    m_monitor->setShowTimestamp(m_store->showTimestamp());
    m_send->setMacros(m_store->macros());
    m_triggerRules = captureRulesFromJson(m_store->captureTriggers());
    m_session->setCaptureTriggers(m_triggerRules);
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


bool MainWindow::rebuildPortFromPanel()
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
        return false;
    }
    m_session->setPort(port);
    m_session->setAutoReconnect(m_conn->autoReconnect());
    return true;
}

void MainWindow::onConnectRequested()
{
    if (!rebuildPortFromPanel())
        return;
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

