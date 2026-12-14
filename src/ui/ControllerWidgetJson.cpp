// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ControllerWidget <-> JSON persistence helpers.
#include "ui/ControllerWidgetJson.h"

namespace ioview {

QJsonObject controllerWidgetToJson(const ControllerWidget &w)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), w.id);
    obj.insert(QStringLiteral("type"), w.type);
    obj.insert(QStringLiteral("name"), w.name);
    obj.insert(QStringLiteral("payload"), w.payload);
    obj.insert(QStringLiteral("isHex"), w.isHex);
    obj.insert(QStringLiteral("ending"), w.ending);
    obj.insert(QStringLiteral("minValue"), w.minValue);
    obj.insert(QStringLiteral("maxValue"), w.maxValue);
    obj.insert(QStringLiteral("value"), w.value);
    obj.insert(QStringLiteral("checked"), w.checked);
    return obj;
}

ControllerWidget controllerWidgetFromJson(const QJsonObject &obj)
{
    ControllerWidget w;
    w.id = obj.value(QStringLiteral("id")).toString();
    w.type = obj.value(QStringLiteral("type")).toString();
    w.name = obj.value(QStringLiteral("name")).toString();
    w.payload = obj.value(QStringLiteral("payload")).toString();
    w.isHex = obj.value(QStringLiteral("isHex")).toBool(false);
    w.ending = qBound(0, obj.value(QStringLiteral("ending")).toInt(1), 3);
    w.minValue = obj.value(QStringLiteral("minValue")).toInt(0);
    w.maxValue = obj.value(QStringLiteral("maxValue")).toInt(100);
    w.value = obj.value(QStringLiteral("value")).toInt(0);
    w.checked = obj.value(QStringLiteral("checked")).toBool(false);
    return w;
}

bool isSendableType(const QString &type)
{
    return type != QStringLiteral("led");
}

} // namespace ioview

