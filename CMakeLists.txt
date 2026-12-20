cmake_minimum_required(VERSION 3.25)

# Must be set before the first target is defined to have any effect.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(TaskbarGraphs LANGUAGES CXX)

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

target_include_directories(TaskbarGraphs PRIVATE src app)

target_link_libraries(TaskbarGraphs PRIVATE common
    user32 gdi32 shell32 comdlg32 comctl32 advapi32 dwmapi uxtheme wtsapi32 pdh
)

set_target_properties(TaskbarGraphs PROPERTIES
    WIN32_EXECUTABLE TRUE
    OUTPUT_NAME "TaskbarGraphs"
)
