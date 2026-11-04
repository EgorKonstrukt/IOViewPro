// SPDX-License-Identifier: MIT
// IOViewPro — entry point. Minimal: bootstrap, restore theme, show MainWindow.
#include "app/Application.h"
#include "ui/MainWindow.h"

int main(int argc, char *argv[])
{
    ioview::Application app(argc, argv);
    ioview::Application::applyTheme(true); // dark-first: engineers live at night
    ioview::MainWindow window;
    window.show();
    return app.exec();
}
