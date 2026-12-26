cmake_minimum_required(VERSION 3.24)
# Before project(): afterwards they would do nothing, and the plug-in would need the macOS of the Mac that built it.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
project(STGuitar VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# ST Shell: use a sibling checkout (../st-shell) when present, otherwise fetch
# it. Override with -DST_SHELL_DIR=/path/to/st-shell.
# ---------------------------------------------------------------------------
set(ST_SHELL_DIR "" CACHE PATH "Path to a local st-shell checkout")
set(ST_SHELL_TAG "main" CACHE STRING "st-shell git ref to fetch")

if(ST_SHELL_DIR STREQUAL "" AND EXISTS "${CMAKE_CURRENT_LIST_DIR}/../st-shell/CMakeLists.txt")
    set(ST_SHELL_DIR "${CMAKE_CURRENT_LIST_DIR}/../st-shell")
endif()

# (the newest thing of the shell's that ST Guitar needs)
set(ST_SHELL_IS_NEW "yes")
if(NOT ST_SHELL_DIR STREQUAL "")
    set(ST_SHELL_IS_NEW "")
    if(EXISTS "${ST_SHELL_DIR}/modules/st_shell/state/ProcessorBase.h")
        file(STRINGS "${ST_SHELL_DIR}/modules/st_shell/state/ProcessorBase.h" ST_SHELL_IS_NEW REGEX "takeFromSession")
    endif()
endif()
if(NOT ST_SHELL_IS_NEW)
    message(FATAL_ERROR "The st-shell at ${ST_SHELL_DIR} is too old for ST Guitar: update it to the "
                        "newest main.")
endif()

if(NOT ST_SHELL_DIR STREQUAL "")
    message(STATUS "Using local st-shell at ${ST_SHELL_DIR}")
    add_subdirectory("${ST_SHELL_DIR}" "${CMAKE_BINARY_DIR}/_deps/st-shell-build")
else()
    include(FetchContent)
    FetchContent_Declare(st_shell
        GIT_REPOSITORY https://github.com/davidstokarski/st-shell.git
        GIT_TAG        ${ST_SHELL_TAG}
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(st_shell)
endif()

file(GLOB_RECURSE STGUITAR_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/Source/*.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/Source/*.h")

st_add_plugin(STGuitar
    PRODUCT_NAME    "ST Guitar"
    PLUGIN_CODE     Stgr
    VERSION         ${PROJECT_VERSION}
    BUNDLE_SUFFIX   stguitar
    VST3_CATEGORIES Fx Distortion
    SOURCES         ${STGUITAR_SOURCES})

target_include_directories(STGuitar PRIVATE "${CMAKE_CURRENT_LIST_DIR}/Source")

option(STGUITAR_BUILD_TESTS "Build the whole-plugin test tool" OFF)
if(STGUITAR_BUILD_TESTS)
    add_subdirectory(tests)
endif()
