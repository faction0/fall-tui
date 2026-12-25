cmake_minimum_required(VERSION 3.16)

project(fall-tui
    VERSION 0.0.0
    DESCRIPTION "Small terminal UI library with a demo client"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default to a debug build when nothing was specified on the command line.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

# Vendored utf8proc (JuliaStrings/utf8proc v2.12.0) for grapheme cluster
# segmentation and terminal cell width calculation.
add_library(utf8proc STATIC
    src/libs/utf8proc/utf8proc.c
)
target_include_directories(utf8proc PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/libs/utf8proc
)
target_compile_definitions(utf8proc PUBLIC UTF8PROC_STATIC)

# The library. Every widget is its own source file, so editing one widget only
# recompiles that object file.
add_library(fall-tui STATIC
    src/fall-tui.cpp
    src/fall-tui-util.cpp
    $<IF:$<PLATFORM_ID:Windows>,src/fall-tui-internal-windows.cpp,src/fall-tui-internal-linux.cpp>

    src/widgets/widget-base.cpp
    src/widgets/widget-text.cpp
    src/widgets/widget-rect.cpp
    src/widgets/widget-window.cpp
    src/widgets/widget-button.cpp
    src/widgets/widget-slider.cpp
    src/widgets/widget-checkbox.cpp
    src/widgets/widget-table.cpp
    src/widgets/widget-textinput.cpp
    src/widgets/widget-dropdown.cpp
)

target_include_directories(fall-tui
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(fall-tui
    PUBLIC Threads::Threads
    PRIVATE utf8proc
)

# Demo app
add_executable(fall-tui-demo
    demo.cpp
)

target_link_libraries(fall-tui-demo PRIVATE fall-tui)

# Tests. Headless, so they can run anywhere:
# Linux: `ctest --test-dir build` or `./tests/run.sh`.
# Windows: `ctest --test-dir build-win` or `.\tests\run.ps1`.
enable_testing()

add_executable(fall-tui-tests
    tests/tests.cpp
)

target_link_libraries(fall-tui-tests PRIVATE fall-tui)

add_test(NAME fall-tui-tests COMMAND fall-tui-tests)
