// SPDX-License-Identifier: MPL-2.0
// IOViewPro — UsbPanel: read-only USB device tree (no drivers needed).
#pragma once

#include <QWidget>

class QPushButton;
class QTreeWidget;

namespace ioview {

/// Lists OS-visible USB devices with VID/PID/serial. Inspection only:
/// confirms enumeration before chasing firmware bugs, no endpoint I/O.
class UsbPanel : public QWidget {
    Q_OBJECT
public:
    explicit UsbPanel(QWidget *parent = nullptr);

private slots:
    void refresh();
};

} // namespace ioview
