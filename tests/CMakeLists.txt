add_executable(ut_tests
    test_core.cpp

    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/fonts/font_collection.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/fonts/font_css.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/fonts/font_files.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/fonts/font_install.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/storage/settings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/text/format.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/text/localization.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/text/utf8.cpp"
)

target_include_directories(ut_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../src")

target_compile_definitions(ut_tests PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
    UT_ASSETS_DIR=L"${CMAKE_SOURCE_DIR}/assets/fonts"
)

target_compile_options(ut_tests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /EHsc /utf-8 /Zc:__cplusplus /Zc:preprocessor /MP>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra>
)

target_link_libraries(ut_tests PRIVATE
    advapi32
    dwrite
    ole32
    shell32
    user32
)

add_test(NAME ut_core COMMAND ut_tests)
