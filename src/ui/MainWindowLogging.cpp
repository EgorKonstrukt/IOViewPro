// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MainWindow logging, capture export and tool dialogs.
#include "ui/MainWindow.h"

#include "core/CaptureAnalysis.h"
#include "core/LuaEngine.h"
#include "core/Session.h"
#include "core/SettingsStore.h"
#include "ui/CaptureTriggerDialog.h"
#include "ui/CrcToolDialog.h"
#include "ui/MonitorView.h"

#include <QAbstractButton>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>

namespace ioview {

void MainWindow::checkLegacySettings()
{
    // 2.0 clean slate: 1.x settings ("v1/") are not migrated. Ask on every
    // launch until the user confirms; confirming deletes the legacy keys.
    if (!m_store->hasLegacyData())
        return;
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

void MainWindow::onTransmitError(const QString &message)
{
    statusBar()->showMessage(message, 5000);
    QMessageBox::warning(this, tr("Transmit"), message);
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

void MainWindow::onSaveCaptureBinary()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Save capture (binary)"),
                                                      QStringLiteral("capture.iovcap"),
                                                      tr("IOViewPro capture (*.iovcap)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!m_session->saveCaptureBinary(path, &error)) {
        QMessageBox::warning(this, tr("Save capture"), tr("Cannot write %1: %2").arg(path, error));
        return;
    }
    onStatusMessage(tr("Capture saved to %1").arg(path));
}

void MainWindow::onLoadCapture()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Load capture"), QString(),
                                                      tr("IOViewPro capture (*.iovcap)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!m_session->loadCaptureFile(path, &error)) {
        QMessageBox::warning(this, tr("Load capture"), tr("Cannot read %1: %2").arg(path, error));
        return;
    }
    onStatusMessage(tr("Capture loaded into the buffer (%1 entries now).").arg(m_session->bufferedEntries()));
}

void MainWindow::onTriggersRequested()
{
    CaptureTriggerDialog dialog(m_triggerRules, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_triggerRules = dialog.rules();
    m_session->setCaptureTriggers(m_triggerRules);
    m_store->setCaptureTriggers(captureRulesToJson(m_triggerRules));
    onStatusMessage(m_triggerRules.isEmpty()
                        ? tr("Capture triggers cleared.")
                        : tr("%1 capture trigger(s) active.").arg(m_triggerRules.size()));
}

void MainWindow::onExportSendsAsLua()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Export sends as Lua script"),
                                                      QStringLiteral("replay.lua"), tr("Lua script (*.lua)"));
    if (path.isEmpty())
        return;
    const QString script = sendsToLuaScript(m_session->buffer().snapshotFrom(0).entries);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(script.toUtf8()) != script.toUtf8().size()) {
        QMessageBox::warning(this, tr("Export sends"), tr("Cannot write %1: %2").arg(path, file.errorString()));
        return;
    }
    onStatusMessage(tr("Lua replay script saved to %1").arg(path));
}

void MainWindow::onRunLuaScript()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Run Lua script"), QString(),
                                                      tr("Lua script (*.lua);;All files (*)"));
    if (path.isEmpty())
        return;
    if (!m_lua) {
        m_lua = new LuaEngine(m_session, this);
        connect(m_lua, &LuaEngine::scriptError, this, [this](const QString &message) {
            QMessageBox::warning(this, tr("Lua script"), message);
        });
        connect(m_lua, &LuaEngine::outputLine, this, [this](const QString &line) { onStatusMessage(line); });
    }
    m_lua->clearOutput();
    QString error;
    onStatusMessage(m_lua->executeFile(path, LuaEngine::Mode::Sandbox, &error)
                        ? tr("Lua script running: %1").arg(path)
                        : tr("Lua script failed: %1").arg(error));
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
    box.setText(tr("<b>IOViewPro %1</b><br>Multi-transport terminal and device-control platform for serial / USB / TCP / UDP.<br><br>"
                   "Serial: native Win32/termios backend (no QtSerialPort needed).<br>"
                   "Icons: <a href=\"https://github.com/oclero/qlementine-icons\">qlementine-icons</a> (MIT).<br>"
                   "License: MPL-2.0.")
                    .arg(QStringLiteral(IOVIEW_VERSION)));
    box.exec();
}

} // namespace ioview

