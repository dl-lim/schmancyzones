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

qt_add_resources(schmancyzones "overlay"
    PREFIX "/schmancyzones"
    FILES overlay.qml
)

target_compile_definitions(schmancyzones PRIVATE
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
