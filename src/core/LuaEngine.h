// SPDX-License-Identifier: MPL-2.0
// IOViewPro — embedded Lua scripting engine for transport automation.
//
// Scripts drive the Session through the `ioview` table (send/sendText/
// sendHex/isOpen), react to traffic via `ioview.onRx(data, dir)` and defer
// work with `ioview.after(ms, fn)`. Sandbox mode loads only pure-computation
// libraries (base/string/math/table/utf8); FullAccess also opens io/os/
// package (explicit opt-in for trusted scripts).
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

struct lua_State;

namespace ioview {

class Session;
struct TrafficEntry;

class LuaEngine : public QObject {
    Q_OBJECT
public:
    enum class Mode { Sandbox, FullAccess };

    explicit LuaEngine(Session *session, QObject *parent = nullptr);
    ~LuaEngine() override;

    /// Run a script chunk. Timers/RX callbacks stay live after return.
    /// Output collected via print() is available through output().
    bool execute(const QString &script, Mode mode, QString *error = nullptr);
    bool executeFile(const QString &path, Mode mode, QString *error = nullptr);
    /// Close the Lua state and drop timers/callbacks.
    void stop();
    bool isRunning() const { return m_lua != nullptr; }
    /// True while timers are pending or an onRx callback is installed.
    bool hasPendingWork() const;
    const QStringList &output() const { return m_output; }
    void clearOutput() { m_output.clear(); }

    // Accessors used by the C bindings in LuaEngine.cpp.
    Session *session() const { return m_session; }
    lua_State *state() const { return m_lua; }
    bool callProtected(int nargs, int nresults);
    void appendOutput(const QString &line)
    {
        m_output.append(line);
        emit outputLine(line);
    }

signals:
    void scriptError(const QString &message);
    void outputLine(const QString &text);

private:
    void onEntries(const QVector<TrafficEntry> &entries);
    void ensureState(Mode mode);
    void closeState();
    QString takeError();

    Session *m_session = nullptr;
    lua_State *m_lua = nullptr;
    QStringList m_output;
    QString m_lastError;
};

} // namespace ioview
