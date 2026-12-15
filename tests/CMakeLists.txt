cmake_minimum_required(VERSION 3.21)

find_package(Qt6 REQUIRED COMPONENTS Test)

function(ioview_add_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE ioview_core Qt6::Test)
    target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/src)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

ioview_add_test(tst_hexcodec tst_HexCodec.cpp)
ioview_add_test(tst_crc tst_Crc.cpp)
ioview_add_test(tst_buffer tst_Buffer.cpp)
ioview_add_test(tst_chips tst_chips.cpp)
ioview_add_test(tst_logger tst_logger.cpp)
ioview_add_test(tst_session tst_Session.cpp)
ioview_add_test(tst_settings tst_settings.cpp)
ioview_add_test(tst_network tst_network.cpp)
ioview_add_test(tst_mcp tst_mcp.cpp)
ioview_add_test(tst_esp tst_EspLoader.cpp)
ioview_add_test(tst_capture tst_Capture.cpp)
ioview_add_test(tst_lua tst_Lua.cpp)
ioview_add_test(tst_spi tst_SpiFlash.cpp)
ioview_add_test(tst_ui tst_ui.cpp)
target_link_libraries(tst_ui PRIVATE ioview_ui)
# Headless: widgets still work without a display.
set_tests_properties(tst_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# Hardware-in-the-loop: skipped unless IOVIEW_TEST_PORT is set.
ioview_add_test(tst_serial_hw tst_SerialHw.cpp)
# Raw USB backend: exists only in libusb builds.
if(IOVIEW_ENABLE_LIBUSB)
    ioview_add_test(tst_usbraw tst_UsbRaw.cpp)
endif()
