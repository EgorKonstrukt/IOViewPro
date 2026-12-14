// SPDX-License-Identifier: MPL-2.0
#include "ui/UsbPanel.h"

#include "io/SerialEnumerator.h"
#include "io/UsbInfoProvider.h"
#include "ui/IconLoader.h"

#include <QHeaderView>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace ioview {

UsbPanel::UsbPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    auto *btn = new QPushButton(tr("Refresh"), this);
    btn->setIcon(IconLoader::icon(QStringLiteral("refresh")));
    connect(btn, &QPushButton::clicked, this, &UsbPanel::refresh);
    root->addWidget(btn);
    auto *tree = new QTreeWidget(this);
    tree->setObjectName(QStringLiteral("usbTree"));
    tree->setHeaderLabels({tr("Device"), tr("VID:PID"), tr("Serial"), tr("Location"), tr("Detail")});
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    root->addWidget(tree, 1);
    refresh();
}

void UsbPanel::refresh()
{
    auto *tree = findChild<QTreeWidget *>(QStringLiteral("usbTree"));
    if (!tree)
        return;
    tree->clear();
    const auto devs = UsbInfoProvider::enumerate();
    for (const UsbDeviceInfo &d : devs) {
        const QString vidpid = (d.vid || d.pid)
            ? QStringLiteral("%1:%2").arg(d.vid, 4, 16, QChar(u'0')).arg(d.pid, 4, 16, QChar(u'0')).toUpper()
            : QStringLiteral("—");
        auto *item = new QTreeWidgetItem(tree);
        QString device = d.description.isEmpty() ? d.hardwareId : d.description;
        const QString chip = SerialEnumerator::chipLabelFor(d.vid, d.pid);
        if (!chip.isEmpty())
            device += QStringLiteral("  [%1]").arg(chip);
        item->setText(0, device);
        item->setText(1, vidpid);
        item->setText(2, d.serial.isEmpty() ? QStringLiteral("—") : d.serial);
        item->setText(3, d.location.isEmpty() ? QStringLiteral("—") : d.location);
        item->setText(4, d.manufacturer.isEmpty() ? d.hardwareId : d.manufacturer);
        item->setToolTip(0, QStringLiteral("%1\n%2").arg(d.hardwareId, d.location));
    }
    if (devs.isEmpty()) {
        auto *item = new QTreeWidgetItem(tree);
        item->setText(0, tr("(no USB devices reported by OS)"));
    }
}

} // namespace ioview
