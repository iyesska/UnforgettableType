cmake_minimum_required(VERSION 3.25)

project(UnforgettableType
    VERSION 0.1.0
    DESCRIPTION "Native Windows font manager and type specimen"
    HOMEPAGE_URL "https://github.com/iyesska/UnforgettableType"
    LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Unforgettable Type targets Windows only.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

enable_testing()

# ---------------------------------------------------------------------------
# Resources
# ---------------------------------------------------------------------------

set(UT_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${UT_GENERATED_DIR}")

set(UT_RESOURCE_FILE "${UT_GENERATED_DIR}/resources.rc")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/src/app/resources.rc.in" "${UT_RESOURCE_FILE}" @ONLY)

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------

set(UT_SOURCES
    src/app/main.cpp
    src/app/main_window.cpp
    src/app/main_window_actions.cpp
    src/app/main_window_layout.cpp
    src/app/main_window_paint.cpp
    src/app/dialog.cpp

    src/core/fonts/font_collection.cpp
    src/core/fonts/font_css.cpp
    src/core/fonts/font_files.cpp
    src/core/fonts/font_install.cpp
    src/core/fonts/font_library.cpp
    src/core/fonts/font_loader.cpp

    src/core/storage/settings.cpp

    src/core/text/format.cpp
    src/core/text/localization.cpp
    src/core/text/utf8.cpp

    src/platform/windows/system_theme.cpp
    src/platform/windows/win32_error.cpp

    src/ui/components/title_bar.cpp

    src/ui/rendering/icons.cpp
    src/ui/rendering/renderer.cpp

    src/ui/theme/theme.cpp

    "${UT_RESOURCE_FILE}"
)

add_executable(UnforgettableType WIN32 ${UT_SOURCES})

target_include_directories(UnforgettableType PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${UT_GENERATED_DIR}"
)

target_compile_definitions(UnforgettableType PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
    UT_VERSION=L\"${PROJECT_VERSION}\"
)

target_compile_options(UnforgettableType PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /EHsc /utf-8 /Zc:__cplusplus /Zc:preprocessor /MP>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra>
)

target_link_libraries(UnforgettableType PRIVATE
    d2d1
    dwrite
    dwmapi
    comctl32
    comdlg32
    ole32
    shell32
    shlwapi
    user32
    gdi32
    advapi32
    windowscodecs
    uxtheme
    shcore
)

if(MSVC)
    target_link_options(UnforgettableType PRIVATE /MANIFEST:NO)
    set_property(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT UnforgettableType)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

add_subdirectory(tests)
