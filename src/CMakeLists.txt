# ---- core: value types, parser, filter language, models, stats, network -----
add_library(warehound_core STATIC
    core/packet/packet.h
    core/packet/frame_parser.h        core/packet/frame_parser.cpp
    core/packet/hexdump.h
    core/filter/filter_expr.h         core/filter/filter_expr.cpp
    core/model/packet_table_model.h   core/model/packet_table_model.cpp
    core/model/packet_filter_proxy.h  core/model/packet_filter_proxy.cpp
    core/stats/traffic_stats.h        core/stats/traffic_stats.cpp
    core/export/exporters.h           core/export/exporters.cpp
    core/net/frame_codec.h
    core/net/jwt.h                    core/net/jwt.cpp
    core/net/stream_publisher.h
    core/net/stream_server.h          core/net/stream_server.cpp)
target_include_directories(warehound_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(warehound_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network)
warehound_set_warnings(warehound_core)

# ---- io: POSIX reactor (epoll / kqueue / poll) and the raw-socket server ----
add_library(warehound_io STATIC
    io/reactor.h                 io/reactor.cpp
    io/reactor_stream_server.h   io/reactor_stream_server.cpp)
target_include_directories(warehound_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(warehound_io PUBLIC warehound_core)
warehound_set_warnings(warehound_io)
if(WAREHOUND_WITH_LIBKQUEUE AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBKQUEUE REQUIRED IMPORTED_TARGET libkqueue)
    target_compile_definitions(warehound_io PRIVATE WH_USE_LIBKQUEUE=1)
    target_link_libraries(warehound_io PRIVATE PkgConfig::LIBKQUEUE)
endif()

# ---- capture: backends behind ICaptureSource --------------------------------
add_library(warehound_capture STATIC
    capture/capture_source.h
    capture/packet_batcher.h                 capture/packet_batcher.cpp
    capture/reactor_capture_source.h         capture/reactor_capture_source.cpp
    capture/backends/raw_socket_source.h     capture/backends/raw_socket_source.cpp
    capture/backends/pcap_reactor_source.h   capture/backends/pcap_reactor_source.cpp
    capture/backends/synthetic_source.h      capture/backends/synthetic_source.cpp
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

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/app/CMakeLists.txt)
    add_subdirectory(app)
endif()
