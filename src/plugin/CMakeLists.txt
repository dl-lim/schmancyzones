find_package(KWin REQUIRED COMPONENTS kwin)
find_package(KF6 6.0 REQUIRED COMPONENTS CoreAddons GlobalAccel)
find_package(Qt6 REQUIRED COMPONENTS Quick Qml)

kcoreaddons_add_plugin(schmancyzones INSTALL_NAMESPACE "kwin/plugins" SOURCES
    main.cpp
    schmancyzones.cpp
    dragfilter.cpp
    overlay.cpp
    dbusinterface.cpp
)

# KWin caches compiled QML by URL and does not notice when a plugin's embedded file
# changes, so put a content hash in the resource path: a changed overlay gets a new URL.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS overlay.qml)
file(SHA1 ${CMAKE_CURRENT_SOURCE_DIR}/overlay.qml overlay_hash)
string(SUBSTRING "${overlay_hash}" 0 12 overlay_hash)

qt_add_resources(schmancyzones "overlay"
    PREFIX "/schmancyzones/${overlay_hash}"
    FILES overlay.qml
)

target_compile_definitions(schmancyzones PRIVATE
    SCHMANCYZONES_OVERLAY_URL="qrc:/schmancyzones/${overlay_hash}/overlay.qml"
    SCHMANCYZONES_VERSION="${PROJECT_VERSION}"
    SCHMANCYZONES_EDITOR_PATH="${KDE_INSTALL_FULL_BINDIR}/schmancyzones-editor"
)

target_link_libraries(schmancyzones
    schmancyzones_core
    KWin::kwin
    KF6::GlobalAccel
    Qt6::Quick
    Qt6::Qml
    Qt6::DBus
)
