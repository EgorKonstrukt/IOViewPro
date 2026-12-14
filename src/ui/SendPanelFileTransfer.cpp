// SPDX-License-Identifier: MPL-2.0
// IOViewPro — SendPanel file streaming (time-sliced, cancellable).
#include "ui/SendPanel.h"

#include "core/Session.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QPushButton>
#include <QTimer>

namespace ioview {

void SendPanel::onSendFile()
{
    if (isFileTransferActive()) {
        cancelFileTransfer();
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, tr("Send file"));
    if (!path.isEmpty())
        startFileTransfer(path);
}

bool SendPanel::startFileTransfer(const QString &path)
{
    if (!m_session) {
        emit transmitError(tr("Not connected — cannot send file."));
        return false;
    }
    cancelFileTransfer();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly)) {
        emit transmitError(tr("Cannot read %1").arg(path));
        return false;
    }
    m_fileSent = 0;
    m_fileTotal = m_file.size();
    if (m_fileBtn)
        m_fileBtn->setText(tr("Cancel send"));
    emit fileTransferProgress(0, m_fileTotal);
    m_fileTimer->start();
    return true;
}

void SendPanel::cancelFileTransfer()
{
    if (!isFileTransferActive())
        return;
    finishFileTransfer(false);
}

void SendPanel::finishFileTransfer(bool ok)
{
    m_fileTimer->stop();
    m_file.close();
    if (m_fileBtn)
        m_fileBtn->setText(tr("Send file…"));
    emit fileTransferFinished(ok, m_fileSent);
}

void SendPanel::onFileTimerTimeout()
{
    if (!isFileTransferActive())
        return;
    // Time-sliced: at most ~8 ms of writes per tick so the UI (and RX
    // rendering) stay responsive even at 9600 baud with megabyte files.
    QElapsedTimer budget;
    budget.start();
    while (budget.elapsed() < 8) {
        const QByteArray chunk = m_file.read(4096);
        if (chunk.isEmpty()) {
            if (m_file.error() != QFileDevice::NoError) {
                emit transmitError(tr("Send aborted — cannot read file."));
                finishFileTransfer(false);
            } else {
                finishFileTransfer(true);
            }
            return;
        }
        if (!m_session->send(chunk)) {
            emit transmitError(tr("Send aborted — connection lost."));
            finishFileTransfer(false);
            return;
        }
        m_fileSent += chunk.size();
        emit fileTransferProgress(m_fileSent, m_fileTotal);
        if (m_file.atEnd()) {
            finishFileTransfer(true);
            return;
        }
    }
}

} // namespace ioview

