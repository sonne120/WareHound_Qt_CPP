add_library(warehound_presentation STATIC
    capture_controller.h      capture_controller.cpp
    filter_command.h
    filter_session.h          filter_session.cpp
    presentation_state.h      presentation_state.cpp
    packet_layers.h           packet_layers.cpp
    mvp/capture_view.h
    mvp/capture_presenter.h   mvp/capture_presenter.cpp
    mvvm/capture_view_model.h mvvm/capture_view_model.cpp)
target_include_directories(warehound_presentation PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/mvp ${CMAKE_CURRENT_SOURCE_DIR}/mvvm)
target_link_libraries(warehound_presentation PUBLIC warehound_capture Qt6::Gui)
warehound_set_warnings(warehound_presentation)
