cmake_minimum_required(VERSION 3.21)

# ---------------------------------------------------------------------------
# IOViewPro — multi-transport terminal platform (Serial/COM, USB info,
# TCP/UDP). Qt 6 + modern C++17, native serial backend (no QtSerialPort
# dependency so the stock Qt 6.8 MSVC package is sufficient).
# ---------------------------------------------------------------------------
project(IOViewPro
    VERSION 2.0.0
    DESCRIPTION "Multi-transport terminal and device-control platform (serial/USB/TCP/UDP)"
    HOMEPAGE_URL "https://github.com/EgorKonstrukt/IOViewPro"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# Build options --------------------------------------------------------------
option(IOVIEW_ENABLE_TESTS "Build unit tests (Qt Test)" ON)
option(IOVIEW_ENABLE_LIBUSB "Enable raw USB bulk/interrupt backend (requires libusb-1.0)" OFF)
option(IOVIEW_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
# Supported platforms: Windows 10+ and current Linux, Qt 6 only.
set(IOVIEW_QT_VERSION "6")

if(MSVC)
    add_compile_options(/W4 /permissive- /Zc:__cplusplus)
    if(IOVIEW_WARNINGS_AS_ERRORS)
        add_compile_options(/WX)
    endif()
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
    if(IOVIEW_WARNINGS_AS_ERRORS)
        add_compile_options(-Werror)
    endif()
endif()

# Qt -------------------------------------------------------------------------
# Hint: pass -DCMAKE_PREFIX_PATH=C:/Qt/6.8.0/msvc2022_64 on Windows.
set(IOVIEW_QT Qt${IOVIEW_QT_VERSION})
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Widgets Network Svg Test)
qt_standard_project_setup()

# Library: ioview_core (non-UI logic + backends, testable without widgets) ----
set(CORE_SOURCES
    src/core/TrafficEntry.h
    src/core/TrafficBuffer.h
    src/core/TrafficBuffer.cpp
    src/core/PortSettings.h
    src/core/PortSettings.cpp
    src/core/CaptureFile.h
    src/core/CaptureFile.cpp
    src/core/CaptureTrigger.h
    src/core/CaptureTrigger.cpp
    src/core/CaptureAnalysis.h
    src/core/CaptureAnalysis.cpp
    src/core/Session.h
    src/core/Session.cpp
    src/core/SessionCapture.cpp
    src/core/SessionReplay.cpp
    src/core/SettingsStore.h
    src/core/SettingsStore.cpp
    src/core/SettingsStoreUsb.cpp
    src/core/FileLogger.h
    src/core/FileLogger.cpp
    src/core/LuaEngine.h
    src/core/LuaEngine.cpp
    src/core/EspTransport.h
    src/core/EspLoader.h
    src/core/EspLoader.cpp
    src/core/SpiFlash.h
    src/core/SpiFlash.cpp
    src/core/McpServer.h
    src/core/McpServer.cpp
    src/core/McpUtil.h
    src/core/McpUtil.cpp
    src/core/McpTransport.cpp
    src/core/McpTools.cpp
    src/core/McpCallConnection.cpp
    src/core/McpCallData.cpp
    src/core/McpCallLua.cpp
    src/core/McpCallSerialLine.cpp
    src/core/McpCallSession.cpp
    src/io/AbstractPort.h
    src/io/PortFactory.h
    src/io/PortFactory.cpp
    src/io/SerialPortBackend.h
    src/io/SerialPortBackend.cpp
    src/io/BytePipeTransport.h
    src/io/BytePipeTransport.cpp
    src/io/EspSerialTransport.h
    src/io/EspSerialTransport.cpp
    src/io/SerialEnumerator.h
    src/io/SerialEnumerator.cpp
    src/io/TcpClientBackend.h
    src/io/TcpClientBackend.cpp
    src/io/TcpServerBackend.h
    src/io/TcpServerBackend.cpp
    src/io/UdpBackend.h
    src/io/UdpBackend.cpp
    src/io/UsbInfoProvider.h
    src/io/UsbInfoProvider.cpp
    src/io/Sysfs.h
    src/utils/HexCodec.h
    src/utils/HexCodec.cpp
    src/utils/TextCodec.h
    src/utils/TextCodec.cpp
    src/utils/Crc.h
    src/utils/Crc.cpp
    src/utils/Timestamp.h
)

if(WIN32)
    list(APPEND CORE_SOURCES src/io/SerialPortBackendWin.cpp)
else()
    list(APPEND CORE_SOURCES
        src/io/SerialPortBackendPosix.cpp
        src/io/SerialBaud.h
        src/io/SerialBaud.cpp)
endif()

# Vendored Lua 5.5 (see third_party/lua/README.vendor.md) --------------------
file(GLOB IOVIEW_LUA_SOURCES third_party/lua/*.c)
add_library(ioview_lua STATIC ${IOVIEW_LUA_SOURCES})
target_include_directories(ioview_lua PUBLIC third_party/lua)
set_target_properties(ioview_lua PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)

add_library(ioview_core STATIC ${CORE_SOURCES})
target_include_directories(ioview_core PUBLIC src)
target_link_libraries(ioview_core PUBLIC ${IOVIEW_QT}::Core ${IOVIEW_QT}::Network ioview_lua)
target_compile_definitions(ioview_core PUBLIC IOVIEW_VERSION="${PROJECT_VERSION}")

if(WIN32)
    # SetupAPI for COM/USB enumeration.
    target_link_libraries(ioview_core PUBLIC setupapi)
endif()

if(IOVIEW_ENABLE_LIBUSB)
    # Raw USB backend (UsbRawBackend). Discovery: CMake CONFIG package first
    # (vcpkg), then pkg-config (Linux distros), else a clear error.
    find_package(libusb-1.0 CONFIG QUIET)
    if(TARGET libusb-1.0::libusb-1.0)
        target_link_libraries(ioview_core PUBLIC libusb-1.0::libusb-1.0)
    else()
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(LIBUSB libusb-1.0)
        endif()
        if(LIBUSB_FOUND)
            target_include_directories(ioview_core PUBLIC ${LIBUSB_INCLUDE_DIRS})
            target_link_libraries(ioview_core PUBLIC ${LIBUSB_LIBRARIES})
            target_link_directories(ioview_core PUBLIC ${LIBUSB_LIBRARY_DIRS})
        else()
            message(FATAL_ERROR
                "IOVIEW_ENABLE_LIBUSB=ON but libusb-1.0 was not found. Install the "
                "libusb development package (apt: libusb-1.0-0-dev; vcpkg: libusb) "
                "or disable the option.")
        endif()
    endif()
    target_sources(ioview_core PRIVATE src/io/UsbRawBackend.h src/io/UsbRawBackend.cpp src/io/UsbRawBackendControl.cpp)
    target_compile_definitions(ioview_core PUBLIC IOVIEW_HAVE_LIBUSB=1)
endif()

# Library: ioview_ui (widgets layer without the entry point, so it is testable)
set(UI_SOURCES
    assets/icons.qrc
    src/app/Application.h
    src/app/Application.cpp
    src/ui/IconLoader.h
    src/ui/IconLoader.cpp
    src/ui/Palette.h
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/MainWindowDocks.cpp
    src/ui/MainWindowMcp.cpp
    src/ui/MainWindowLogging.cpp
    src/ui/MainWindowActions.cpp
    src/ui/ConnectionPanel.h
    src/ui/ConnectionPanel.cpp
    src/ui/ConnectionPanelSerialPage.cpp
    src/ui/ConnectionPanelNetworkPages.cpp
    src/ui/CaptureTriggerDialog.h
    src/ui/CaptureTriggerDialog.cpp
    src/ui/EspPanel.h
    src/ui/EspPanel.cpp
    src/ui/ProgrammerPanel.h
    src/ui/ProgrammerPanel.cpp
    src/ui/ProgrammerPanelOps.cpp
    src/ui/ControllerPanel.h
    src/ui/ControllerPanel.cpp
    src/ui/ControllerSurface.cpp
    src/ui/ControllerWidgetJson.h
    src/ui/ControllerWidgetJson.cpp
    src/ui/ControllerWidgetEditor.h
    src/ui/ControllerWidgetEditor.cpp
    src/ui/MonitorView.h
    src/ui/MonitorView.cpp
    src/ui/MonitorViewRendering.cpp
    src/ui/MonitorViewFind.cpp
    src/ui/SendPanel.h
    src/ui/SendPanel.cpp
    src/ui/SendPanelFileTransfer.cpp
    src/ui/SendPanelMacros.cpp
    src/ui/RateChart.h
    src/ui/RateChart.cpp
    src/ui/StatsPanel.h
    src/ui/StatsPanel.cpp
    src/ui/UsbPanel.h
    src/ui/UsbPanel.cpp
    src/ui/CrcToolDialog.h
    src/ui/CrcToolDialog.cpp
)
add_library(ioview_ui STATIC ${UI_SOURCES})
target_link_libraries(ioview_ui PUBLIC ioview_core ${IOVIEW_QT}::Widgets ${IOVIEW_QT}::Svg)
target_include_directories(ioview_ui PUBLIC src)

# Application: entry point + platform integration ----------------------------
set(APP_SOURCES
    src/app/main.cpp
    src/app/HeadlessRunner.h
    src/app/HeadlessRunner.cpp
)
add_executable(IOViewPro ${APP_SOURCES})
target_link_libraries(IOViewPro PRIVATE ioview_ui)

set_target_properties(IOViewPro PROPERTIES
    WIN32_EXECUTABLE TRUE
    OUTPUT_NAME "IOViewPro"
    AUTOMOC ON
)

if(WIN32)
    # Application icon + version metadata.
    target_sources(IOViewPro PRIVATE assets/win32/app.rc)
endif()

# Install layout (used by windeployqt scripts and the Inno Setup installer) --
include(GNUInstallDirs)
if(WIN32)
    install(TARGETS IOViewPro RUNTIME DESTINATION .)
    install(FILES README.md LICENSE DESTINATION .)
    install(DIRECTORY docs DESTINATION . OPTIONAL)
else()
    # FHS layout for Linux packages (deb/AppImage/Flatpak/Snap consume this).
    install(TARGETS IOViewPro RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES README.md LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/ioviewpro)
    install(FILES packaging/io.github.EgorKonstrukt.IOViewPro.desktop
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/io.github.EgorKonstrukt.IOViewPro.metainfo.xml
            DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
    install(FILES assets/app-icon.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
            RENAME io.github.EgorKonstrukt.IOViewPro.png)
    install(DIRECTORY docs DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/ioviewpro OPTIONAL)
endif()

if(IOVIEW_ENABLE_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
