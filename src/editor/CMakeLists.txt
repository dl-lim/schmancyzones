find_package(Qt6 REQUIRED COMPONENTS Quick Qml QuickControls2)

add_library(schmancyzones_editor_backend STATIC editorbackend.cpp)
target_include_directories(schmancyzones_editor_backend PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(schmancyzones_editor_backend PUBLIC schmancyzones_core Qt6::Gui Qt6::DBus)

set(editor_qml
    qml/Main.qml
    qml/LayoutsPage.qml
    qml/LayoutCanvas.qml
    qml/SettingsPage.qml
    qml/ColourField.qml
)

# Qt caches compiled QML by URL and can miss changes to embedded files, so the
# resource path carries a hash of the QML sources.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${editor_qml})
set(editor_qml_hashes "")
foreach(file ${editor_qml})
    file(SHA1 ${CMAKE_CURRENT_SOURCE_DIR}/${file} file_hash)
    string(APPEND editor_qml_hashes "${file_hash}")
endforeach()
string(SHA1 editor_qml_hash "${editor_qml_hashes}")
string(SUBSTRING "${editor_qml_hash}" 0 12 editor_qml_hash)

add_executable(schmancyzones-editor main.cpp)
qt_add_resources(schmancyzones-editor "editor_qml"
    PREFIX "/editor/${editor_qml_hash}"
    BASE qml
    FILES ${editor_qml}
)
target_compile_definitions(schmancyzones-editor PRIVATE
    SCHMANCYZONES_VERSION="${PROJECT_VERSION}"
    SCHMANCYZONES_EDITOR_QML_URL="qrc:/editor/${editor_qml_hash}/Main.qml"
)
target_link_libraries(schmancyzones-editor schmancyzones_editor_backend Qt6::Quick Qt6::Qml Qt6::QuickControls2)

install(TARGETS schmancyzones-editor ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES schmancyzones-editor.desktop DESTINATION ${KDE_INSTALL_APPDIR})
