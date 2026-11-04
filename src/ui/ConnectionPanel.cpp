// SPDX-License-Identifier: MIT
// IOViewPro — ConnectionPanel implementation.
#include "ui/ConnectionPanel.h"

#include "io/SerialEnumerator.h"
#include "ui/IconLoader.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace ioview {

ConnectionPanel::ConnectionPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);

    auto *top = new QHBoxLayout();
    m_typeBox = new QComboBox(this);
    m_typeBox->addItems({tr("Serial / COM"), tr("TCP client"), tr("TCP server"), tr("UDP")});
    connect(m_typeBox, &QComboBox::currentIndexChanged, this, [this](int i) { m_stack->setCurrentIndex(i); });
    m_refreshBtn = new QPushButton(this);
    m_refreshBtn->setIcon(IconLoader::icon(QStringLiteral("refresh")));
    m_refreshBtn->setToolTip(tr("Rescan serial ports"));
    connect(m_refreshBtn, &QPushButton::clicked, this, &ConnectionPanel::refreshPorts);
    top->addWidget(m_typeBox, 1);
    top->addWidget(m_refreshBtn);
    root->addLayout(top);

    m_stack = new QStackedWidget(this);
    buildSerialPage();
    buildTcpClientPage();
    buildTcpServerPage();
    buildUdpPage();
    root->addWidget(m_stack, 1);

    m_autoRe = new QCheckBox(tr("Auto-reconnect"), this);
    m_autoRe->setChecked(true);
    m_autoRe->setToolTip(tr("Re-attach after USB reset / unplug with back-off"));
    root->addWidget(m_autoRe);

    m_connectBtn = new QPushButton(tr("Connect"), this);
    m_connectBtn->setIcon(IconLoader::icon(QStringLiteral("connect")));
    connect(m_connectBtn, &QPushButton::clicked, this, [this] {
        if (m_connected)
            emit disconnectRequested();
        else
            emit connectRequested();
    });
    root->addWidget(m_connectBtn);

    refreshPorts();
}

PortType ConnectionPanel::currentType() const
{
    return static_cast<PortType>(m_typeBox->currentIndex());
}

SerialSettings ConnectionPanel::serialSettings() const
{
    SerialSettings s;
    s.portName = m_portBox->currentData().toString();
    if (s.portName.isEmpty())
        s.portName = m_portBox->currentText().section(QChar(u' '), 0, 0);
    s.baudRate = m_baudBox->currentText().toInt();
    s.dataBits = m_dataBox->currentData().toInt();
    s.parity = m_parityBox->currentData().toInt();
    s.stopBits = m_stopBox->currentData().toInt();
    s.flowControl = m_flowBox->currentData().toInt();
    s.dtr = m_dtrBox->isChecked();
    s.rts = m_rtsBox->isChecked();
    return s;
}

TcpClientSettings ConnectionPanel::tcpClientSettings() const
{
    TcpClientSettings s;
    s.host = m_tcHost->text().trimmed();
    s.port = static_cast<quint16>(m_tcPort->value());
    return s;
}

TcpServerSettings ConnectionPanel::tcpServerSettings() const
{
    TcpServerSettings s;
    s.listenPort = static_cast<quint16>(m_tsPort->value());
    s.maxClients = m_tsMax->value();
    return s;
}

UdpSettings ConnectionPanel::udpSettings() const
{
    UdpSettings s;
    s.localPort = static_cast<quint16>(m_udpLocal->value());
    s.remoteHost = m_udpHost->text().trimmed();
    s.remotePort = static_cast<quint16>(m_udpRemote->value());
    return s;
}

bool ConnectionPanel::autoReconnect() const
{
    return m_autoRe->isChecked();
}

void ConnectionPanel::setConnected(bool connected, const QString &status)
{
    m_connected = connected;
    m_connectBtn->setText(connected ? tr("Disconnect") : tr("Connect"));
    m_connectBtn->setIcon(IconLoader::icon(connected ? QStringLiteral("disconnect") : QStringLiteral("connect")));
    m_connectBtn->setToolTip(status);
    m_typeBox->setEnabled(!connected);
    m_stack->setEnabled(!connected);
}

void ConnectionPanel::refreshPorts()
{
    const QString prev = m_portBox ? m_portBox->currentData().toString() : QString();
    m_portBox->clear();
    const auto ports = SerialEnumerator::availablePorts();
    for (const SerialPortInfo &p : ports) {
        QString label = p.portName;
        if (!p.description.isEmpty() && p.description != p.portName)
            label += QStringLiteral(" — ") + p.description;
        else if (!p.hardwareId.isEmpty())
            label += QStringLiteral(" (%1)").arg(p.hardwareId);
        m_portBox->addItem(label, p.portName);
    }
    if (m_portBox->count() == 0)
        m_portBox->addItem(tr("(no ports found)"), QString());
    if (!prev.isEmpty()) {
        const int idx = m_portBox->findData(prev);
        if (idx >= 0)
            m_portBox->setCurrentIndex(idx);
    }
}

