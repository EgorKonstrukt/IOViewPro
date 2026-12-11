// SPDX-License-Identifier: MPL-2.0
// IOViewPro — CRC / converter toolbox dialog.
#pragma once

#include <QDialog>

class QComboBox;
class QLineEdit;
class QLabel;

namespace ioview {

/// Modal toolbox: CRC-8 / Modbus / CCITT / CRC-32 over ASCII or HEX input,
/// plus a text⇄hex converter. Pure function of the input — no I/O state.
class CrcToolDialog : public QDialog {
    Q_OBJECT
public:
    explicit CrcToolDialog(QWidget *parent = nullptr);

private slots:
    void recalc();

private:
    QComboBox *m_inputMode = nullptr; ///< ASCII | HEX.
    QLineEdit *m_input = nullptr;
    QLabel *m_out = nullptr;
};

} // namespace ioview
