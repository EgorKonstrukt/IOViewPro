// SPDX-License-Identifier: MPL-2.0
// IOViewPro — LuaEngine tests (sandbox, bindings, timers, RX callbacks).
#include "core/LuaEngine.h"
#include "core/Session.h"

#include "FakePort.h"

#include <QSignalSpy>
#include <QTest>

using namespace ioview;

class TestLua : public QObject {
    Q_OBJECT
private slots:
    void sandboxBlocksFileAccess();
    void fullAccessAllowsIo();
    void sendBindingsReachPort();
    void rxCallbackFires();
    void afterTimerRuns();
    void scriptErrorReported();
};

void TestLua::sandboxBlocksFileAccess()
{
    Session session;
    LuaEngine engine(&session);
    QString error;
    // io is not opened in sandbox mode: indexing nil io must fail.
    QVERIFY(!engine.execute(QStringLiteral("local f = io.open('x','r') print(f)"), LuaEngine::Mode::Sandbox, &error));
    QVERIFY(!error.isEmpty());
}

void TestLua::fullAccessAllowsIo()
{
    Session session;
    LuaEngine engine(&session);
    QString error;
    QVERIFY(engine.execute(QStringLiteral("print(io ~= nil and os ~= nil)"), LuaEngine::Mode::FullAccess, &error));
    QCOMPARE(engine.output(), QStringList{QStringLiteral("true")});
}

void TestLua::sendBindingsReachPort()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    LuaEngine engine(&session);
    QString error;
    QVERIFY(engine.execute(QStringLiteral("ioview.sendText('PING') ioview.sendHex('01 02') print(tostring(ioview.isOpen()))"),
                           LuaEngine::Mode::Sandbox, &error));
    QCOMPARE(port->written, QByteArray("PING\x01\x02"));
    QCOMPARE(engine.output(), QStringList{QStringLiteral("true")});
}

void TestLua::rxCallbackFires()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    LuaEngine engine(&session);
    QString error;
    QVERIFY(engine.execute(QStringLiteral("ioview.onRx = function(data, dir) print(dir .. ':' .. data) end"),
                           LuaEngine::Mode::Sandbox, &error));
    port->feed(QByteArray("hello"));
    QCoreApplication::processEvents();
    // Session batches at 50 ms: give the batch timer a chance to fire.
    QElapsedTimer timer;
    timer.start();
    while (engine.output().isEmpty() && timer.elapsed() < 3000)
        QCoreApplication::processEvents();
    QVERIFY(engine.output().contains(QStringLiteral("rx:hello")));
}

void TestLua::afterTimerRuns()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    LuaEngine engine(&session);
    QString error;
    QVERIFY(engine.execute(QStringLiteral("ioview.after(10, function() ioview.sendText('LATE') end)"),
                           LuaEngine::Mode::Sandbox, &error));
    QElapsedTimer timer;
    timer.start();
    while (port->written.isEmpty() && timer.elapsed() < 3000)
        QCoreApplication::processEvents();
    QCOMPARE(port->written, QByteArray("LATE"));
    engine.stop();
    QVERIFY(!engine.isRunning());
}

void TestLua::scriptErrorReported()
{
    Session session;
    LuaEngine engine(&session);
    QSignalSpy spy(&engine, &LuaEngine::scriptError);
    QString error;
    QVERIFY(!engine.execute(QStringLiteral("error('boom')"), LuaEngine::Mode::Sandbox, &error));
    QVERIFY(error.contains(QStringLiteral("boom")));
    QCOMPARE(spy.count(), 1);
}

QTEST_MAIN(TestLua)
#include "tst_Lua.moc"
