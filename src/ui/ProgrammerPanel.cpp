// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ProgrammerPanel implementation.
#include "ui/ProgrammerPanel.h"

#include "core/PortSettings.h"
#include "core/SpiFlash.h"
#include "io/AbstractPort.h"
#include "io/BytePipeTransport.h"
#include "io/PortFactory.h"
#include "io/UsbRawBackend.h"

#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace ioview {

ProgrammerPanel::ProgrammerPanel(QWidget *parent)
    : QWidget(parent)
    , m_pipe(new BytePipeTransport(this))
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    auto *form = new QFormLayout();

    auto makeHexBox = [this](int value) {
        auto *box = new QSpinBox(this);
        box->setRange(0, 65535);
        box->setDisplayIntegerBase(16);
        box->setPrefix(QStringLiteral("0x"));
        box->setValue(value);
        return box;
    };
    m_vidBox = makeHexBox(0x0403); // FTDI
    m_pidBox = makeHexBox(0x6010); // FT2232H
    m_ifaceBox = new QSpinBox(this);
    m_ifaceBox->setRange(-1, 255);
    m_ifaceBox->setValue(-1);
    m_ifaceBox->setSpecialValueText(tr("auto"));
    form->addRow(tr("VID"), m_vidBox);
    form->addRow(tr("PID"), m_pidBox);
    form->addRow(tr("Interface"), m_ifaceBox);

    m_connectBtn = new QPushButton(tr("Connect + init MPSSE"), this);
    m_connectBtn->setToolTip(tr("Open the FTDI device via libusb and enter MPSSE mode (requires a libusb build)"));
    connect(m_connectBtn, &QPushButton::clicked, this, [this] {
        snapshotIdentity();
        runWorker([this] {
            QString error;
            const bool ok = connectDevice(&error);
            finishOnUi(ok ? tr("MPSSE ready.") : error, ok);
        });
    });
    form->addRow(m_connectBtn);

    m_jedecBtn = new QPushButton(tr("Read JEDEC ID"), this);
    connect(m_jedecBtn, &QPushButton::clicked, this, [this] {
        snapshotIdentity();
        runWorker([this] {
            QString error;
            QByteArray id;
            const bool ok = withProgrammer(
                [&id](SpiFlashProgrammer &prog, QString *err) { return prog.readJedecId(&id, err); }, &error);
            if (!ok) {
                finishOnUi(error, false);
                return;
            }
            finishOnUi(tr("JEDEC ID: %1 %2 %3")
                           .arg(static_cast<quint8>(id[0]), 2, 16, QChar(u'0'))
                           .arg(static_cast<quint8>(id[1]), 2, 16, QChar(u'0'))
                           .arg(static_cast<quint8>(id[2]), 2, 16, QChar(u'0'))
                           .toUpper(),
                       true);
        });
    });
    form->addRow(m_jedecBtn);

    auto *fileRow = new QHBoxLayout();
    m_fileEdit = new QLineEdit(this);
    m_fileEdit->setPlaceholderText(tr("firmware.bin"));
    auto *browseBtn = new QPushButton(tr("Browse…"), this);
    connect(browseBtn, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Firmware image"), QString(),
                                                          tr("Binary images (*.bin);;All files (*)"));
        if (!path.isEmpty())
            m_fileEdit->setText(path);
    });
    fileRow->addWidget(m_fileEdit, 1);
    fileRow->addWidget(browseBtn);
    form->addRow(tr("Image"), fileRow);

    m_offsetEdit = new QLineEdit(QStringLiteral("0x0"), this);
    form->addRow(tr("Offset"), m_offsetEdit);

    m_flashBtn = new QPushButton(tr("Flash"), this);
    connect(m_flashBtn, &QPushButton::clicked, this, [this] {
        const QString path = m_fileEdit->text().trimmed();
        bool offsetOk = false;
        const quint32 offset = m_offsetEdit->text().trimmed().toUInt(&offsetOk, 0);
        if (path.isEmpty() || !offsetOk) {
            setStatus(tr("Pick an image file and a valid hex offset first."));
            return;
        }
        snapshotIdentity();
        runWorker([this, path, offset] {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                finishOnUi(tr("Cannot read %1").arg(path), false);
                return;
            }
            const QByteArray image = file.readAll();
            QString error;
            const bool ok = withProgrammer(
                [this, offset, &image](SpiFlashProgrammer &prog, QString *err) {
                    return prog.writeImage(offset, image,
                                           [this](int p) {
                                               QMetaObject::invokeMethod(
                                                   this, [this, p] { m_progress->setValue(p); }, Qt::QueuedConnection);
                                           },
                                           err);
                },
                &error);
            finishOnUi(ok ? tr("Flashed %1 bytes at %2.").arg(image.size()).arg(offset, 0, 16) : error, ok);
        });
    });
    form->addRow(m_flashBtn);

    m_readLenEdit = new QLineEdit(QStringLiteral("0x1000"), this);
    form->addRow(tr("Read length"), m_readLenEdit);
    m_readBtn = new QPushButton(tr("Read flash to file…"), this);
    connect(m_readBtn, &QPushButton::clicked, this, [this] {
        bool offsetOk = false;
        bool lenOk = false;
        const quint32 offset = m_offsetEdit->text().trimmed().toUInt(&offsetOk, 0);
        const int length = static_cast<int>(m_readLenEdit->text().trimmed().toUInt(&lenOk, 0));
        if (!offsetOk || !lenOk || length <= 0) {
            setStatus(tr("Enter a valid hex offset and read length first."));
            return;
        }
        const QString path = QFileDialog::getSaveFileName(this, tr("Save flash dump"), QStringLiteral("dump.bin"),
                                                          tr("Binary images (*.bin);;All files (*)"));
        if (path.isEmpty())
            return;
        snapshotIdentity();
        runWorker([this, offset, length, path] {
            QByteArray data;
            QString error;
            const bool ok = withProgrammer(
                [this, offset, length, &data](SpiFlashProgrammer &prog, QString *err) {
                    return prog.readFlash(offset, length, &data,
                                          [this](int p) {
                                              QMetaObject::invokeMethod(
                                                  this, [this, p] { m_progress->setValue(p); }, Qt::QueuedConnection);
                                          },
                                          err);
                },
                &error);
            if (!ok) {
                finishOnUi(error, false);
                return;
            }
            QFile file(path);
            const bool saved = file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
            finishOnUi(saved ? tr("Read %1 bytes to %2.").arg(data.size()).arg(path)
                             : tr("Cannot write %1: %2").arg(path, file.errorString()),
                       saved);
        });
    });
    form->addRow(m_readBtn);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    form->addRow(m_progress);

    root->addLayout(form);
    m_status = new QLabel(tr("FTDI MPSSE programmer (FT2232H/FT232H). Requires a libusb build and a WinUSB-claimable device."), this);
    m_status->setWordWrap(true);
    root->addWidget(m_status, 1);
}

ProgrammerPanel::~ProgrammerPanel()
{
    if (m_worker.joinable())
        m_worker.join();
    m_pipe->detach();
    if (m_backend) {
        m_backend->close();
        delete m_backend;
        m_backend = nullptr;
    }
}

} // namespace ioview

