add_library(schmancyzones_core STATIC
    layout.cpp
    zoneengine.cpp
    config.cpp
    gridedit.cpp
)
set_target_properties(schmancyzones_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(schmancyzones_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(schmancyzones_core PUBLIC Qt6::Core Qt6::Gui)
