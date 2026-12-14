// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ConnectionPanel serial page (line settings form).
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
        selectByData(m_dataBox, p.dataBits);
        selectByData(m_parityBox, p.parity);
        selectByData(m_stopBox, p.stopBits);
        selectByData(m_flowBox, p.flowControl);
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

    m_stack->addWidget(page);
}

} // namespace ioview
