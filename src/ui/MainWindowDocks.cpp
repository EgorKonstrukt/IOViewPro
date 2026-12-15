// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MainWindow dock construction (RealTerm-style skeleton).
#include "ui/MainWindow.h"

#include "core/McpServer.h"
#include "core/Session.h"
#include "ui/ConnectionPanel.h"
#include "ui/ControllerPanel.h"
#include "ui/EspPanel.h"
#include "ui/MonitorView.h"
#include "ui/ProgrammerPanel.h"
#include "ui/SendPanel.h"
#include "ui/StatsPanel.h"
#include "ui/UsbPanel.h"

#include <QDockWidget>
#include <QJsonArray>
#include <QStatusBar>
#include <QJsonObject>

namespace ioview {

void MainWindow::buildDocks()
{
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

    m_programmerPanel = new ProgrammerPanel(this);
    auto *progDock = new QDockWidget(tr("SPI programmer"), this);
    progDock->setObjectName(QStringLiteral("dockProgrammer"));
    progDock->setWidget(m_programmerPanel);
    addDockWidget(Qt::RightDockWidgetArea, progDock);
    tabifyDockWidget(statsDock, progDock);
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
    // Default RealTerm proportions; a saved window state (restoreAll) wins.
    resizeDocks({connDock, statsDock}, {320, 340}, Qt::Horizontal);
    resizeDocks({sendDock}, {190}, Qt::Vertical);
}

} // namespace ioview

