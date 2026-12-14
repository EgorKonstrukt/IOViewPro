// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP shared JSON-RPC/schema helpers (internal).
#include "core/McpUtil.h"

#include "utils/HexCodec.h"
#include "utils/Timestamp.h"

#include <QJsonArray>

namespace ioview {
namespace mcp_detail {

QJsonObject rpcError(const QJsonValue &id, int code, const QString &message)
{
    QJsonObject error;
    error.insert(QStringLiteral("code"), code);
    error.insert(QStringLiteral("message"), message);
    QJsonObject out;
    out.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    out.insert(QStringLiteral("id"), id);
    out.insert(QStringLiteral("error"), error);
    return out;
}

QJsonObject rpcResult(const QJsonValue &id, const QJsonObject &result)
{
    QJsonObject out;
    out.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    out.insert(QStringLiteral("id"), id);
    out.insert(QStringLiteral("result"), result);
    return out;
}

QJsonObject schemaObject(QJsonObject properties, QStringList required)
{
    QJsonObject schema;
    schema.insert(QStringLiteral("type"), QStringLiteral("object"));
    schema.insert(QStringLiteral("properties"), properties);
    if (!required.isEmpty()) {
        QJsonArray req;
        for (const QString &r : required)
            req.append(r);
        schema.insert(QStringLiteral("required"), req);
    }
    return schema;
}

QJsonObject prop(const QString &type, const QString &description)
{
    QJsonObject p;
    p.insert(QStringLiteral("type"), type);
    p.insert(QStringLiteral("description"), description);
    return p;
}

QJsonObject intProp(const QString &description, double minimum, double maximum, double fallback)
{
    QJsonObject p = prop(QStringLiteral("integer"), description);
    p.insert(QStringLiteral("minimum"), minimum);
    p.insert(QStringLiteral("maximum"), maximum);
    p.insert(QStringLiteral("default"), fallback);
    return p;
}

QJsonObject toolDef(const QString &name, const QString &description, const QJsonObject &schema)
{
    QJsonObject tool;
    tool.insert(QStringLiteral("name"), name);
    tool.insert(QStringLiteral("description"), description);
    tool.insert(QStringLiteral("inputSchema"), schema);
    return tool;
}

int enumFromValue(const QJsonValue &value, const QMap<QString, int> &names, int fallback)
{
    if (value.isDouble())
        return static_cast<int>(value.toDouble());
    if (value.isString()) {
        const QString key = value.toString().trimmed().toLower();
        const auto it = names.constFind(key);
        if (it != names.constEnd())
            return it.value();
    }
    return fallback;
}

QByteArray applyEnding(QByteArray payload, const QJsonValue &endingValue)
{
    QString ending = endingValue.toString().trimmed().toLower();
    if (ending.isEmpty() && endingValue.isDouble()) {
        switch (static_cast<int>(endingValue.toDouble())) {
        case 1: ending = QStringLiteral("lf"); break;
        case 2: ending = QStringLiteral("cr"); break;
        case 3: ending = QStringLiteral("crlf"); break;
        default: ending = QStringLiteral("none"); break;
        }
    }
    if (ending == QStringLiteral("lf"))
        payload += '\n';
    else if (ending == QStringLiteral("cr"))
        payload += '\r';
    else if (ending == QStringLiteral("crlf"))
        payload += "\r\n";
    return payload;
}

QJsonObject entryToJson(const TrafficEntry &e)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("timestamp"), formatDateTime(e.timestamp));
    obj.insert(QStringLiteral("direction"), e.isRx() ? QStringLiteral("rx") : QStringLiteral("tx"));
    obj.insert(QStringLiteral("source"), e.source);
    obj.insert(QStringLiteral("size"), e.payload.size());
    obj.insert(QStringLiteral("hex"), HexCodec::toSpacedHex(e.payload));
    obj.insert(QStringLiteral("text"), QString::fromLatin1(e.payload));
    return obj;
}

bool entryMatches(const TrafficEntry &e, const QString &pattern, bool useRegex, bool caseSensitive,
                  const QRegularExpression &re)
{
    const QString text = QString::fromLatin1(e.payload);
    const QString hex = HexCodec::toSpacedHex(e.payload);
    if (useRegex)
        return text.contains(re) || hex.contains(re);
    if (caseSensitive)
        return text.contains(pattern) || hex.contains(pattern);
    const QString needle = pattern.toLower();
    return text.toLower().contains(needle) || hex.toLower().contains(needle);
}

QRegularExpression makePatternRegex(const QString &pattern, bool caseSensitive)
{
    return QRegularExpression(pattern, caseSensitive ? QRegularExpression::NoPatternOption
                                                     : QRegularExpression::CaseInsensitiveOption);
}

} // namespace mcp_detail
} // namespace ioview

