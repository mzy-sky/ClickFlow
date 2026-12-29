cmake_minimum_required(VERSION 3.20)

project(ClickFlow VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# Core library: pure automation logic + config persistence (no UI dependencies)
# ---------------------------------------------------------------------------
add_library(clickflow_core STATIC
    src/automation.cpp
    src/config.cpp
    src/script.cpp
    src/cfas.cpp
    src/blueprint.cpp
    src/i18n.cpp
    src/examples.cpp
)

target_include_directories(clickflow_core PUBLIC src)

target_compile_definitions(clickflow_core PUBLIC
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(clickflow_core PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(clickflow_core PRIVATE -Wall -Wextra)
endif()

target_link_libraries(clickflow_core PUBLIC user32 gdi32 winmm)

# ---------------------------------------------------------------------------
# C API shared library (ClickFlow.dll) - for Python / C / C++ embedding
# ---------------------------------------------------------------------------
add_library(ClickFlowAPI SHARED
    src/capi.cpp
)
set_target_properties(ClickFlowAPI PROPERTIES OUTPUT_NAME "ClickFlow" PREFIX "")
target_include_directories(ClickFlowAPI PUBLIC include PRIVATE src)
target_compile_definitions(ClickFlowAPI PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    CLICKFLOW_BUILD_DLL
)
if(MSVC)
    target_compile_options(ClickFlowAPI PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
endif()
target_link_libraries(ClickFlowAPI PRIVATE clickflow_core)

# ---------------------------------------------------------------------------
# Command line interface (ClickFlowCLI.exe)
# ---------------------------------------------------------------------------
add_executable(ClickFlowCLI
    src/cli.cpp
)
target_include_directories(ClickFlowCLI PRIVATE src)
target_compile_definitions(ClickFlowCLI PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)
if(MSVC)
    target_compile_options(ClickFlowCLI PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
endif()
target_link_libraries(ClickFlowCLI PRIVATE clickflow_core)

# ---------------------------------------------------------------------------
# GUI executable
# ---------------------------------------------------------------------------
add_executable(ClickFlow WIN32
    src/main.cpp
    src/app.cpp
    src/app_blueprint.cpp
    src/app_dialogs.cpp
    src/ui_controls.cpp
    resources/app.rc
)

target_include_directories(ClickFlow PRIVATE src resources)

target_compile_definitions(ClickFlow PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
)

if(MSVC)
    target_compile_options(ClickFlow PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
    # The application manifest is embedded through resources/app.rc, so the
    # linker must not generate a second (duplicate) manifest resource.
    target_link_options(ClickFlow PRIVATE /SUBSYSTEM:WINDOWS /MANIFEST:NO)
else()
    target_compile_options(ClickFlow PRIVATE -Wall -Wextra)
endif()

target_link_libraries(ClickFlow PRIVATE
    clickflow_core
    comctl32
    gdiplus
    uxtheme
    shell32
    advapi32
    comdlg32
)

# ---------------------------------------------------------------------------
# Optional unit tests (build with -DCLICKFLOW_BUILD_TESTS=ON)
# ---------------------------------------------------------------------------
option(CLICKFLOW_BUILD_TESTS "Build core unit tests" OFF)

if(CLICKFLOW_BUILD_TESTS)
    enable_testing()
    add_executable(ClickFlowTests
        tests/test_core.cpp
    )
    target_include_directories(ClickFlowTests PRIVATE src)
    target_compile_definitions(ClickFlowTests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(ClickFlowTests PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
    endif()
    target_link_libraries(ClickFlowTests PRIVATE clickflow_core)
    add_test(NAME ClickFlowCoreTests COMMAND ClickFlowTests)

    # CFAS file format, preferences and blueprint engine tests (no UI needed).
    add_executable(ClickFlowBlueprintTests
        tests/test_blueprint.cpp
    )
    target_include_directories(ClickFlowBlueprintTests PRIVATE src)
    target_compile_definitions(ClickFlowBlueprintTests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(ClickFlowBlueprintTests PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
    endif()
    target_link_libraries(ClickFlowBlueprintTests PRIVATE clickflow_core)
    add_test(NAME ClickFlowBlueprintTests COMMAND ClickFlowBlueprintTests)

    # C API (ClickFlow.dll) tests: links against the shared library.
    add_executable(ClickFlowCapiTests
        tests/test_capi.cpp
    )
    target_compile_definitions(ClickFlowCapiTests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(ClickFlowCapiTests PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
    endif()
    target_link_libraries(ClickFlowCapiTests PRIVATE ClickFlowAPI)
    add_test(NAME ClickFlowCapiTests COMMAND ClickFlowCapiTests)

    # Interactive end-to-end test: uses SendInput against a real test window.
    add_executable(ClickFlowE2E
        tests/e2e_harness.cpp
    )
    target_include_directories(ClickFlowE2E PRIVATE src)
    target_compile_definitions(ClickFlowE2E PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    if(MSVC)
        target_compile_options(ClickFlowE2E PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
    endif()
    target_link_libraries(ClickFlowE2E PRIVATE clickflow_core)
    add_test(NAME ClickFlowE2ETest COMMAND ClickFlowE2E)

    # Generates the example .cfas documents in examples/.
    add_executable(ClickFlowMakeExamples
        tools/make_examples.cpp
    )
    target_include_directories(ClickFlowMakeExamples PRIVATE src)
    target_compile_definitions(ClickFlowMakeExamples PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(ClickFlowMakeExamples PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
    endif()
    target_link_libraries(ClickFlowMakeExamples PRIVATE clickflow_core)

    # Helper window used by tools/ui_smoke.ps1 to drive the real GUI application.
    add_executable(ClickFlowUiHost
        tests/ui_host.cpp
    )
    target_compile_definitions(ClickFlowUiHost PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    if(MSVC)
        target_compile_options(ClickFlowUiHost PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
    endif()
endif()
