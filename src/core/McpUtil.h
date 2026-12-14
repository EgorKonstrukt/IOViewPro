// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP internal JSON-RPC/schema helpers shared by McpServer TUs.
#pragma once

#include "core/TrafficEntry.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QRegularExpression>
#include <QStringList>

namespace ioview::mcp_detail {

inline constexpr const char *kDefaultProtocolVersion = "2025-03-26";
inline constexpr int kMaxRequestBytes = 16 * 1024 * 1024;

QJsonObject rpcError(const QJsonValue &id, int code, const QString &message);
QJsonObject rpcResult(const QJsonValue &id, const QJsonObject &result);
QJsonObject schemaObject(QJsonObject properties, QStringList required = {});
QJsonObject prop(const QString &type, const QString &description);
QJsonObject intProp(const QString &description, double minimum, double maximum, double fallback);
QJsonObject toolDef(const QString &name, const QString &description, const QJsonObject &schema);
int enumFromValue(const QJsonValue &value, const QMap<QString, int> &names, int fallback);
QByteArray applyEnding(QByteArray payload, const QJsonValue &endingValue);
QJsonObject entryToJson(const TrafficEntry &e);
bool entryMatches(const TrafficEntry &e, const QString &pattern, bool useRegex, bool caseSensitive,
                  const QRegularExpression &re);
QRegularExpression makePatternRegex(const QString &pattern, bool caseSensitive);

} // namespace ioview::mcp_detail
