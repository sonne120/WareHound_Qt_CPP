qt_add_executable(WareHound MACOSX_BUNDLE
    main.cpp
    capture_controller.h            capture_controller.cpp
    filter_command.h
    mainwindow.h                    mainwindow.cpp
    widgets/stats_panel.h           widgets/stats_panel.cpp
    widgets/packet_details_view.h   widgets/packet_details_view.cpp)

target_include_directories(WareHound PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(WareHound PRIVATE warehound_capture Qt6::Widgets Qt6::Charts)
target_compile_definitions(WareHound PRIVATE WAREHOUND_VERSION="${PROJECT_VERSION}")
warehound_set_warnings(WareHound)

set_target_properties(WareHound PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER com.sonne120.warehound
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})

install(TARGETS WareHound BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
# Deploys Qt libraries/plugins next to the binary on `cmake --install` (Qt >= 6.5 API).
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.5)
    qt_generate_deploy_app_script(TARGET WareHound OUTPUT_SCRIPT deploy_script NO_UNSUPPORTED_PLATFORM_ERROR)
    install(SCRIPT ${deploy_script})
endif()
