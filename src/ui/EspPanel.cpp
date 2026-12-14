// SPDX-License-Identifier: MPL-2.0
// IOViewPro — EspPanel implementation.
#include "ui/EspPanel.h"

#include "core/EspLoader.h"
#include "core/PortSettings.h"
#include "io/EspSerialTransport.h"
#include "io/SerialPortBackend.h"

#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QThread>
#include <QVBoxLayout>

namespace ioview {

namespace {
QString hexUpper(quint32 v)
{
    return QStringLiteral("0x%1").arg(v, 8, 16, QChar(u'0')).toUpper();
}

QString chipIdName(quint32 id)
{
    switch (id) {
    case 0x164208:
        return QStringLiteral("ESP8266EX");
    case 0x0:
        return QStringLiteral("no chip-id register (likely ESP32 family)");
    default:
        return QStringLiteral("unknown");
    }
}
} // namespace

EspPanel::EspPanel(QWidget *parent)
    : QWidget(parent)
    , m_transport(new EspSerialTransport(this))
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    auto *form = new QFormLayout();

    m_portEdit = new QLineEdit(this);
    m_portEdit->setPlaceholderText(QStringLiteral("COM3"));
    form->addRow(tr("Port"), m_portEdit);

    m_baudBox = new QComboBox(this);
    for (int b : {115200, 230400, 460800, 921600})
        m_baudBox->addItem(QString::number(b), b);
    form->addRow(tr("Flash baud"), m_baudBox);

    m_bootBtn = new QPushButton(tr("Sync with bootloader"), this);
    m_bootBtn->setToolTip(tr("Open at 115200, pulse DTR/RTS into download mode, then SYNC"));
    connect(m_bootBtn, &QPushButton::clicked, this, [this] {
        m_activePort = m_portEdit->text().trimmed();
        runWorker([this] {
            QString error;
            const bool ok = enterBootloader(&error);
            finishOnUi(ok ? tr("Bootloader synced.") : error, ok);
        });
    });
    form->addRow(m_bootBtn);

    m_infoBtn = new QPushButton(tr("Read chip info"), this);
    connect(m_infoBtn, &QPushButton::clicked, this, [this] {
        m_activePort = m_portEdit->text().trimmed();
        runWorker([this] {
            QString error;
            if (!syncLoader(&error)) {
                finishOnUi(error, false);
                return;
            }
            EspLoader loader(*m_transport);
            quint32 chipId = 0;
            if (!loader.readReg(0x40001020, &chipId, &error)) {
                finishOnUi(error, false);
                return;
            }
            finishOnUi(tr("Chip ID register 0x40001020 = %1 (%2)").arg(hexUpper(chipId), chipIdName(chipId)), true);
        });
    });
    form->addRow(m_infoBtn);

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

    m_flashBtn = new QPushButton(tr("Flash firmware"), this);
    m_flashBtn->setToolTip(tr("Erase + write the image, then reboot into it"));
    connect(m_flashBtn, &QPushButton::clicked, this, [this] {
        const QString path = m_fileEdit->text().trimmed();
        bool offsetOk = false;
        const quint32 offset = m_offsetEdit->text().trimmed().toUInt(&offsetOk, 0);
        if (path.isEmpty() || !offsetOk) {
            setStatus(tr("Pick an image file and a valid hex offset first."));
            return;
        }
        const int flashBaud = m_baudBox->currentData().toInt();
        m_activePort = m_portEdit->text().trimmed();
        runWorker([this, path, offset, flashBaud] {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                finishOnUi(tr("Cannot read %1").arg(path), false);
                return;
            }
            const QByteArray image = file.readAll();
            QString error;
            if (!syncLoader(&error)) {
                finishOnUi(error, false);
                return;
            }
            EspLoader loader(*m_transport);
            if (flashBaud != 115200) {
                if (!loader.changeBaudrate(flashBaud, &error)) {
                    finishOnUi(error, false);
                    return;
                }
                SerialSettings s;
                s.portName = m_activePort;
                s.baudRate = flashBaud;
                s.dtr = false;
                s.rts = false;
                if (!m_transport->open(s, &error)) {
                    finishOnUi(error, false);
                    return;
                }
                if (!loader.sync(&error)) {
                    finishOnUi(error, false);
                    return;
                }
            }
            const bool ok = loader.flashWrite(offset, image,
                [this](int percent) {
                    QMetaObject::invokeMethod(this, [this, percent] { m_progress->setValue(percent); },
                                              Qt::QueuedConnection);
                },
                &error);
            finishOnUi(ok ? tr("Flashed %1 bytes at %2. Device rebooting.").arg(image.size()).arg(hexUpper(offset)) : error, ok);
        });
    });
    form->addRow(m_flashBtn);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    form->addRow(m_progress);

    root->addLayout(form);
    m_status = new QLabel(tr("Downloads run on a background thread; the port is used exclusively while flashing."), this);
    m_status->setWordWrap(true);
    root->addWidget(m_status, 1);
}

EspPanel::~EspPanel()
{
    if (m_worker.joinable())
        m_worker.join();
}

void EspPanel::setBusy(bool busy)
{
    m_bootBtn->setEnabled(!busy);
    m_infoBtn->setEnabled(!busy);
    m_flashBtn->setEnabled(!busy);
}

void EspPanel::setStatus(const QString &text)
{
    m_status->setText(text);
}

void EspPanel::runWorker(const std::function<void()> &work)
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

void EspPanel::finishOnUi(const QString &message, bool ok)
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

bool EspPanel::syncLoader(QString *error)
{
    if (!m_transport->isOpen() && !enterBootloader(error))
        return false;
    EspLoader loader(*m_transport);
    return loader.sync(error);
}

bool EspPanel::enterBootloader(QString *error)
{
    SerialSettings s;
    s.portName = m_activePort;
    if (s.portName.isEmpty()) {
        if (error)
            *error = tr("Enter a serial port name first (e.g. COM3).");
        return false;
    }
    s.baudRate = 115200;
    s.dtr = false;
    s.rts = false;
    if (!m_transport->open(s, error))
        return false;
    SerialPortBackend *backend = m_transport->backend();
    // Classic devkit auto-reset: DTR=GPIO0, RTS=EN. Hold EN in reset with
    // GPIO0 high, pull GPIO0 low, release EN -> ROM download mode.
    backend->setDtr(false);
    backend->setRts(true);
    QThread::msleep(100);
    backend->setDtr(true);
    backend->setRts(false);
    QThread::msleep(50);
    backend->setDtr(false);
    EspLoader loader(*m_transport);
    return loader.sync(error);
}

} // namespace ioview
