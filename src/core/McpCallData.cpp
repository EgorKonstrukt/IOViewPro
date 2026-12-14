// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP tool handlers: data exchange/capture.
#include "core/McpServer.h"

#include "core/CaptureAnalysis.h"
#include "core/CaptureFile.h"
#include "core/LuaEngine.h"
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

    if (name == QStringLiteral("save_capture_binary")) {
    *handled = true;
        const QString path = args.value(QStringLiteral("path")).toString().trimmed();
        if (path.isEmpty())
            return fail(QStringLiteral("save_capture_binary requires a file path."));
        QString saveError;
        if (!m_session->saveCaptureBinary(path, &saveError))
            return fail(saveError.isEmpty() ? QStringLiteral("Cannot write capture file.") : saveError);
        QJsonObject out;
        out.insert(QStringLiteral("saved"), true);
        out.insert(QStringLiteral("path"), path);
        out.insert(QStringLiteral("entries"), m_session->bufferedEntries());
        return out;
    }

    if (name == QStringLiteral("replay_capture")) {
    *handled = true;
        const QString path = args.value(QStringLiteral("path")).toString().trimmed();
        if (path.isEmpty())
            return fail(QStringLiteral("replay_capture requires a file path."));
        const int intervalMs = qBound(0, static_cast<int>(args.value(QStringLiteral("intervalMs")).toDouble(0)), 60000);
        QVector<TrafficEntry> entries;
        QString readError;
        if (!readCaptureFile(path, &entries, &readError))
            return fail(readError);
        if (!m_session->replayEntries(entries, intervalMs))
            return fail(QStringLiteral("Replay failed: not connected or empty capture."));
        QJsonObject out;
        out.insert(QStringLiteral("replaying"), m_session->isReplaying());
        out.insert(QStringLiteral("entries"), entries.size());
        out.insert(QStringLiteral("intervalMs"), intervalMs);
        return out;
    }

    if (name == QStringLiteral("diff_captures")) {
    *handled = true;
        const QString pathA = args.value(QStringLiteral("pathA")).toString().trimmed();
        const QString pathB = args.value(QStringLiteral("pathB")).toString().trimmed();
        if (pathA.isEmpty() || pathB.isEmpty())
            return fail(QStringLiteral("diff_captures requires pathA and pathB."));
        QVector<TrafficEntry> a, b;
        QString error;
        if (!readCaptureFile(pathA, &a, &error))
            return fail(error);
        if (!readCaptureFile(pathB, &b, &error))
            return fail(error);
        const CaptureDiff d = diffCaptures(a, b);
        QJsonObject out;
        out.insert(QStringLiteral("equal"), d.equal);
        out.insert(QStringLiteral("commonPrefix"), d.commonPrefix);
        out.insert(QStringLiteral("firstMismatch"), d.firstMismatch);
        out.insert(QStringLiteral("firstDifferingByte"), d.firstDifferingByte);
        out.insert(QStringLiteral("entriesOnlyInA"), d.entriesOnlyInA);
        out.insert(QStringLiteral("entriesOnlyInB"), d.entriesOnlyInB);
        return out;
    }

    if (name == QStringLiteral("set_capture_triggers")) {
    *handled = true;
        const QJsonArray arr = args.value(QStringLiteral("rules")).toArray();
        QVector<CaptureTriggerRule> rules;
        for (const QJsonValue &v : arr) {
            const QJsonObject o = v.toObject();
            CaptureTriggerRule rule;
            rule.pattern = o.value(QStringLiteral("pattern")).toString();
            if (rule.pattern.isEmpty())
                return fail(QStringLiteral("Each capture trigger requires a non-empty pattern."));
            rule.useRegex = o.value(QStringLiteral("regex")).toBool(false);
            rule.caseSensitive = o.value(QStringLiteral("caseSensitive")).toBool(false);
            rule.preEntries = qBound(0, o.value(QStringLiteral("pre")).toInt(10), 10000);
            rule.postEntries = qBound(0, o.value(QStringLiteral("post")).toInt(10), 10000);
            rule.outputPath = o.value(QStringLiteral("path")).toString().trimmed();
            if (rule.outputPath.isEmpty())
                return fail(QStringLiteral("Each capture trigger requires an output path."));
            rule.direction = o.value(QStringLiteral("direction")).toString().compare(QStringLiteral("tx"), Qt::CaseInsensitive) == 0
                ? Direction::Tx
                : Direction::Rx;
            rules.append(rule);
        }
        m_session->setCaptureTriggers(rules);
        QJsonObject out;
        out.insert(QStringLiteral("rules"), rules.size());
        return out;
    }

    if (name == QStringLiteral("run_lua")) {
    *handled = true;
        const QString script = args.value(QStringLiteral("script")).toString();
        const QString path = args.value(QStringLiteral("path")).toString().trimmed();
        if (script.isEmpty() == path.isEmpty())
            return fail(QStringLiteral("run_lua requires exactly one of script or path."));
        const bool full = args.value(QStringLiteral("fullAccess")).toBool(false);
        LuaEngine *engine = luaEngine();
        engine->clearOutput();
        const LuaEngine::Mode mode = full ? LuaEngine::Mode::FullAccess : LuaEngine::Mode::Sandbox;
        QString error;
        const bool ok = path.isEmpty() ? engine->execute(script, mode, &error)
                                     : engine->executeFile(path, mode, &error);
        QJsonObject out;
        out.insert(QStringLiteral("ok"), ok);
        QJsonArray lines;
        for (const QString &line : engine->output())
            lines.append(line);
        out.insert(QStringLiteral("output"), lines);
        if (!ok) {
            // toolErrorResult carries only the error text: fold the captured
            // output into it so script diagnostics are not lost.
            QString message = error;
            if (!engine->output().isEmpty())
                message += QStringLiteral("\n--- output ---\n") + engine->output().join(QChar(u'\n'));
            return fail(message);
        }
        return out;
    }

    if (name == QStringLiteral("stop_lua")) {
    *handled = true;
        const bool wasRunning = m_lua && m_lua->isRunning();
        if (m_lua)
            m_lua->stop();
        QJsonObject out;
        out.insert(QStringLiteral("stopped"), wasRunning);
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


void McpServer::appendCaptureTools(QJsonArray &tools) const
{
    {
        QJsonObject props;
        props.insert(QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("Destination .iovcap path")));
        tools.append(toolDef(QStringLiteral("save_capture_binary"),
                             QStringLiteral("Write the retained capture buffer to a binary .iovcap file (lossless)."),
                             schemaObject(props, {QStringLiteral("path")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral(".iovcap file to replay")));
        props.insert(QStringLiteral("intervalMs"), intProp(QStringLiteral("Pacing between entries (0 = all at once)"), 0, 60000, 0));
        tools.append(toolDef(QStringLiteral("replay_capture"),
                             QStringLiteral("Send a binary capture's payloads back to the connected device, paced by intervalMs."),
                             schemaObject(props, {QStringLiteral("path")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("pathA"), prop(QStringLiteral("string"), QStringLiteral("First .iovcap file")));
        props.insert(QStringLiteral("pathB"), prop(QStringLiteral("string"), QStringLiteral("Second .iovcap file")));
        tools.append(toolDef(QStringLiteral("diff_captures"),
                             QStringLiteral("Compare two .iovcap files entry by entry (direction + payload)."),
                             schemaObject(props, {QStringLiteral("pathA"), QStringLiteral("pathB")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("rules"), prop(QStringLiteral("array"),
                                                   QStringLiteral("Array of {pattern, regex, caseSensitive, pre, post, path, direction} objects; empty clears.")));
        tools.append(toolDef(QStringLiteral("set_capture_triggers"),
                             QStringLiteral("Install capture triggers: on pattern match, a window of traffic is saved to a binary capture file."),
                             schemaObject(props, {QStringLiteral("rules")})));
    }
}


LuaEngine *McpServer::luaEngine() const
{
    if (!m_lua)
        m_lua = new LuaEngine(m_session, const_cast<McpServer *>(this));
    return m_lua;
}


void McpServer::appendAutomationTools(QJsonArray &tools) const
{
    {
        QJsonObject props;
        props.insert(QStringLiteral("script"), prop(QStringLiteral("string"), QStringLiteral("Inline Lua script (mutually exclusive with path)")));
        props.insert(QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("Lua script file path")));
        props.insert(QStringLiteral("fullAccess"), prop(QStringLiteral("boolean"), QStringLiteral("Open io/os/package libraries (trusted scripts only)")));
        tools.append(toolDef(QStringLiteral("run_lua"),
                             QStringLiteral("Execute a Lua automation script against the session (ioview.send/sendText/sendHex, ioview.onRx, ioview.after). Sandboxed unless fullAccess."),
                             schemaObject(props, {})));
    }
    tools.append(toolDef(QStringLiteral("stop_lua"),
                         QStringLiteral("Stop the Lua engine and drop its timers/callbacks."),
                         schemaObject({})));
}

} // namespace ioview

