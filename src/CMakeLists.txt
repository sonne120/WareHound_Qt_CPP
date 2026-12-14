add_library(warehound_core STATIC
    core/packet/packet.h
    core/packet/frame_parser.h        core/packet/frame_parser.cpp
    core/packet/hexdump.h
    core/filter/filter_expr.h         core/filter/filter_expr.cpp
    core/model/packet_table_model.h   core/model/packet_table_model.cpp
    core/model/packet_filter_proxy.h  core/model/packet_filter_proxy.cpp
    core/stats/traffic_stats.h        core/stats/traffic_stats.cpp
    core/export/exporters.h           core/export/exporters.cpp)
target_include_directories(warehound_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(warehound_core PUBLIC Qt6::Core Qt6::Gui)
warehound_set_warnings(warehound_core)

add_library(warehound_io STATIC
    io/reactor.h                 io/reactor.cpp)
target_include_directories(warehound_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
warehound_set_warnings(warehound_io)
if(WAREHOUND_WITH_LIBKQUEUE AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBKQUEUE REQUIRED IMPORTED_TARGET libkqueue)
    target_compile_definitions(warehound_io PRIVATE WH_USE_LIBKQUEUE=1)
    target_link_libraries(warehound_io PRIVATE PkgConfig::LIBKQUEUE)
endif()

add_library(warehound_capture STATIC
    capture/capture_source.h
    capture/packet_batcher.h                 capture/packet_batcher.cpp
    capture/reactor_capture_source.h         capture/reactor_capture_source.cpp
    capture/backends/raw_socket_source.h     capture/backends/raw_socket_source.cpp
    capture/backends/pcap_reactor_source.h   capture/backends/pcap_reactor_source.cpp
    capture/capture_factory.h                capture/capture_factory.cpp)
target_include_directories(warehound_capture PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/capture)
target_link_libraries(warehound_capture PUBLIC warehound_core warehound_io warehound_pcap)
if(WAREHOUND_WITH_LIBSNIFFER)
    target_sources(warehound_capture PRIVATE
        capture/backends/libsniffer_source.h capture/backends/libsniffer_source.cpp)
    target_link_libraries(warehound_capture PRIVATE warehound_libsniffer)
    target_compile_definitions(warehound_capture PRIVATE WAREHOUND_WITH_LIBSNIFFER=1)
endif()
warehound_set_warnings(warehound_capture)

add_subdirectory(presentation)
add_subdirectory(app)
if(WAREHOUND_BUILD_QML)
    add_subdirectory(qml_app)
endif()
