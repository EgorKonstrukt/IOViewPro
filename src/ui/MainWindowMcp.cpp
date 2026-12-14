// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MainWindow MCP server enablement and status UI.
#include "ui/MainWindow.h"

#include "core/McpServer.h"
#include "core/SettingsStore.h"

#include <QAction>
#include <QLabel>
#include <QMessageBox>
#include <QSignalBlocker>

namespace ioview {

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

} // namespace ioview

