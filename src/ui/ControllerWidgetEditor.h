// SPDX-License-Identifier: MPL-2.0
// IOViewPro — modal editor for one controller widget definition.
#pragma once

#include "ui/ControllerWidgetJson.h"

#include <QDialog>

class QComboBox;
class QLineEdit;
class QSpinBox;

namespace ioview {

/// Modal editor for one controller widget definition.
class ControllerWidgetEditor : public QDialog {
public:
    explicit ControllerWidgetEditor(const ControllerWidget &initial, QWidget *parent = nullptr);

    /// Edited definition: name trimmed, range ordered, value clamped.
    ControllerWidget result() const;

private:
    ControllerWidget m_initial;
    QLineEdit *m_nameEdit = nullptr;
    QLineEdit *m_payloadEdit = nullptr;
    QComboBox *m_formatBox = nullptr;
    QComboBox *m_endingBox = nullptr;
    QSpinBox *m_minSpin = nullptr;
    QSpinBox *m_maxSpin = nullptr;
    QSpinBox *m_valueSpin = nullptr;
};

/// Fresh widget definition of the given type (the toolbar "Add" flow).
ControllerWidget defaultControllerWidget(const QString &type);

} // namespace ioview
