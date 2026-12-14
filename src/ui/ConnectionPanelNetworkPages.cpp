// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ConnectionPanel network pages (TCP client/server, UDP, raw USB).
#include "ui/ConnectionPanel.h"

#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QStackedWidget>

namespace ioview {

void ConnectionPanel::buildTcpClientPage()
{
    auto *page = new QWidget(this);
    auto *form = new QFormLayout(page);
    m_tcHost = new QLineEdit(QString::fromLatin1(kDefaultHost), page);
    m_tcPort = new QSpinBox(page);
    m_tcPort->setRange(1, 65535);
    m_tcPort->setValue(kDefaultTcpPort);
    form->addRow(tr("Host"), m_tcHost);
    form->addRow(tr("Port"), m_tcPort);
    m_stack->addWidget(page);
}

void ConnectionPanel::buildTcpServerPage()
{
    auto *page = new QWidget(this);
    auto *form = new QFormLayout(page);
    m_tsPort = new QSpinBox(page);
    m_tsPort->setRange(1, 65535);
    m_tsPort->setValue(kDefaultTcpPort);
    m_tsMax = new QSpinBox(page);
    m_tsMax->setRange(1, 64);
    m_tsMax->setValue(8);
    form->addRow(tr("Listen port"), m_tsPort);
    form->addRow(tr("Max clients"), m_tsMax);
    m_stack->addWidget(page);
}

void ConnectionPanel::buildUdpPage()
{
    auto *page = new QWidget(this);
    auto *form = new QFormLayout(page);
    m_udpLocal = new QSpinBox(page);
    m_udpLocal->setRange(1, 65535);
    m_udpLocal->setValue(kDefaultUdpPort);
    m_udpHost = new QLineEdit(QString::fromLatin1(kDefaultHost), page);
    m_udpRemote = new QSpinBox(page);
    m_udpRemote->setRange(1, 65535);
    m_udpRemote->setValue(kDefaultUdpPort);
    form->addRow(tr("Local port"), m_udpLocal);
    form->addRow(tr("Remote host"), m_udpHost);
    form->addRow(tr("Remote port"), m_udpRemote);
    m_stack->addWidget(page);
}

void ConnectionPanel::buildUsbPage()
{
#ifdef IOVIEW_HAVE_LIBUSB
    const UsbSettings d;
    auto *page = new QWidget(this);
    auto *form = new QFormLayout(page);
    m_usbVid = new QSpinBox(page);
    m_usbVid->setRange(0, 65535);
    m_usbVid->setDisplayIntegerBase(16);
    m_usbVid->setPrefix(QStringLiteral("0x"));
    m_usbVid->setValue(d.vid);
    m_usbPid = new QSpinBox(page);
    m_usbPid->setRange(0, 65535);
    m_usbPid->setDisplayIntegerBase(16);
    m_usbPid->setPrefix(QStringLiteral("0x"));
    m_usbPid->setValue(d.pid);
    m_usbSerial = new QLineEdit(page);
    m_usbSerial->setPlaceholderText(tr("any (empty = first match)"));
    m_usbIface = new QSpinBox(page);
    m_usbIface->setRange(-1, 255);
    m_usbIface->setValue(-1);
    m_usbIface->setSpecialValueText(tr("auto"));
    form->addRow(tr("VID"), m_usbVid);
    form->addRow(tr("PID"), m_usbPid);
    form->addRow(tr("Serial"), m_usbSerial);
    form->addRow(tr("Interface"), m_usbIface);
    auto *note = new QLabel(tr("Raw bulk transport via libusb. The device must not be claimed by another driver (WinUSB/Zadig on Windows)."), page);
    note->setWordWrap(true);
    form->addRow(note);
    m_stack->addWidget(page);
#endif
}

UsbSettings ConnectionPanel::usbSettings() const
{
#ifdef IOVIEW_HAVE_LIBUSB
    if (!m_usbVid)
        return {};
    UsbSettings s;
    s.vid = static_cast<quint16>(m_usbVid->value());
    s.pid = static_cast<quint16>(m_usbPid->value());
    s.serial = m_usbSerial->text().trimmed();
    s.interfaceNumber = m_usbIface->value();
    return s;
#else
    return {};
#endif
}

void ConnectionPanel::loadUsbFromStore(const UsbSettings &u)
{
#ifdef IOVIEW_HAVE_LIBUSB
    if (!m_usbVid)
        return;
    m_usbVid->setValue(u.vid);
    m_usbPid->setValue(u.pid);
    m_usbSerial->setText(u.serial);
    m_usbIface->setValue(u.interfaceNumber);
#else
    Q_UNUSED(u)
#endif
}

} // namespace ioview

