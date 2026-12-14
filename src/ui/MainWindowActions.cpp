// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MainWindow menus, toolbar and status bar construction.
#include "ui/MainWindow.h"
#include "ui/Palette.h"

#include "app/Application.h"
#include "core/SettingsStore.h"
#include "ui/IconLoader.h"

#include <QAction>
#include <QLabel>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>

namespace ioview {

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
    m_statusDot->setStyleSheet(QStringLiteral("color: %1; font-size: 14px;").arg(palette::kMutedText.name()));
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

