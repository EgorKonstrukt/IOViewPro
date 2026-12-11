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
    m_presetBox = new QComboBox(page);
    m_presetBox->setToolTip(tr("One-click line profile for known MCUs and bridges"));
    for (const SerialPreset &p : serialPresets())
        m_presetBox->addItem(p.name);
    connect(m_presetBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, [this](int i) {
        const auto presets = serialPresets();
        if (i < 0 || i >= presets.size())
            return;
        const SerialPreset &p = presets.at(i);
        m_baudBox->setCurrentText(QString::number(p.baudRate));
        auto setByData = [](QComboBox *box, int v) {
            const int k = box->findData(v);
            if (k >= 0)
                box->setCurrentIndex(k);
        };
        setByData(m_dataBox, p.dataBits);
        setByData(m_parityBox, p.parity);
        setByData(m_stopBox, p.stopBits);
        setByData(m_flowBox, p.flowControl);
        m_dtrBox->setChecked(p.dtr);
        m_rtsBox->setChecked(p.rts);
    });
    m_portBox = new QComboBox(page);
    // Editable so a port that is not enumerated right now (/Bluetooth SPP,
    // just-plugged bridge) can still be typed in verbatim.
    m_portBox->setEditable(true);
    m_portBox->setToolTip(tr("Serial port — pick from the list or type a name (e.g. COM99)"));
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
    form->addRow(tr("Preset"), m_presetBox);
    form->addRow(tr("Port"), m_portBox);
    form->addRow(tr("Baud"), m_baudBox);
    form->addRow(tr("Data bits"), m_dataBox);
    form->addRow(tr("Parity"), m_parityBox);
    form->addRow(tr("Stop bits"), m_stopBox);
    form->addRow(tr("Flow"), m_flowBox);
    form->addRow(tr("Lines"), lineWrap);

    // -- live line control (active only while connected) -----------------------
    m_dtrBtn = new QPushButton(tr("DTR"), page);
    m_dtrBtn->setCheckable(true);
    m_dtrBtn->setToolTip(tr("Toggle DTR now (devkit auto-reset circuits)"));
    m_rtsBtn = new QPushButton(tr("RTS"), page);
    m_rtsBtn->setCheckable(true);
    m_rtsBtn->setToolTip(tr("Toggle RTS now"));
    m_breakBtn = new QPushButton(tr("BREAK"), page);
    m_breakBtn->setToolTip(tr("Assert BREAK for 250 ms (e.g. SYSRQ-style MCU entry)"));
    connect(m_dtrBtn, &QPushButton::toggled, this, &ConnectionPanel::dtrToggled);
    connect(m_rtsBtn, &QPushButton::toggled, this, &ConnectionPanel::rtsToggled);
    connect(m_breakBtn, &QPushButton::clicked, this, &ConnectionPanel::breakRequested);
    auto *lineBtnRow = new QHBoxLayout();
    lineBtnRow->addWidget(m_dtrBtn);
    lineBtnRow->addWidget(m_rtsBtn);
    lineBtnRow->addWidget(m_breakBtn);
    auto *lineBtnWrap = new QWidget(page);
    lineBtnWrap->setLayout(lineBtnRow);
    lineBtnRow->setContentsMargins(0, 0, 0, 0);
    form->addRow(tr("Control"), lineBtnWrap);

    // -- ESP32 ROM helpers (DTR=GPIO0, RTS=EN on classic devkits) --------------
    m_espBootBtn = new QPushButton(tr("ESP32 BOOT"), page);
    m_espBootBtn->setToolTip(tr("Reset into ROM download mode (GPIO0 LOW + EN pulse)"));
    m_espRunBtn = new QPushButton(tr("ESP32 RUN"), page);
    m_espRunBtn->setToolTip(tr("Reset into flashed firmware"));
    connect(m_espBootBtn, &QPushButton::clicked, this, &ConnectionPanel::espBootRequested);
    connect(m_espRunBtn, &QPushButton::clicked, this, &ConnectionPanel::espRunRequested);
    auto *espRow = new QHBoxLayout();
    espRow->addWidget(m_espBootBtn);
    espRow->addWidget(m_espRunBtn);
    auto *espWrap = new QWidget(page);
    espWrap->setLayout(espRow);
    espRow->setContentsMargins(0, 0, 0, 0);
    form->addRow(tr("ESP32"), espWrap);

    // -- modem-input LEDs (polled by MainWindow while connected) --------------
    auto led = [](const QString &t) {
        auto *l = new QLabel(t);
        l->setAlignment(Qt::AlignCenter);
        l->setMinimumWidth(38);
        l->setStyleSheet(QStringLiteral("color: #848d97; border: 1px solid #3a3a3a; border-radius: 3px;"));
        return l;
    };
    m_ctsLed = led(QStringLiteral("CTS"));
    m_dsrLed = led(QStringLiteral("DSR"));
    m_dcdLed = led(QStringLiteral("DCD"));
    m_riLed = led(QStringLiteral("RI"));
    auto *ledRow = new QHBoxLayout();
    ledRow->addWidget(m_ctsLed);
    ledRow->addWidget(m_dsrLed);
    ledRow->addWidget(m_dcdLed);
    ledRow->addWidget(m_riLed);
    auto *ledWrap = new QWidget(page);
    ledWrap->setLayout(ledRow);
    ledRow->setContentsMargins(0, 0, 0, 0);
    form->addRow(tr("Inputs"), ledWrap);

    for (auto *b : {m_dtrBtn, m_rtsBtn, m_breakBtn, m_espBootBtn, m_espRunBtn})
        b->setEnabled(false);
    m_stack->addWidget(page);
}

void ConnectionPanel::setModemLines(bool cts, bool dsr, bool dcd, bool ri, bool valid)
{
    struct Item {
        QLabel *label;
        bool on;
    };
    for (const Item it : {Item{m_ctsLed, cts}, Item{m_dsrLed, dsr}, Item{m_dcdLed, dcd}, Item{m_riLed, ri}}) {
        it.label->setStyleSheet(valid && it.on
            ? QStringLiteral("color: #062b12; background: #3fb950; border: 1px solid #3fb950; border-radius: 3px;")
            : QStringLiteral("color: #848d97; border: 1px solid #3a3a3a; border-radius: 3px;"));
    }
}

void ConnectionPanel::syncLineButtons(bool dtr, bool rts)
{
    m_dtrBtn->blockSignals(true);
    m_rtsBtn->blockSignals(true);
    m_dtrBtn->setChecked(dtr);
    m_rtsBtn->setChecked(rts);
    m_dtrBtn->blockSignals(false);
    m_rtsBtn->blockSignals(false);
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
