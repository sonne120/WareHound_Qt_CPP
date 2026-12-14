find_package(Qt6 REQUIRED COMPONENTS Test)

# warehound_add_test(<name> LIBS <targets...>)
function(warehound_add_test name)
    cmake_parse_arguments(T "" "" "LIBS" ${ARGN})
    qt_add_executable(${name} ${name}.cpp test_frames.h)
    target_link_libraries(${name} PRIVATE Qt6::Test ${T_LIBS})
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    warehound_set_warnings(${name})
    set_target_properties(${name} PROPERTIES MACOSX_BUNDLE OFF)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 60)
endfunction()

warehound_add_test(tst_frame_parser   LIBS warehound_core)
warehound_add_test(tst_filter         LIBS warehound_core)
warehound_add_test(tst_packet_model   LIBS warehound_core)
warehound_add_test(tst_frame_codec    LIBS warehound_core)
warehound_add_test(tst_reactor        LIBS warehound_io)
warehound_add_test(tst_stream_servers LIBS warehound_io warehound_core)
warehound_add_test(tst_capture        LIBS warehound_capture)
