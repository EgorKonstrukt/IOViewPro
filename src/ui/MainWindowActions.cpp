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
    m_startLogAction = file->addAction(tr("Start logging…"));
    m_startLogAction->setIcon(IconLoader::icon(QStringLiteral("save")));
    m_startLogAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));
    connect(m_startLogAction, &QAction::triggered, this, &MainWindow::onStartLogging);
    auto *stopLog = file->addAction(tr("Stop logging"));
    connect(stopLog, &QAction::triggered, this, &MainWindow::onStopLogging);
    auto *exportView = file->addAction(tr("Export view…"));
    exportView->setIcon(IconLoader::icon(QStringLiteral("folder-open")));
    connect(exportView, &QAction::triggered, this, &MainWindow::onExportView);
    auto *saveCsv = file->addAction(tr("Save capture as CSV…"));
    connect(saveCsv, &QAction::triggered, this, &MainWindow::onSaveCaptureCsv);
    auto *saveTsv = file->addAction(tr("Save capture as TSV…"));
    connect(saveTsv, &QAction::triggered, this, &MainWindow::onSaveCaptureTsv);
    auto *saveBin = file->addAction(tr("Save capture (binary)…"));
    connect(saveBin, &QAction::triggered, this, &MainWindow::onSaveCaptureBinary);
    auto *loadCap = file->addAction(tr("Load capture…"));
    connect(loadCap, &QAction::triggered, this, &MainWindow::onLoadCapture);
    auto *exportLua = file->addAction(tr("Export sends as Lua script…"));
    connect(exportLua, &QAction::triggered, this, &MainWindow::onExportSendsAsLua);
    auto *runLua = file->addAction(tr("Run Lua script…"));
    connect(runLua, &QAction::triggered, this, &MainWindow::onRunLuaScript);
    file->addSeparator();
    auto *quit = file->addAction(tr("E&xit"));
    quit->setShortcut(QKeySequence::Quit);
    connect(quit, &QAction::triggered, this, &QMainWindow::close);

    auto *conn = menuBar()->addMenu(tr("&Connection"));
    m_connectAction = conn->addAction(tr("&Connect"));
    m_connectAction->setIcon(IconLoader::icon(QStringLiteral("connect")));
    m_connectAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+O")));
    connect(m_connectAction, &QAction::triggered, this, &MainWindow::onConnectRequested);
    m_disconnectAction = conn->addAction(tr("&Disconnect"));
    m_disconnectAction->setIcon(IconLoader::icon(QStringLiteral("disconnect")));
    m_disconnectAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    connect(m_disconnectAction, &QAction::triggered, this, &MainWindow::onDisconnectRequested);

    auto *tools = menuBar()->addMenu(tr("&Tools"));
    m_crcAction = tools->addAction(tr("&CRC calculator…"));
    m_crcAction->setIcon(IconLoader::icon(QStringLiteral("calculator")));
    connect(m_crcAction, &QAction::triggered, this, &MainWindow::onShowCrcTools);
    m_clearAction = tools->addAction(tr("&Clear view"));
    m_clearAction->setIcon(IconLoader::icon(QStringLiteral("clear")));
    m_clearAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+L")));
    connect(m_clearAction, &QAction::triggered, this, &MainWindow::onClearAll);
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
    // Same QActions as the menus: one identity (icon + shortcut) per command.
    bar->addAction(m_connectAction);
    bar->addAction(m_disconnectAction);
    bar->addSeparator();
    bar->addAction(m_clearAction);
    bar->addAction(m_startLogAction);
    bar->addSeparator();
    bar->addAction(m_crcAction);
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

