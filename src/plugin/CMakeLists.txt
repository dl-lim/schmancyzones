find_package(KWin REQUIRED COMPONENTS kwin)
find_package(KF6 6.0 REQUIRED COMPONENTS CoreAddons GlobalAccel)
find_package(Qt6 REQUIRED COMPONENTS Quick Qml)

set(SCHMANCYZONES_BUILD_TAG "" CACHE STRING "Extra input for the implementation id (tests use it to make a distinct build)")

# --- Implementation library ---------------------------------------------------------------
# KWin never re-reads a plugin library it has loaded, so the real code is built under a name
# that changes whenever its sources change. The loader plugin below loads the current one.
file(GLOB impl_inputs CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/*.qml
    ${PROJECT_SOURCE_DIR}/src/core/*.cpp
    ${PROJECT_SOURCE_DIR}/src/core/*.h
)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${impl_inputs})
set(impl_hashes "${SCHMANCYZONES_BUILD_TAG}")
foreach(input ${impl_inputs})
    file(SHA1 ${input} input_hash)
    string(APPEND impl_hashes "${input_hash}")
endforeach()
string(SHA1 impl_id "${impl_hashes}")
string(SUBSTRING "${impl_id}" 0 12 impl_id)
set(impl_name "schmancyzones-impl-${impl_id}")

add_library(schmancyzones_impl MODULE
    implfactory.cpp
    schmancyzones.cpp
    dragfilter.cpp
    overlay.cpp
    dbusinterface.cpp
)
set_target_properties(schmancyzones_impl PROPERTIES OUTPUT_NAME "${impl_name}" PREFIX "")

# Compiled QML is cached by URL, so the overlay's resource path carries a hash of its content.
file(SHA1 ${CMAKE_CURRENT_SOURCE_DIR}/overlay.qml overlay_hash)
string(SUBSTRING "${overlay_hash}" 0 12 overlay_hash)
qt_add_resources(schmancyzones_impl "overlay"
    PREFIX "/schmancyzones/${overlay_hash}"
    FILES overlay.qml
)

target_compile_definitions(schmancyzones_impl PRIVATE
    SCHMANCYZONES_OVERLAY_URL="qrc:/schmancyzones/${overlay_hash}/overlay.qml"
    SCHMANCYZONES_VERSION="${PROJECT_VERSION}"
    SCHMANCYZONES_BUILD_ID="${impl_id}"
    SCHMANCYZONES_EDITOR_PATH="${KDE_INSTALL_FULL_BINDIR}/schmancyzones-editor"
)
target_link_libraries(schmancyzones_impl
    schmancyzones_core
    KWin::kwin
    KF6::GlobalAccel
    Qt6::Quick
    Qt6::Qml
    Qt6::DBus
)

set(impl_install_dir "${KDE_INSTALL_LIBDIR}/schmancyzones")
install(TARGETS schmancyzones_impl DESTINATION ${impl_install_dir})
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/current "${impl_name}.so\n")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/current DESTINATION ${impl_install_dir})

# --- Loader plugin (what KWin loads) -----------------------------------------------------------
kcoreaddons_add_plugin(schmancyzones INSTALL_NAMESPACE "kwin/plugins" SOURCES loader.cpp)
# Where the implementation lives relative to the loader, so a relocated install still works.
file(RELATIVE_PATH impl_relative_dir "${KDE_INSTALL_FULL_PLUGINDIR}/kwin/plugins" "${CMAKE_INSTALL_PREFIX}/${impl_install_dir}")
target_compile_definitions(schmancyzones PRIVATE SCHMANCYZONES_IMPL_RELATIVE_DIR="${impl_relative_dir}")
target_link_libraries(schmancyzones KWin::kwin)
