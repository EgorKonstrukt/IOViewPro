// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ConnectionPanel serial page (line settings, live control, modem LEDs).
#include "ui/ConnectionPanel.h"
#include "ui/Palette.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>

namespace ioview {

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
        l->setStyleSheet(QStringLiteral("color: %1; border: 1px solid %2; border-radius: 3px;").arg(palette::kMutedText.name(), palette::kBorder.name()));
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
            ? QStringLiteral("color: %1; background: %2; border: 1px solid %2; border-radius: 3px;").arg(palette::kOkText.name(), palette::kOk.name())
            : QStringLiteral("color: %1; border: 1px solid %2; border-radius: 3px;").arg(palette::kMutedText.name(), palette::kBorder.name()));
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

} // namespace ioview

