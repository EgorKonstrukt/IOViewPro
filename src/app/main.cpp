// SPDX-License-Identifier: MIT
// IOViewPro — entry point. Minimal: bootstrap, restore theme, show MainWindow.
#include "app/Application.h"
#include "ui/MainWindow.h"

#include <QCommandLineParser>

int main(int argc, char *argv[])
{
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
    parser.addOptions({portOpt, baudOpt, connectOpt, logOpt});
    parser.process(app);

    ioview::MainWindow window;
    window.applyStartupOptions(parser.value(portOpt), parser.value(baudOpt).toInt(),
                               parser.isSet(connectOpt), parser.value(logOpt));
    window.show();
    return app.exec();
}
