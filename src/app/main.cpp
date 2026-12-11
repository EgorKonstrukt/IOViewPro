// SPDX-License-Identifier: MPL-2.0
// IOViewPro — entry point. Minimal: bootstrap, restore theme, show MainWindow.
#include "app/Application.h"
#include "ui/MainWindow.h"

#include <QCommandLineParser>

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
    attachParentConsole();
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Qt 6 enables HiDPI scaling by default; Qt 5 (Windows 7 legacy build)
    // needs it requested before QApplication is constructed.
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    // icons.qrc is compiled into the static ioview_ui library; this reference
    // keeps the linker from discarding the resource object.
    Q_INIT_RESOURCE(icons);
    ioview::Application app(argc, argv);
    ioview::Application::applyTheme(true); // dark-first: engineers live at night

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Professional low-level USB / COM / TCP / UDP debugger"));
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
    parser.addOptions({portOpt, baudOpt, connectOpt, logOpt, mcpOpt, mcpPortOpt});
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
