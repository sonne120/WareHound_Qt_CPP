cmake_minimum_required(VERSION 3.21)

project(WareHound
    VERSION 2.0.0
    DESCRIPTION "Qt 6 network packet analyzer with epoll/kqueue capture and a live stream server"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(WAREHOUND_WITH_LIBSNIFFER   "Build the sonne120/libsniffer pipeline backend" ON)
option(WAREHOUND_BUILD_TESTS       "Build the Qt Test suites"                       ON)
option(WAREHOUND_WITH_LIBKQUEUE "Linux only: also build the kqueue reactor backend via libkqueue (tests)" OFF)
option(WAREHOUND_ENABLE_SANITIZERS "Build with ASan + UBSan"                         OFF)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(WareHoundWarnings)
include(WareHoundDependencies)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Network Charts)
qt_standard_project_setup()            # AUTOMOC/AUTOUIC/AUTORCC, GNUInstallDirs

if(WAREHOUND_ENABLE_SANITIZERS AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_subdirectory(src)
add_subdirectory(tools)

if(WAREHOUND_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
