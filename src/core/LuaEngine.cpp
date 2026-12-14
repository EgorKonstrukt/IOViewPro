// SPDX-License-Identifier: MPL-2.0
// IOViewPro — embedded Lua engine implementation.
#include "core/LuaEngine.h"

#include "core/Session.h"
#include "core/TrafficEntry.h"
#include "utils/HexCodec.h"

#include <QTimer>

extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

namespace ioview {

namespace {

// -- ioview.* bindings -------------------------------------------------------
int luaSend(lua_State *L)
{
    auto *engine = static_cast<LuaEngine *>(lua_touserdata(L, lua_upvalueindex(1)));
    size_t len = 0;
    const char *data = lua_tolstring(L, 1, &len);
    if (!data)
        return luaL_error(L, "ioview.send expects a string");
    const bool ok = engine->session()->send(QByteArray(data, static_cast<int>(len)));
    lua_pushboolean(L, ok);
    return 1;
}

int luaSendText(lua_State *L)
{
    auto *engine = static_cast<LuaEngine *>(lua_touserdata(L, lua_upvalueindex(1)));
    size_t len = 0;
    const char *data = lua_tolstring(L, 1, &len);
    if (!data)
        return luaL_error(L, "ioview.sendText expects a string");
    const bool ok = engine->session()->send(QByteArray(data, static_cast<int>(len)));
    lua_pushboolean(L, ok);
    return 1;
}

int luaSendHex(lua_State *L)
{
    auto *engine = static_cast<LuaEngine *>(lua_touserdata(L, lua_upvalueindex(1)));
    const char *data = luaL_checkstring(L, 1);
    const HexParseResult parsed = HexCodec::parse(QString::fromLatin1(data));
    if (!parsed.ok)
        return luaL_error(L, "ioview.sendHex: %s", qPrintable(parsed.error));
    const bool ok = engine->session()->send(parsed.bytes);
    lua_pushboolean(L, ok);
    return 1;
}

int luaIsOpen(lua_State *L)
{
    auto *engine = static_cast<LuaEngine *>(lua_touserdata(L, lua_upvalueindex(1)));
    lua_pushboolean(L, engine->session()->isOpen());
    return 1;
}

int luaAfter(lua_State *L)
{
    auto *engine = static_cast<LuaEngine *>(lua_touserdata(L, lua_upvalueindex(1)));
    const int ms = static_cast<int>(luaL_checkinteger(L, 1));
    luaL_checktype(L, 2, LUA_TFUNCTION);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    auto *timer = new QTimer(engine);
    timer->setSingleShot(true);
    timer->setInterval(qMax(0, ms));
    QObject::connect(timer, &QTimer::timeout, engine, [engine, timer, ref] {
        lua_State *state = engine->state();
        if (state) {
            lua_rawgeti(state, LUA_REGISTRYINDEX, ref);
            engine->callProtected(0, 0);
            luaL_unref(state, LUA_REGISTRYINDEX, ref);
        }
        timer->deleteLater();
    });
    timer->start();
    return 0;
}

int luaStop(lua_State *L)
{
    auto *engine = static_cast<LuaEngine *>(lua_touserdata(L, lua_upvalueindex(1)));
    QTimer::singleShot(0, engine, [engine] { engine->stop(); });
    return 0;
}

int luaPrintOverride(lua_State *L)
{
    auto *engine = static_cast<LuaEngine *>(lua_touserdata(L, lua_upvalueindex(1)));
    QStringList parts;
    const int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i) {
        size_t len = 0;
        const char *s = luaL_tolstring(L, i, &len); // formats any Lua value
        parts.append(QString::fromUtf8(s, static_cast<int>(len)));
        lua_pop(L, 1);                               // pop the formatted string
    }
    engine->appendOutput(parts.join(QChar(u'\t')));
    return 0;
}

void registerFunction(lua_State *L, LuaEngine *engine, const char *name, lua_CFunction fn)
{
    lua_pushlightuserdata(L, engine);
    lua_pushcclosure(L, fn, 1);
    lua_setfield(L, -2, name);
}

} // namespace

LuaEngine::LuaEngine(Session *session, QObject *parent)
    : QObject(parent)
    , m_session(session)
{
    if (m_session)
        connect(m_session, &Session::entriesReady, this, &LuaEngine::onEntries);
}

LuaEngine::~LuaEngine()
{
    closeState();
}

