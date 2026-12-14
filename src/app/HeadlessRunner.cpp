// SPDX-License-Identifier: MPL-2.0
// IOViewPro — headless CLI implementation (no widgets, QCoreApplication only).
#include "app/HeadlessRunner.h"

#include "core/CaptureFile.h"
#include "core/LuaEngine.h"
#include "io/PortFactory.h"
#include "core/Session.h"
#include "utils/HexCodec.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTimer>

#include <cstdio>

namespace ioview {

namespace {
void out(const QString &text)
{
    const QByteArray bytes = text.toUtf8();
    fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stdout);
    fflush(stdout);
}
void err(const QString &text)
{
    const QByteArray bytes = text.toUtf8();
    fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stderr);
    fflush(stderr);
}
} // namespace

int runHeadless(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("IOViewPro"));
    app.setApplicationName(QStringLiteral("IOViewPro"));
    app.setApplicationVersion(QStringLiteral(IOVIEW_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("IOViewPro headless modes"));
    const QCommandLineOption portOpt({QStringLiteral("p"), QStringLiteral("port")},
                                     QStringLiteral("Serial port, e.g. COM26 or /dev/ttyUSB0."), QStringLiteral("port"));
    const QCommandLineOption baudOpt({QStringLiteral("b"), QStringLiteral("baud")},
                                     QStringLiteral("Baud rate (default 115200)."), QStringLiteral("baud"),
                                     QStringLiteral("115200"));
    const QCommandLineOption captureOpt(QStringLiteral("capture-out"),
                                        QStringLiteral("Capture traffic to a binary .iovcap file, then exit."), QStringLiteral("file"));
    const QCommandLineOption secondsOpt(QStringLiteral("seconds"),
                                        QStringLiteral("Run duration in seconds for --capture-out/--lua (default 10)."),
                                        QStringLiteral("n"), QStringLiteral("10"));
    const QCommandLineOption sendHexOpt(QStringLiteral("send-hex"),
                                        QStringLiteral("Connect, send hex bytes once, wait, exit."), QStringLiteral("hex"));
    const QCommandLineOption sendTextOpt(QStringLiteral("send-text"),
                                         QStringLiteral("Connect, send text once (LF appended), wait, exit."), QStringLiteral("text"));
    const QCommandLineOption waitMsOpt(QStringLiteral("wait-ms"),
                                       QStringLiteral("Settle time after --send-* in ms (default 1000)."),
                                       QStringLiteral("ms"), QStringLiteral("1000"));
    const QCommandLineOption luaOpt(QStringLiteral("lua"),
                                    QStringLiteral("Run a Lua script file against the session."), QStringLiteral("file"));
    const QCommandLineOption luaInlineOpt(QStringLiteral("lua-inline"),
                                          QStringLiteral("Run an inline Lua script."), QStringLiteral("code"));
    const QCommandLineOption luaFullOpt(QStringLiteral("lua-full"),
                                        QStringLiteral("Allow full Lua libraries (io/os/package) for --lua*"));
    parser.addOptions({portOpt, baudOpt, captureOpt, secondsOpt, sendHexOpt, sendTextOpt, waitMsOpt, luaOpt, luaInlineOpt, luaFullOpt});
    if (!parser.parse(app.arguments())) {
        err(parser.errorText() + QChar(u'\n'));
        return 2;
    }

    const bool captureMode = parser.isSet(captureOpt);
    const bool sendMode = parser.isSet(sendHexOpt) || parser.isSet(sendTextOpt);
    const bool luaMode = parser.isSet(luaOpt) || parser.isSet(luaInlineOpt);
    if ((int)captureMode + (int)sendMode + (int)luaMode != 1) {
        err(QStringLiteral("Choose exactly one headless mode: --capture-out, --send-hex/--send-text, or --lua/--lua-inline.\n"));
        return 2;
    }

    Session session;
    const QString portName = parser.value(portOpt);
    int exitCode = 1;
    auto connectSerial = [&](QString *error) -> bool {
        if (portName.isEmpty()) {
            if (error)
                *error = QStringLiteral("--port is required in headless modes.");
            return false;
        }
        SerialSettings s;
        s.portName = portName;
        s.baudRate = parser.value(baudOpt).toInt();
        session.setPort(PortFactory::createSerial(s));
        if (!session.connectPort() || !session.isOpen()) {
            if (error)
                *error = session.port() ? session.port()->extraStatus() : QStringLiteral("connect failed");
            return false;
        }
        return true;
    };

    if (captureMode) {
        QString error;
        if (!connectSerial(&error)) {
            err(QStringLiteral("Connect failed: %1\n").arg(error));
            return 1;
        }
        const int seconds = qMax(1, parser.value(secondsOpt).toInt());
        QTimer::singleShot(seconds * 1000, &app, [&] {
            QString saveError;
            const bool ok = session.saveCaptureBinary(parser.value(captureOpt), &saveError);
            out(ok ? QStringLiteral("Capture saved (%1 entries).\n").arg(session.bufferedEntries())
                   : QStringLiteral("Capture save failed: %1\n").arg(saveError));
            exitCode = ok ? 0 : 1;
            app.quit();
        });
        app.exec();
        return exitCode;
    }

    if (sendMode) {
        QString error;
        if (!connectSerial(&error)) {
            err(QStringLiteral("Connect failed: %1\n").arg(error));
            return 1;
        }
        QByteArray payload;
        if (parser.isSet(sendHexOpt)) {
            const HexParseResult parsed = HexCodec::parse(parser.value(sendHexOpt));
            if (!parsed.ok) {
                err(QStringLiteral("Invalid hex: %1\n").arg(parsed.error));
                return 1;
            }
            payload = parsed.bytes;
        } else {
            payload = parser.value(sendTextOpt).toUtf8();
            payload += '\n';
        }
        const bool sent = session.send(payload);
        const int waitMs = qMax(0, parser.value(waitMsOpt).toInt());
        QTimer::singleShot(waitMs, &app, [&] {
            exitCode = sent ? 0 : 1;
            app.quit();
        });
        app.exec();
        if (!sent)
            err(QStringLiteral("Send failed (not connected?).\n"));
        return exitCode;
    }

    // Lua mode: optional serial connection, then run the script. The event
    // loop stays alive while timers/RX callbacks are pending (or --seconds).
    if (!portName.isEmpty()) {
        QString error;
        if (!connectSerial(&error)) {
            err(QStringLiteral("Connect failed: %1\n").arg(error));
            return 1;
        }
    }
    LuaEngine engine(&session);
    QObject::connect(&engine, &LuaEngine::outputLine, [](const QString &line) { out(line + QChar(u'\n')); });
    const LuaEngine::Mode mode = parser.isSet(luaFullOpt) ? LuaEngine::Mode::FullAccess : LuaEngine::Mode::Sandbox;
    QString scriptError;
    const bool ok = parser.isSet(luaOpt) ? engine.executeFile(parser.value(luaOpt), mode, &scriptError)
                                         : engine.execute(parser.value(luaInlineOpt), mode, &scriptError);
    if (!ok) {
        err(QStringLiteral("Lua failed: %1\n").arg(scriptError));
        return 1;
    }
    const int seconds = parser.value(secondsOpt).toInt();
    QElapsedTimer elapsed;
    elapsed.start();
    auto watchdog = new QTimer(&app);
    watchdog->setInterval(100);
    QObject::connect(watchdog, &QTimer::timeout, [&] {
        const bool timedOut = seconds > 0 && elapsed.elapsed() >= seconds * 1000LL;
        if (timedOut || !engine.hasPendingWork()) {
            exitCode = 0;
            app.quit();
        }
    });
    watchdog->start();
    app.exec();
    return exitCode;
}

} // namespace ioview
