// SPDX-License-Identifier: MPL-2.0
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
    connect(m_typeBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, [this](int i) { m_stack->setCurrentIndex(i); });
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
    m_extraLabel = new QLabel(this);
    m_extraLabel->setWordWrap(true);
    m_extraLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(m_extraLabel);

    refreshPorts();
}

PortType ConnectionPanel::currentType() const
{
    return static_cast<PortType>(m_typeBox->currentIndex());
}

SerialSettings ConnectionPanel::serialSettings() const
{
    SerialSettings s;
    // The combo is editable: the visible text is authoritative. An exact item
    // match resolves through its data; free text contributes its first word.
    // The "(no ports found)" placeholder yields an empty name on purpose.
    const QString typed = m_portBox->lineEdit() ? m_portBox->lineEdit()->text().trimmed()
                                                : m_portBox->currentText().trimmed();
    if (!typed.isEmpty() && !typed.startsWith(QChar(u'('))) {
        const int idx = m_portBox->findText(typed);
        s.portName = idx >= 0 ? m_portBox->itemData(idx).toString()
                              : typed.section(QChar(u' '), 0, 0);
    }
    if (s.portName.isEmpty())
        s.portName = m_portBox->currentData().toString();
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
    // Live line tools need an open serial handle. A child of a disabled
    // container can never be enabled, so keep the stack enabled while a
    // serial port is live and freeze the configuration widgets individually.
    const bool serialLive = connected && currentType() == PortType::Serial;
    m_stack->setEnabled(!connected || serialLive);
    for (QWidget *w : {static_cast<QWidget *>(m_presetBox), static_cast<QWidget *>(m_portBox),
                       static_cast<QWidget *>(m_baudBox), static_cast<QWidget *>(m_dataBox),
                       static_cast<QWidget *>(m_parityBox), static_cast<QWidget *>(m_stopBox),
                       static_cast<QWidget *>(m_flowBox), static_cast<QWidget *>(m_dtrBox),
                       static_cast<QWidget *>(m_rtsBox)})
        w->setEnabled(!connected);
    m_dtrBtn->setEnabled(serialLive);
    m_rtsBtn->setEnabled(serialLive);
    m_breakBtn->setEnabled(serialLive);
    m_espBootBtn->setEnabled(serialLive);
    m_espRunBtn->setEnabled(serialLive);
    if (serialLive)
        syncLineButtons(m_dtrBox->isChecked(), m_rtsBox->isChecked());
    else
        setModemLines(false, false, false, false, false);
    if (!connected)
        setExtraStatus(QString());
}

void ConnectionPanel::setExtraStatus(const QString &text)
{
    m_extraLabel->setText(text);
}

void ConnectionPanel::setSerialSelection(const QString &portName, int baud)
{
    m_typeBox->setCurrentIndex(static_cast<int>(PortType::Serial));
    m_stack->setCurrentIndex(static_cast<int>(PortType::Serial));
    refreshPorts();
    int idx = m_portBox->findData(portName);
    if (idx < 0) {
        // Port not enumerated (yet): add it so --port still works verbatim.
        m_portBox->addItem(portName, portName);
        idx = m_portBox->count() - 1;
    }
    m_portBox->setCurrentIndex(idx);
    if (baud > 0)
        m_baudBox->setCurrentText(QString::number(baud));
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
        QStringList tipParts;
        if (!p.description.isEmpty())
            tipParts.append(p.description);
        if (!p.hardwareId.isEmpty())
            tipParts.append(p.hardwareId);
        if (!p.chipLabel.isEmpty())
            tipParts.append(p.chipLabel);
        if (p.vid || p.pid)
            tipParts.append(QStringLiteral("VID:PID %1:%2").arg(p.vid, 4, 16, QChar(u'0')).arg(p.pid, 4, 16, QChar(u'0')).toUpper());
        m_portBox->setItemData(m_portBox->count() - 1, tipParts.join(QStringLiteral("\n")), Qt::ToolTipRole);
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
    selectByData(m_dataBox, s.dataBits);
    selectByData(m_parityBox, s.parity);
    selectByData(m_stopBox, s.stopBits);
    selectByData(m_flowBox, s.flowControl);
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

void ConnectionPanel::selectByData(QComboBox *box, int value)
{
    const int i = box->findData(value);
    if (i >= 0)
        box->setCurrentIndex(i);
}

} // namespace ioview
