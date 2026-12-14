qt_add_executable(WareHoundQml MACOSX_BUNDLE main.cpp)

qt_add_qml_module(WareHoundQml
    URI WareHoundUi
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/IconButton.qml
        qml/PacketTable.qml
        qml/DetailsPane.qml
        qml/StatsPane.qml)

target_link_libraries(WareHoundQml PRIVATE warehound_presentation Qt6::Quick Qt6::QuickControls2)
target_compile_definitions(WareHoundQml PRIVATE WAREHOUND_VERSION="${PROJECT_VERSION}")
# Strict warnings for our code only, not for the qmlcachegen-generated C++.
set_source_files_properties(main.cpp PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Wshadow")
set_target_properties(WareHoundQml PROPERTIES MACOSX_BUNDLE_GUI_IDENTIFIER com.sonne120.warehound.qml)
