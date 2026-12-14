// SPDX-License-Identifier: MPL-2.0
// IOViewPro — entry point. Minimal: bootstrap, restore theme, show MainWindow.
#include "app/Application.h"
#include "app/HeadlessRunner.h"
#include "core/McpServer.h"
#include "core/Session.h"
#include "ui/MainWindow.h"

#include <QCommandLineParser>
#include <QCoreApplication>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <cstdio>
#endif

namespace {
#ifdef Q_OS_WIN
/// GUI-subsystem executables start without a console. Attach to the one that
/// launched us so help/version/parse errors are visible from cmd/PowerShell.
void attachParentConsole()
{
    if (GetConsoleWindow())
        return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS))
        return;
    FILE *f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
}
#else
void attachParentConsole() {}
#endif

/// Write CLI text without trusting the CRT stream: a GUI-subsystem process
/// often has an uninitialised stdio, while the inherited Win32 handle (a
/// console after AttachConsole, or a redirected file/pipe) is valid.
void writeCliText(const QString &text, bool toError = false)
{
    const QByteArray bytes = text.toUtf8();
#ifdef Q_OS_WIN
    const HANDLE h = GetStdHandle(toError ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    if (h != INVALID_HANDLE_VALUE && h != nullptr) {
        DWORD written = 0;
        if (WriteFile(h, bytes.constData(), static_cast<DWORD>(bytes.size()), &written, nullptr)
            && written == static_cast<DWORD>(bytes.size()))
            return;
    }
#endif
    FILE *f = toError ? stderr : stdout;
    fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), f);
    fflush(f);
}
} // namespace

int main(int argc, char *argv[])
{
    // Headless MCP stdio mode: no window, JSON-RPC lines on stdin/stdout.
    // Detected before QApplication exists so it also works without a display.
    // AttachConsole is skipped here: it would replace the inherited
    // stdin/stdout pipe handles the MCP client gave us.
    bool stdioMode = false;
    bool headlessMode = false;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--mcp-stdio"))
            stdioMode = true;
        if (arg.startsWith(QStringLiteral("--capture-out")) || arg.startsWith(QStringLiteral("--send-hex"))
            || arg.startsWith(QStringLiteral("--send-text")) || arg.startsWith(QStringLiteral("--lua")))
            headlessMode = true;
    }
    if (headlessMode)
        return ioview::runHeadless(argc, argv);
    if (stdioMode) {
        QCoreApplication core(argc, argv);
        core.setOrganizationName(QStringLiteral("IOViewPro"));
        core.setApplicationName(QStringLiteral("IOViewPro"));
        core.setApplicationVersion(QStringLiteral(IOVIEW_VERSION));
        ioview::Session session;
        ioview::McpServer server(&session);
        QObject::connect(&server, &ioview::McpServer::stdioClosed, &core, &QCoreApplication::quit);
        server.startStdio();
        return core.exec();
    }

    attachParentConsole();

    // icons.qrc is compiled into the static ioview_ui library; this reference
    // keeps the linker from discarding the resource object.
    Q_INIT_RESOURCE(icons);
    ioview::Application app(argc, argv);
    ioview::Application::applyTheme(); // follow the OS color scheme

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Multi-transport terminal and device-control platform (serial/USB/TCP/UDP)"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption portOpt(
        {QStringLiteral("p"), QStringLiteral("port")},
        QStringLiteral("Serial port to preselect, e.g. COM26 or /dev/ttyUSB0."),
        QStringLiteral("port"));
    const QCommandLineOption baudOpt(
        {QStringLiteral("b"), QStringLiteral("baud")},
        QStringLiteral("Baud rate used with --port (default 115200)."),
        QStringLiteral("baud"), QStringLiteral("115200"));
    const QCommandLineOption connectOpt(
        {QStringLiteral("c"), QStringLiteral("connect")},
        QStringLiteral("Connect immediately using --port."));
    const QCommandLineOption logOpt(
        {QStringLiteral("l"), QStringLiteral("log")},
        QStringLiteral("Start TSV session logging to this file."),
        QStringLiteral("file"));
    const QCommandLineOption mcpOpt(
        {QStringLiteral("mcp")},
        QStringLiteral("Start the localhost MCP server for LLM clients."));
    const QCommandLineOption mcpPortOpt(
        {QStringLiteral("mcp-port")},
        QStringLiteral("MCP server port on 127.0.0.1 (implies --mcp)."),
        QStringLiteral("port"));
    const QCommandLineOption mcpStdioOpt(
        {QStringLiteral("mcp-stdio")},
        QStringLiteral("Run headless: serve MCP JSON-RPC lines on stdin/stdout (no window)."));
    parser.addOptions({portOpt, baudOpt, connectOpt, logOpt, mcpOpt, mcpPortOpt, mcpStdioOpt});
    // Handle help/version/errors as plain text. QCommandLineParser::process()
    // opens a modal message box when no console is attached, which hangs
    // scripted launches forever - and with stdout redirected the text is
    // perfectly visible anyway.
    if (!parser.parse(app.arguments())) {
        writeCliText(parser.errorText() + QChar(u'\n'), true);
        return 2;
    }
    if (parser.isSet(QStringLiteral("help")) || parser.isSet(QStringLiteral("h"))) {
        writeCliText(parser.helpText());
        return 0;
    }
    if (parser.isSet(QStringLiteral("version")) || parser.isSet(QStringLiteral("v"))) {
        writeCliText(QStringLiteral("IOViewPro %1\n").arg(app.applicationVersion()));
        return 0;
    }

    ioview::MainWindow window;
    window.applyStartupOptions(parser.value(portOpt), parser.value(baudOpt).toInt(),
                               parser.isSet(connectOpt), parser.value(logOpt),
                               parser.isSet(mcpOpt) || parser.isSet(mcpPortOpt),
                               parser.value(mcpPortOpt).toInt());
    window.show();
    return app.exec();
}
