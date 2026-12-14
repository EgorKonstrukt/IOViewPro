// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MainWindow serial line control, ESP reset sequences, modem polling.
#include "ui/MainWindow.h"

#include "core/Session.h"
#include "io/AbstractPort.h"
#include "ui/ConnectionPanel.h"

#include <QStatusBar>
#include <QTimer>

namespace ioview {

/// Fetch the live transport or report why line control is unavailable.
static AbstractPort *liveSerial(Session *session, QString *reason = nullptr)
{
    if (!session || !session->isOpen()) {
        if (reason)
            *reason = MainWindow::tr("Connect first — no open port.");
        return nullptr;
    }
    AbstractPort *port = session->port();
    if (port && port->type() != PortType::Serial) {
        if (reason)
            *reason = MainWindow::tr("Line control needs a Serial port (not TCP/UDP).");
        return nullptr;
    }
    return port;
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
    AbstractPort *serial = m_session ? m_session->port() : nullptr;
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
    const auto lines = port->modemLines(); // invalid on non-serial transports
    m_conn->setModemLines(lines.cts, lines.dsr, lines.dcd, lines.ri, lines.valid);
}

} // namespace ioview

