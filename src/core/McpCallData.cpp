// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP tool handlers: data exchange/capture.
#include "core/McpServer.h"

#include "core/McpUtil.h"
#include "core/Session.h"
#include "utils/HexCodec.h"

#include <QJsonArray>

namespace ioview {
using namespace mcp_detail;

QJsonObject McpServer::callDataTool(const QString &name, const QJsonObject &args, bool *handled, bool *ok,
                                      QString *error) const
{
    *handled = false;
    auto fail = [ok, error](const QString &message) {
        *ok = false;
        *error = message;
        return QJsonObject{};
    };


    if (name == QStringLiteral("send_text")) {
    *handled = true;
        if (!args.contains(QStringLiteral("text")))
            return fail(QStringLiteral("send_text requires text."));
        const QString text = args.value(QStringLiteral("text")).toString();
        const bool escapes = args.value(QStringLiteral("escapes")).toBool(true);
        QByteArray payload = escapes ? HexCodec::fromEscapedAscii(text) : text.toUtf8();
        payload = applyEnding(payload, args.value(QStringLiteral("ending")));
        if (payload.isEmpty())
            return fail(QStringLiteral("send_text produced no bytes."));
        if (!m_session->send(payload))
            return fail(QStringLiteral("Send failed: not connected or write error."));
        QJsonObject out;
        out.insert(QStringLiteral("sentBytes"), payload.size());
        return out;
    }

    if (name == QStringLiteral("send_hex")) {
    *handled = true;
        const QString hex = args.value(QStringLiteral("hex")).toString();
        if (hex.trimmed().isEmpty())
            return fail(QStringLiteral("send_hex requires hex text."));
        const HexParseResult parsed = HexCodec::parse(hex);
        if (!parsed.ok)
            return fail(parsed.error.isEmpty() ? QStringLiteral("Invalid hex input.") : parsed.error);
        const QByteArray payload = applyEnding(parsed.bytes, args.value(QStringLiteral("ending")));
        if (!m_session->send(payload))
            return fail(QStringLiteral("Send failed: not connected or write error."));
        QJsonObject out;
        out.insert(QStringLiteral("sentBytes"), payload.size());
        return out;
    }

    if (name == QStringLiteral("read_recent")) {
    *handled = true;
        const int limit = qBound(1, static_cast<int>(args.value(QStringLiteral("limit")).toDouble(100)), 1000);
        const qint64 appended = m_session->buffer().appendedCount();
        const TrafficBuffer::AbsoluteSnapshot snap =
            m_session->buffer().snapshotFrom(qMax<qint64>(0, appended - limit), limit);
        QJsonArray entries;
        for (const TrafficEntry &e : snap.entries)
            entries.append(entryToJson(e));
        QJsonObject out;
        out.insert(QStringLiteral("firstIndex"), snap.firstIndex);
        out.insert(QStringLiteral("count"), entries.size());
        out.insert(QStringLiteral("entries"), entries);
        return out;
    }

    if (name == QStringLiteral("search_capture")) {
    *handled = true;
        const QString pattern = args.value(QStringLiteral("pattern")).toString();
        if (pattern.trimmed().isEmpty())
            return fail(QStringLiteral("search_capture requires a non-empty pattern."));
        const bool useRegex = args.value(QStringLiteral("regex")).toBool(false);
        const bool caseSensitive = args.value(QStringLiteral("caseSensitive")).toBool(false);
        const int limit = qBound(1, static_cast<int>(args.value(QStringLiteral("limit")).toDouble(50)), 1000);
        if (useRegex && !makePatternRegex(pattern, caseSensitive).isValid())
            return fail(QStringLiteral("Invalid regex: %1").arg(makePatternRegex(pattern, caseSensitive).errorString()));
        return searchCaptureObject(pattern, useRegex, caseSensitive, limit);
    }

    if (name == QStringLiteral("clear_capture")) {
    *handled = true;
        m_session->clear();
        QJsonObject out;
        out.insert(QStringLiteral("cleared"), true);
        out.insert(QStringLiteral("bufferedEntries"), m_session->bufferedEntries());
        return out;
    }

    if (name == QStringLiteral("reset_stats")) {
    *handled = true;
        m_session->resetStats();
        QJsonObject out;
        out.insert(QStringLiteral("reset"), true);
        out.insert(QStringLiteral("stats"), statsObject());
        return out;
    }

    return QJsonObject{};
}

} // namespace ioview

