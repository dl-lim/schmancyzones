cmake_minimum_required(VERSION 3.24)

project(schmancyzones VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ECM 6.0 REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(FeatureSummary)

option(BUILD_PLUGIN "Build the KWin plugin" ON)
option(BUILD_EDITOR "Build the layout editor" ON)
option(BUILD_TESTING "Build tests" ON)

find_package(Qt6 6.6 REQUIRED COMPONENTS Core Gui DBus)

add_subdirectory(src/core)

if(BUILD_PLUGIN)
    add_subdirectory(src/plugin)
endif()

if(BUILD_EDITOR)
    add_subdirectory(src/editor)
endif()

if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_subdirectory(tests/unit)
endif()

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