void ConnectionPanel::loadFromStore(const SerialSettings &s, const TcpClientSettings &tc,
                                    const TcpServerSettings &ts, const UdpSettings &u,
                                    PortType last, bool autoRe)
{
    m_typeBox->setCurrentIndex(static_cast<int>(last));
    m_stack->setCurrentIndex(static_cast<int>(last));
    // Serial: rescan then select stored port or baud.
    refreshPorts();
    if (!s.portName.isEmpty()) {
        const int idx = m_portBox->findData(s.portName);
        if (idx >= 0)
            m_portBox->setCurrentIndex(idx);
    }
    m_baudBox->setCurrentText(QString::number(s.baudRate));
    auto setByData = [](QComboBox *box, int v) {
        const int i = box->findData(v);
        if (i >= 0)
            box->setCurrentIndex(i);
    };
    setByData(m_dataBox, s.dataBits);
    setByData(m_parityBox, s.parity);
    setByData(m_stopBox, s.stopBits);
    setByData(m_flowBox, s.flowControl);
    m_dtrBox->setChecked(s.dtr);
    m_rtsBox->setChecked(s.rts);
    m_tcHost->setText(tc.host);
    m_tcPort->setValue(tc.port);
    m_tsPort->setValue(ts.listenPort);
    m_tsMax->setValue(ts.maxClients);
    m_udpLocal->setValue(u.localPort);
    m_udpHost->setText(u.remoteHost);
    m_udpRemote->setValue(u.remotePort);
    m_autoRe->setChecked(autoRe);
}

void ConnectionPanel::buildSerialPage()
{
    auto *page = new QWidget(this);
    auto *form = new QFormLayout(page);
    m_portBox = new QComboBox(page);
    m_portBox->setEditable(false);
    m_baudBox = new QComboBox(page);
    m_baudBox->setEditable(true);
    for (int b : {9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600})
        m_baudBox->addItem(QString::number(b));
    m_baudBox->setCurrentText(QStringLiteral("115200"));
    m_dataBox = new QComboBox(page);
    m_dataBox->addItem(QStringLiteral("5"), 5);
    m_dataBox->addItem(QStringLiteral("6"), 6);
    m_dataBox->addItem(QStringLiteral("7"), 7);
    m_dataBox->addItem(QStringLiteral("8"), 8);
    m_dataBox->setCurrentIndex(3);
    m_parityBox = new QComboBox(page);
    m_parityBox->addItem(tr("None"), 0);
    m_parityBox->addItem(tr("Odd"), 1);
    m_parityBox->addItem(tr("Even"), 2);
    m_parityBox->addItem(tr("Mark"), 3);
    m_parityBox->addItem(tr("Space"), 4);
    m_stopBox = new QComboBox(page);
    m_stopBox->addItem(tr("1"), 1);
    m_stopBox->addItem(tr("1.5"), 3);
    m_stopBox->addItem(tr("2"), 2);
    m_flowBox = new QComboBox(page);
    m_flowBox->addItem(tr("None"), 0);
    m_flowBox->addItem(tr("RTS/CTS"), 1);
    m_flowBox->addItem(tr("XON/XOFF"), 2);
    m_dtrBox = new QCheckBox(tr("DTR"), page);
    m_dtrBox->setChecked(true);
    m_rtsBox = new QCheckBox(tr("RTS"), page);
    auto *lineRow = new QHBoxLayout();
    lineRow->addWidget(m_dtrBox);
    lineRow->addWidget(m_rtsBox);
    auto *lineWrap = new QWidget(page);
    lineWrap->setLayout(lineRow);
    lineRow->setContentsMargins(0, 0, 0, 0);
    form->addRow(tr("Port"), m_portBox);
    form->addRow(tr("Baud"), m_baudBox);
    form->addRow(tr("Data bits"), m_dataBox);
    form->addRow(tr("Parity"), m_parityBox);
    form->addRow(tr("Stop bits"), m_stopBox);
    form->addRow(tr("Flow"), m_flowBox);
    form->addRow(tr("Lines"), lineWrap);
    m_stack->addWidget(page);
}

void ConnectionPanel::buildTcpClientPage()
{
    auto *page = new QWidget(this);
    auto *form = new QFormLayout(page);
    m_tcHost = new QLineEdit(QStringLiteral("192.168.4.1"), page);
    m_tcPort = new QSpinBox(page);
    m_tcPort->setRange(1, 65535);
    m_tcPort->setValue(3333);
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
    m_tsPort->setValue(3333);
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
    m_udpLocal->setValue(4444);
    m_udpHost = new QLineEdit(QStringLiteral("192.168.4.1"), page);
    m_udpRemote = new QSpinBox(page);
    m_udpRemote->setRange(1, 65535);
    m_udpRemote->setValue(4444);
    form->addRow(tr("Local port"), m_udpLocal);
    form->addRow(tr("Remote host"), m_udpHost);
    form->addRow(tr("Remote port"), m_udpRemote);
    m_stack->addWidget(page);
}

} // namespace ioview
