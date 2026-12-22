cmake_minimum_required(VERSION 3.25)

# Must be set before the first target is defined to have any effect.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The one place the version is set: it feeds the exe's version resource and the
# About box through the generated version.h. Release tags are v<this version>.
project(TaskbarGraphs VERSION 0.10.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# These sources are UTF-8 without a BOM; without /utf-8 MSVC decodes string
# literals with the system ANSI codepage and mangles any non-ASCII character.
if(MSVC)
    add_compile_options(/utf-8)
endif()

# Suppress deprecation warnings for Win32 APIs we use intentionally
add_compile_definitions(
    UNICODE _UNICODE
    NOMINMAX
    _WIN32_WINNT=0x0A00
    _CRT_SECURE_NO_WARNINGS
)

# ── Common static library ──────────────────────────────────────────────────────
add_library(common STATIC
    src/core/Metrics.cpp
    src/core/Settings.cpp
    src/core/Theme.cpp
    src/core/Log.cpp
    src/render/AreaRenderer.cpp
)
target_include_directories(common PUBLIC src)
target_link_libraries(common PUBLIC user32 gdi32 shell32 advapi32 pdh)

# ── Main executable ───────────────────────────────────────────────────────────
add_executable(TaskbarGraphs WIN32
    app/main.cpp
    app/LayeredWindow.cpp
    app/TaskbarTracker.cpp
    app/SettingsDialog.cpp
    app/DarkMode.cpp
    app/app.rc
    app/app.manifest
)

configure_file(app/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/version.h @ONLY)

# The generated folder is also on app.rc's include path, for VERSIONINFO.
target_include_directories(TaskbarGraphs PRIVATE src app ${CMAKE_CURRENT_BINARY_DIR}/generated)

target_link_libraries(TaskbarGraphs PRIVATE common
    user32 gdi32 shell32 comdlg32 comctl32 advapi32 dwmapi uxtheme wtsapi32 pdh
)

set_target_properties(TaskbarGraphs PROPERTIES
    WIN32_EXECUTABLE TRUE
    OUTPUT_NAME "TaskbarGraphs"
)

# ── Tests ─────────────────────────────────────────────────────────────────────
# Unit tests for the `common` library. Off by default so building the app needs
# neither git nor a network connection; configure with -DTASKBARGRAPHS_BUILD_TESTS=ON
# to build them. doctest is downloaded on first configure; to use a local copy
# instead, pass -DFETCHCONTENT_SOURCE_DIR_DOCTEST=<path to a doctest checkout>.
option(TASKBARGRAPHS_BUILD_TESTS "Build the unit tests (downloads doctest)" OFF)

if(TASKBARGRAPHS_BUILD_TESTS)
    enable_testing()

    # doctest is header-only; only its header directory and test-discovery
    # script are used, so its own CMakeLists.txt is skipped (SOURCE_SUBDIR
    # points at a folder without one).
    include(FetchContent)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG        v2.4.11
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  doctest-headers-only
    )
    FetchContent_MakeAvailable(doctest)

    add_executable(TaskbarGraphsTests
        tests/main.cpp
        tests/HistoryTests.cpp
        tests/ThemeTests.cpp
        tests/AreaRendererTests.cpp
        tests/SettingsTests.cpp
        tests/PagingTests.cpp
    )
    target_include_directories(TaskbarGraphsTests PRIVATE ${doctest_SOURCE_DIR})
    target_link_libraries(TaskbarGraphsTests PRIVATE common)

    # One CTest test per doctest test case, listed by running the test
    # executable after each build.
    include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
    doctest_discover_tests(TaskbarGraphsTests)
endif()
