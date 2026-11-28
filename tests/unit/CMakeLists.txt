foreach(test tst_layout tst_zoneengine tst_config tst_gridedit)
    add_executable(${test} ${test}.cpp)
    target_link_libraries(${test} schmancyzones_core Qt6::Test)
    add_test(NAME ${test} COMMAND ${test})
endforeach()

if(BUILD_EDITOR)
    add_executable(tst_editorbackend tst_editorbackend.cpp)
    target_link_libraries(tst_editorbackend schmancyzones_editor_backend Qt6::Test)
    add_test(NAME tst_editorbackend COMMAND tst_editorbackend)
    set_tests_properties(tst_editorbackend PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # Loads every QML file of the editor and renders it, failing on any QML error.
    foreach(page layouts settings)
        add_test(NAME editor_renders_${page}
            COMMAND schmancyzones-editor --config ${CMAKE_CURRENT_BINARY_DIR}/editor-test-config.json
                    --page ${page} --screenshot ${CMAKE_CURRENT_BINARY_DIR}/editor-${page}.png)
        set_tests_properties(editor_renders_${page} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
            FAIL_REGULAR_EXPRESSION "qrc:/editor/.*(Error|error|is not defined|Cannot|Unable)")
    endforeach()
endif()
