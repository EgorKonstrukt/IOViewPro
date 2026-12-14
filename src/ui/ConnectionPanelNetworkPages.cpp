// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ConnectionPanel network pages (TCP client/server, UDP).
#include "ui/ConnectionPanel.h"

#include <QFormLayout>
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

} // namespace ioview