void LuaEngine::ensureState(Mode mode)
{
    if (m_lua)
        return;
    m_lua = luaL_newstate();
    if (!m_lua)
        return;
    if (mode == Mode::FullAccess) {
        luaL_openlibs(m_lua);
    } else {
        luaL_requiref(m_lua, "_G", luaopen_base, 1);
        lua_pop(m_lua, 1);
        luaL_requiref(m_lua, "string", luaopen_string, 1);
        lua_pop(m_lua, 1);
        luaL_requiref(m_lua, "math", luaopen_math, 1);
        lua_pop(m_lua, 1);
        luaL_requiref(m_lua, "table", luaopen_table, 1);
        lua_pop(m_lua, 1);
        luaL_requiref(m_lua, "utf8", luaopen_utf8, 1);
        lua_pop(m_lua, 1);
        // The base library exports file-loading helpers; sandboxed scripts
        // must not reach the filesystem through them.
        lua_pushnil(m_lua);
        lua_setglobal(m_lua, "dofile");
        lua_pushnil(m_lua);
        lua_setglobal(m_lua, "loadfile");
    }
    lua_newtable(m_lua);
    registerFunction(m_lua, this, "send", &luaSend);
    registerFunction(m_lua, this, "sendText", &luaSendText);
    registerFunction(m_lua, this, "sendHex", &luaSendHex);
    registerFunction(m_lua, this, "isOpen", &luaIsOpen);
    registerFunction(m_lua, this, "after", &luaAfter);
    registerFunction(m_lua, this, "stop", &luaStop);
    lua_pushstring(m_lua, LUA_VERSION_RELEASE);
    lua_setfield(m_lua, -2, "luaVersion");
    lua_setglobal(m_lua, "ioview");

    // Route print() into output() instead of stdout.
    lua_pushlightuserdata(m_lua, this);
    lua_pushcclosure(m_lua, &luaPrintOverride, 1);
    lua_setglobal(m_lua, "print");
}

void LuaEngine::closeState()
{
    if (!m_lua)
        return;
    for (QTimer *timer : findChildren<QTimer *>())
        delete timer;
    lua_close(m_lua);
    m_lua = nullptr;
}

void LuaEngine::stop()
{
    closeState();
}

bool LuaEngine::hasPendingWork() const
{
    if (!m_lua)
        return false;
    if (!findChildren<QTimer *>().isEmpty())
        return true;
    lua_getglobal(m_lua, "ioview");
    lua_getfield(m_lua, -1, "onRx");
    const bool fn = lua_isfunction(m_lua, -1);
    lua_pop(m_lua, 2);
    return fn;
}

QString LuaEngine::takeError()
{
    const char *msg = m_lua ? lua_tostring(m_lua, -1) : nullptr;
    QString error = msg ? QString::fromUtf8(msg) : QStringLiteral("Lua error");
    if (m_lua)
        lua_pop(m_lua, 1);
    return error;
}

bool LuaEngine::callProtected(int nargs, int nresults)
{
    const int status = lua_pcall(m_lua, nargs, nresults, 0);
    if (status != LUA_OK) {
        m_lastError = takeError();
        emit scriptError(m_lastError);
        return false;
    }
    return true;
}

bool LuaEngine::execute(const QString &script, Mode mode, QString *error)
{
    ensureState(mode);
    if (!m_lua) {
        if (error)
            *error = QStringLiteral("Lua state creation failed.");
        return false;
    }
    if (luaL_loadstring(m_lua, script.toUtf8().constData()) != LUA_OK) {
        if (error)
            *error = takeError();
        return false;
    }
    if (!callProtected(0, 0)) {
        if (error)
            *error = m_lastError;
        return false;
    }
    return true;
}

bool LuaEngine::executeFile(const QString &path, Mode mode, QString *error)
{
    ensureState(mode);
    if (!m_lua) {
        if (error)
            *error = QStringLiteral("Lua state creation failed.");
        return false;
    }
    if (luaL_dofile(m_lua, path.toUtf8().constData()) != LUA_OK) {
        if (error)
            *error = takeError();
        return false;
    }
    return true;
}

void LuaEngine::onEntries(const QVector<TrafficEntry> &entries)
{
    if (!m_lua)
        return;
    lua_getglobal(m_lua, "ioview");
    lua_getfield(m_lua, -1, "onRx");
    const bool isFn = lua_isfunction(m_lua, -1);
    lua_pop(m_lua, 1); // pop onRx (re-pushed per entry below) — keep table for now
    if (!isFn) {
        lua_pop(m_lua, 1); // pop ioview table
        return;
    }
    for (const TrafficEntry &e : entries) {
        lua_getfield(m_lua, -1, "onRx");
        lua_pushlstring(m_lua, e.payload.constData(), static_cast<size_t>(e.payload.size()));
        lua_pushstring(m_lua, e.isRx() ? "rx" : "tx");
        if (!callProtected(2, 0))
            break;
    }
    lua_pop(m_lua, 1); // ioview table
}

} // namespace ioview
