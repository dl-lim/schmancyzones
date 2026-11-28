find_package(Qt6 REQUIRED COMPONENTS Quick Qml QuickControls2)

add_library(schmancyzones_editor_backend STATIC editorbackend.cpp)
target_include_directories(schmancyzones_editor_backend PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(schmancyzones_editor_backend PUBLIC schmancyzones_core Qt6::Gui Qt6::DBus)

add_executable(schmancyzones-editor main.cpp)
qt_add_resources(schmancyzones-editor "editor_qml"
    PREFIX "/editor"
    BASE qml
    FILES
        qml/Main.qml
        qml/LayoutsPage.qml
        qml/LayoutCanvas.qml
        qml/SettingsPage.qml
        qml/ColourField.qml
)
target_compile_definitions(schmancyzones-editor PRIVATE SCHMANCYZONES_VERSION="${PROJECT_VERSION}")
target_link_libraries(schmancyzones-editor schmancyzones_editor_backend Qt6::Quick Qt6::Qml Qt6::QuickControls2)

install(TARGETS schmancyzones-editor ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES schmancyzones-editor.desktop DESTINATION ${KDE_INSTALL_APPDIR})
