// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ControllerWidget <-> JSON persistence helpers.
#pragma once

#include "ui/ControllerPanel.h"

#include <QJsonObject>

namespace ioview {

/// Serialize one controller widget definition for QSettings persistence.
QJsonObject controllerWidgetToJson(const ControllerWidget &w);
/// Rebuild a definition from persisted JSON (bounds clamped like the store).
ControllerWidget controllerWidgetFromJson(const QJsonObject &obj);
/// False for indicator-only types (LED) that never transmit.
bool isSendableType(const QString &type);

} // namespace ioview
