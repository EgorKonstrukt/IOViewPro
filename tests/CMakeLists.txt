cmake_minimum_required(VERSION 3.21)

find_package(Qt6 6.5 REQUIRED COMPONENTS Test)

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

# TODO: Session, SettingsStore, FileLogger, and TrafficBuffer concurrency are untested.
# Add tst_Session, tst_settings, tst_logger, and multi-threaded append+snapshot test for TrafficBuffer.
