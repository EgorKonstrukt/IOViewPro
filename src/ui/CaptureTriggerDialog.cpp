// SPDX-License-Identifier: MPL-2.0
// IOViewPro — CaptureTriggerDialog implementation.
#include "ui/CaptureTriggerDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace ioview {

CaptureTriggerDialog::CaptureTriggerDialog(const QVector<CaptureTriggerRule> &rules, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Capture triggers"));
    auto *root = new QVBoxLayout(this);

    m_table = new QTableWidget(0, 7, this);
    m_table->setHorizontalHeaderLabels(
        {tr("Pattern"), tr("Regex"), tr("Case"), tr("Dir"), tr("Pre"), tr("Post"), tr("Output path (%d = #)")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    for (const CaptureTriggerRule &rule : rules)
        addRow(rule);
    root->addWidget(m_table, 1);

    auto *buttons = new QHBoxLayout();
    auto *addBtn = new QPushButton(tr("Add rule"), this);
    connect(addBtn, &QPushButton::clicked, this, [this] {
        CaptureTriggerRule rule;
        rule.pattern = QStringLiteral("pattern");
        rule.outputPath = QStringLiteral("trigger-%d.iovcap");
        addRow(rule);
    });
    auto *removeBtn = new QPushButton(tr("Remove selected"), this);
    connect(removeBtn, &QPushButton::clicked, this, [this] {
        const int row = m_table->currentRow();
        if (row >= 0)
            m_table->removeRow(row);
    });
    buttons->addWidget(addBtn);
    buttons->addWidget(removeBtn);
    buttons->addStretch(1);
    root->addLayout(buttons);

    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(box);
    resize(720, 360);
}

void CaptureTriggerDialog::addRow(const CaptureTriggerRule &rule)
{
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    m_table->setItem(row, 0, new QTableWidgetItem(rule.pattern));
    auto *regexItem = new QTableWidgetItem();
    regexItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    regexItem->setCheckState(rule.useRegex ? Qt::Checked : Qt::Unchecked);
    m_table->setItem(row, 1, regexItem);
    auto *caseItem = new QTableWidgetItem();
    caseItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    caseItem->setCheckState(rule.caseSensitive ? Qt::Checked : Qt::Unchecked);
    m_table->setItem(row, 2, caseItem);
    auto *dirBox = new QComboBox(m_table);
    dirBox->addItems({QStringLiteral("RX"), QStringLiteral("TX")});
    dirBox->setCurrentIndex(rule.direction == Direction::Tx ? 1 : 0);
    m_table->setCellWidget(row, 3, dirBox);
    m_table->setItem(row, 4, new QTableWidgetItem(QString::number(rule.preEntries)));
    m_table->setItem(row, 5, new QTableWidgetItem(QString::number(rule.postEntries)));
    m_table->setItem(row, 6, new QTableWidgetItem(rule.outputPath));
}

QVector<CaptureTriggerRule> CaptureTriggerDialog::rules() const
{
    QVector<CaptureTriggerRule> result;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        CaptureTriggerRule rule;
        const auto *patternItem = m_table->item(row, 0);
        rule.pattern = patternItem ? patternItem->text().trimmed() : QString();
        if (rule.pattern.isEmpty())
            continue;
        const auto *regexItem = m_table->item(row, 1);
        rule.useRegex = regexItem && regexItem->checkState() == Qt::Checked;
        const auto *caseItem = m_table->item(row, 2);
        rule.caseSensitive = caseItem && caseItem->checkState() == Qt::Checked;
        if (auto *dirBox = qobject_cast<QComboBox *>(m_table->cellWidget(row, 3)))
            rule.direction = dirBox->currentIndex() == 1 ? Direction::Tx : Direction::Rx;
        const auto *preItem = m_table->item(row, 4);
        rule.preEntries = qBound(0, preItem ? preItem->text().toInt() : 10, 10000);
        const auto *postItem = m_table->item(row, 5);
        rule.postEntries = qBound(0, postItem ? postItem->text().toInt() : 10, 10000);
        const auto *pathItem = m_table->item(row, 6);
        rule.outputPath = pathItem ? pathItem->text().trimmed() : QString();
        if (rule.outputPath.isEmpty())
            continue;
        result.append(rule);
    }
    return result;
}

} // namespace ioview
