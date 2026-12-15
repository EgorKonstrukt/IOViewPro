// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ProgrammerPanel operations (worker-thread MPSSE work).
#include "ui/ProgrammerPanel.h"

#include "core/PortSettings.h"
#include "core/SpiFlash.h"
#include "io/AbstractPort.h"
#include "io/BytePipeTransport.h"
#include "io/PortFactory.h"
#include "io/UsbRawBackend.h"

#include <QLabel>
#include <QMetaObject>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>

namespace ioview {

void ProgrammerPanel::snapshotIdentity()
{
    m_activeVid = m_vidBox->value();
    m_activePid = m_pidBox->value();
    m_activeIface = m_ifaceBox->value();
}

void ProgrammerPanel::setBusy(bool busy)
{
    m_connectBtn->setEnabled(!busy);
    m_jedecBtn->setEnabled(!busy);
    m_flashBtn->setEnabled(!busy);
    m_readBtn->setEnabled(!busy);
}

void ProgrammerPanel::setStatus(const QString &text)
{
    m_status->setText(text);
}

void ProgrammerPanel::finishOnUi(const QString &message, bool ok)
{
    QMetaObject::invokeMethod(this,
                              [this, message, ok] {
                                  setBusy(false);
                                  m_busy.store(false);
                                  setStatus(message);
                                  if (!ok)
                                      m_progress->setValue(0);
                              },
                              Qt::QueuedConnection);
}

void ProgrammerPanel::runWorker(const std::function<void()> &work)
{
    if (m_busy.exchange(true))
        return;
    if (m_worker.joinable())
        m_worker.join();
    setBusy(true);
    m_progress->setValue(0);
    m_worker = std::thread([this, work] {
        work();
        QMetaObject::invokeMethod(this, [this] { m_busy.store(false); }, Qt::QueuedConnection);
    });
}

bool ProgrammerPanel::connectDevice(QString *error)
{
#ifdef IOVIEW_HAVE_LIBUSB
    if (m_backend) {
        m_pipe->detach();
        m_backend->close();
        delete m_backend;
        m_backend = nullptr;
    }
    UsbSettings s;
    s.vid = static_cast<quint16>(m_activeVid);
    s.pid = static_cast<quint16>(m_activePid);
    s.interfaceNumber = m_activeIface;
    m_backend = PortFactory::createUsb(s, this);
    if (!m_backend) {
        if (error)
            *error = tr("USB backend unavailable in this build.");
        return false;
    }
    if (!m_backend->open()) {
        if (error)
            *error = m_backend->extraStatus();
        delete m_backend;
        m_backend = nullptr;
        return false;
    }
    auto *raw = qobject_cast<UsbRawBackend *>(m_backend);
    if (!raw) {
        if (error)
            *error = tr("USB backend unavailable in this build.");
        return false;
    }
    // FTDI vendor requests: reset (0x00), then bitmode = MPSSE (0x0B, wValue = mode | iface<<8).
    QByteArray dummy;
    raw->controlTransfer(0x40, 0x00, 0, 0, dummy, 1000);
    const int iface = qMax(0, s.interfaceNumber);
    QByteArray empty;
    const int r = raw->controlTransfer(0x40, 0x0B, static_cast<quint16>(0x0002 | (iface << 8)), 0, empty, 1000);
    if (r < 0) {
        if (error)
            *error = tr("FTDI MPSSE mode request failed (%1).").arg(r);
        return false;
    }
    m_pipe->attach(m_backend);
    SpiFlashProgrammer prog(*m_pipe);
    return prog.init(1000000, error);
#else
    (void)error;
    return false;
#endif
}

bool ProgrammerPanel::withProgrammer(const std::function<bool(SpiFlashProgrammer &, QString *)> &op, QString *error)
{
    if (!m_backend || !m_backend->isOpen()) {
        if (!connectDevice(error))
            return false;
    }
    SpiFlashProgrammer prog(*m_pipe);
    return op(prog, error);
}


} // namespace ioview

