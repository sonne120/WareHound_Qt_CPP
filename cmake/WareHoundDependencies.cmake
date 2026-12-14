# ---- libpcap ---------------------------------------------------------------
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PCAP QUIET IMPORTED_TARGET libpcap)
endif()
add_library(warehound_pcap INTERFACE)
if(TARGET PkgConfig::PCAP)
    target_link_libraries(warehound_pcap INTERFACE PkgConfig::PCAP)
else()
    find_path(PCAP_INCLUDE_DIR NAMES pcap/pcap.h PATHS /opt/homebrew/opt/libpcap/include /usr/local/include)
    find_library(PCAP_LIBRARY NAMES pcap wpcap PATHS /opt/homebrew/opt/libpcap/lib /usr/local/lib)
    if(NOT PCAP_INCLUDE_DIR OR NOT PCAP_LIBRARY)
        message(FATAL_ERROR "libpcap not found: apt install libpcap-dev / brew install libpcap")
    endif()
    target_include_directories(warehound_pcap INTERFACE ${PCAP_INCLUDE_DIR})
    target_link_libraries(warehound_pcap INTERFACE ${PCAP_LIBRARY})
endif()

# ---- libsniffer (optional backend) -----------------------------------------
# Pinned to a commit for reproducible builds. Its own CMakeLists is skipped
# (SOURCE_SUBDIR points to a folder without one) because it unconditionally
# requires GTest and builds examples; we compile just the capture sources.
# Use a local checkout with -DFETCHCONTENT_SOURCE_DIR_LIBSNIFFER=/path.
if(WAREHOUND_WITH_LIBSNIFFER)
    include(FetchContent)
    FetchContent_Declare(libsniffer
        GIT_REPOSITORY https://github.com/sonne120/libsniffer.git
        GIT_TAG        964c15726554f273f424f6417f7c2a8e854fc130
        SOURCE_SUBDIR  _warehound_no_cmake)
    FetchContent_MakeAvailable(libsniffer)

    find_package(Threads REQUIRED)
    add_library(warehound_libsniffer STATIC
        ${libsniffer_SOURCE_DIR}/src/capture/device_scanner.cpp
        ${libsniffer_SOURCE_DIR}/src/pcap_source.cpp)
    set_target_properties(warehound_libsniffer PROPERTIES CXX_STANDARD 17 POSITION_INDEPENDENT_CODE ON)
    target_include_directories(warehound_libsniffer SYSTEM PUBLIC ${libsniffer_SOURCE_DIR}/include)
    target_link_libraries(warehound_libsniffer PUBLIC warehound_pcap Threads::Threads)
endif()
