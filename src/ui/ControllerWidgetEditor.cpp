// SPDX-License-Identifier: MPL-2.0
// IOViewPro — modal editor for one controller widget definition.
#include "ui/ControllerWidgetEditor.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>

namespace ioview {

ControllerWidgetEditor::ControllerWidgetEditor(const ControllerWidget &initial, QWidget *parent)
    : QDialog(parent)
    , m_initial(initial)
{
        setWindowTitle(tr("Controller widget"));
        auto *form = new QFormLayout(this);

        m_nameEdit = new QLineEdit(initial.name, this);
        form->addRow(tr("Name"), m_nameEdit);

        auto *typeLabel = new QLabel(initial.type, this);
        form->addRow(tr("Type"), typeLabel);

        m_payloadEdit = new QLineEdit(initial.payload, this);
        m_payloadEdit->setPlaceholderText(
            initial.type == QStringLiteral("led")
                ? tr("RX text pattern that lights the LED")
                : tr("Command template, %v = value (e.g. SPEED=%v\\r\\n)"));
        form->addRow(initial.type == QStringLiteral("led") ? tr("Watch pattern") : tr("Command"),
                     m_payloadEdit);

        m_formatBox = new QComboBox(this);
        m_formatBox->addItems({tr("ASCII"), tr("HEX")});
        m_formatBox->setCurrentIndex(initial.isHex ? 1 : 0);
        form->addRow(tr("Encoding"), m_formatBox);

        m_endingBox = new QComboBox(this);
        m_endingBox->addItems({tr("None"), tr("LF"), tr("CR"), tr("CRLF")});
        m_endingBox->setCurrentIndex(initial.ending);
        form->addRow(tr("Line ending"), m_endingBox);

        const bool ranged = initial.type == QStringLiteral("slider") || initial.type == QStringLiteral("spin")
            || initial.type == QStringLiteral("dial");
        m_minSpin = new QSpinBox(this);
        m_minSpin->setRange(-100000, 100000);
        m_minSpin->setValue(initial.minValue);
        m_minSpin->setEnabled(ranged);
        form->addRow(tr("Minimum"), m_minSpin);

        m_maxSpin = new QSpinBox(this);
        m_maxSpin->setRange(-100000, 100000);
        m_maxSpin->setValue(initial.maxValue);
        m_maxSpin->setEnabled(ranged);
        form->addRow(tr("Maximum"), m_maxSpin);

        m_valueSpin = new QSpinBox(this);
        m_valueSpin->setRange(-100000, 100000);
        m_valueSpin->setValue(initial.value);
        m_valueSpin->setEnabled(ranged);
        form->addRow(tr("Initial value"), m_valueSpin);

        const bool led = initial.type == QStringLiteral("led");
        m_formatBox->setEnabled(!led);
        m_endingBox->setEnabled(!led);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        form->addRow(buttons);
    }

ControllerWidget ControllerWidgetEditor::result() const
{
        ControllerWidget w = m_initial;
        w.name = m_nameEdit->text().trimmed();
        w.payload = m_payloadEdit->text();
        w.isHex = m_formatBox->currentIndex() == 1;
        w.ending = m_endingBox->currentIndex();
        w.minValue = m_minSpin->value();
        w.maxValue = qMax(m_minSpin->value(), m_maxSpin->value());
        w.value = qBound(w.minValue, m_valueSpin->value(), w.maxValue);
        return w;
}

ControllerWidget defaultControllerWidget(const QString &type)
{
    ControllerWidget w;
    w.type = type;
    w.ending = 1; // LF
    if (type == QStringLiteral("button")) {
        w.name = QStringLiteral("Ping");
        w.payload = QStringLiteral("PING");
    } else if (type == QStringLiteral("toggle")) {
        w.name = QStringLiteral("Power");
        w.payload = QStringLiteral("PWR=%v");
    } else if (type == QStringLiteral("slider")) {
        w.name = QStringLiteral("Speed");
        w.payload = QStringLiteral("SPEED=%v");
        w.minValue = 0;
        w.maxValue = 100;
        w.value = 50;
    } else if (type == QStringLiteral("dial")) {
        w.name = QStringLiteral("Volume");
        w.payload = QStringLiteral("VOL=%v");
        w.minValue = 0;
        w.maxValue = 100;
        w.value = 50;
    } else if (type == QStringLiteral("spin")) {
        w.name = QStringLiteral("Position");
        w.payload = QStringLiteral("POS=%v");
        w.minValue = 0;
        w.maxValue = 100;
        w.value = 0;
    } else if (type == QStringLiteral("checkbox")) {
        w.name = QStringLiteral("Aux");
        w.payload = QStringLiteral("AUX=%v");
    } else if (type == QStringLiteral("lineedit")) {
        w.name = QStringLiteral("Command");
        w.payload = QStringLiteral("%v");
    } else if (type == QStringLiteral("led")) {
        w.name = QStringLiteral("Ready");
        w.payload = QStringLiteral("ready");
    }
    return w;
}

} // namespace ioview

