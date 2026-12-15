// SPDX-License-Identifier: MPL-2.0
// IOViewPro — CaptureTriggerDialog: edit capture trigger rules.
#pragma once

#include "core/CaptureTrigger.h"

#include <QDialog>
#include <QVector>

class QTableWidget;

namespace ioview {

class CaptureTriggerDialog : public QDialog {
    Q_OBJECT
public:
    explicit CaptureTriggerDialog(const QVector<CaptureTriggerRule> &rules, QWidget *parent = nullptr);

    /// Rules from the table (rows with an empty pattern are dropped).
    QVector<CaptureTriggerRule> rules() const;

private:
    void addRow(const CaptureTriggerRule &rule);
    QTableWidget *m_table = nullptr;
};

} // namespace ioview
