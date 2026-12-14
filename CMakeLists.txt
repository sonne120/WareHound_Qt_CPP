cmake_minimum_required(VERSION 3.21)

project(WareHound
    VERSION 2.0.0
    DESCRIPTION "Qt 6 network packet analyzer with epoll/kqueue capture"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(WAREHOUND_WITH_LIBSNIFFER   "Build the sonne120/libsniffer pipeline backend" ON)
option(WAREHOUND_BUILD_TESTS       "Build the Qt Test suites"                       ON)
option(WAREHOUND_WITH_LIBKQUEUE "Linux only: also build the kqueue reactor backend via libkqueue (tests)" OFF)
option(WAREHOUND_BUILD_QML         "Build the QML front-end (MVVM)"                 ON)
option(WAREHOUND_ENABLE_SANITIZERS "Build with ASan + UBSan"                         OFF)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(WareHoundWarnings)
include(WareHoundDependencies)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Charts)
if(WAREHOUND_BUILD_QML)
    find_package(Qt6 6.4 COMPONENTS Quick QuickControls2)
    if(NOT Qt6Quick_FOUND OR NOT Qt6QuickControls2_FOUND)
        message(STATUS "Qt Quick not found: the QML front-end is skipped")
        set(WAREHOUND_BUILD_QML OFF)
    endif()
endif()
qt_standard_project_setup()

if(WAREHOUND_ENABLE_SANITIZERS AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_subdirectory(src)

if(WAREHOUND_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
