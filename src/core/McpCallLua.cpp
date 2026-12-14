// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP tool handlers: Lua automation (run_lua/stop_lua).
#include "core/McpServer.h"

#include "core/LuaEngine.h"
#include "core/McpUtil.h"
#include "core/Session.h"

#include <QJsonArray>

namespace ioview {
using namespace mcp_detail;

LuaEngine *McpServer::luaEngine() const
{
    if (!m_lua)
        m_lua = new LuaEngine(m_session, const_cast<McpServer *>(this));
    return m_lua;
}

QJsonObject McpServer::callLuaTool(const QString &name, const QJsonObject &args, bool *handled, bool *ok,
                                   QString *error) const
{
    *handled = false;
    auto fail = [ok, error](const QString &message) {
        *ok = false;
        *error = message;
        return QJsonObject{};
    };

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
        QString scriptError;
        const bool ran = path.isEmpty() ? engine->execute(script, mode, &scriptError)
                                        : engine->executeFile(path, mode, &scriptError);
        if (!ran) {
            // toolErrorResult carries only the error text: fold captured
            // output into it so script diagnostics are not lost.
            QString message = scriptError;
            if (!engine->output().isEmpty())
                message += QStringLiteral("\n--- output ---\n") + engine->output().join(QChar(u'\n'));
            return fail(message);
        }
        QJsonObject out;
        out.insert(QStringLiteral("ok"), true);
        QJsonArray lines;
        for (const QString &line : engine->output())
            lines.append(line);
        out.insert(QStringLiteral("output"), lines);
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

    return QJsonObject{};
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
