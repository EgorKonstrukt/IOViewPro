// SPDX-License-Identifier: MPL-2.0
#include "ui/CrcToolDialog.h"

#include "utils/Crc.h"
#include "utils/HexCodec.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>

namespace ioview {

CrcToolDialog::CrcToolDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("CRC calculator"));
    setMinimumWidth(420);
    auto *root = new QVBoxLayout(this);
    auto *form = new QFormLayout();
    m_inputMode = new QComboBox(this);
    m_inputMode->addItems({tr("ASCII"), tr("HEX")});
    m_input = new QLineEdit(this);
    m_input->setPlaceholderText(tr("e.g. Hello or 48 65 6C 6C 6F"));
    m_out = new QLabel(this);
    m_out->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_out->setWordWrap(true);
    form->addRow(tr("Input mode"), m_inputMode);
    form->addRow(tr("Input"), m_input);
    form->addRow(tr("Result"), m_out);
    root->addLayout(form);
    connect(m_input, &QLineEdit::textChanged, this, &CrcToolDialog::recalc);
    connect(m_inputMode, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &CrcToolDialog::recalc);
    recalc();
}

void CrcToolDialog::recalc()
{
    QByteArray bytes;
    if (m_inputMode->currentIndex() == 1) {
        const HexParseResult r = HexCodec::parse(m_input->text());
        if (!r.ok) {
            m_out->setText(r.error);
            return;
        }
        bytes = r.bytes;
    } else {
        bytes = m_input->text().toUtf8();
    }
    m_out->setText(tr("CRC-8: 0x%1   Modbus: 0x%2   CCITT: 0x%3   CRC-32: 0x%4\n"
                      "SUM8: 0x%5   SUM16: 0x%6   HEX: %7")
                       .arg(Crc::crc8(bytes), 2, 16, QChar(u'0'))
                       .arg(Crc::crc16Modbus(bytes), 4, 16, QChar(u'0'))
                       .arg(Crc::crc16Ccitt(bytes), 4, 16, QChar(u'0'))
                       .arg(Crc::crc32(bytes), 8, 16, QChar(u'0'))
                       .arg(Crc::checksum8(bytes), 2, 16, QChar(u'0'))
                       .arg(Crc::checksum16(bytes), 4, 16, QChar(u'0'))
                       .arg(QString::fromLatin1(bytes.toHex(' ').toUpper())));
}

} // namespace ioview
