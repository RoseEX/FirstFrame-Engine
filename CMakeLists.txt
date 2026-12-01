cmake_minimum_required(VERSION 3.25)
project(FirstFrame LANGUAGES CXX)

option(FIRSTFRAME_BUILD_DESKTOP "Build FirstFrame Studio and Runtime" ON)
option(FIRSTFRAME_ENABLE_LUA "Enable Lua gameplay scripts" ON)
include(CTest)
include(FetchContent)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
file(STRINGS VERSION FIRSTFRAME_VERSION LIMIT_COUNT 1)
set(FIRSTFRAME_DEMO_PROJECT "${CMAKE_CURRENT_SOURCE_DIR}/examples/rooftop-relay/rooftop-relay.ffproject")

function(firstframe_dependency name repository revision)
    FetchContent_Declare(${name} GIT_REPOSITORY "https://github.com/${repository}.git"
        GIT_TAG "${revision}")
endfunction()

firstframe_dependency(nlohmann_json nlohmann/json 55f93686c01528224f448c19128836e7df245f72)
FetchContent_MakeAvailable(nlohmann_json)

add_library(firstframe_core STATIC engine/core/version.cpp)
target_include_directories(firstframe_core PUBLIC engine)
target_compile_definitions(firstframe_core PRIVATE FIRSTFRAME_VERSION="${FIRSTFRAME_VERSION}")

add_library(firstframe_simulation STATIC engine/simulation/character.cpp engine/simulation/input.cpp engine/simulation/commands.cpp
    engine/simulation/match.cpp engine/simulation/combat.cpp engine/simulation/snapshot.cpp engine/simulation/script.cpp)
target_link_libraries(firstframe_simulation PUBLIC firstframe_core)

if(FIRSTFRAME_ENABLE_LUA)
    enable_language(C)
    include(cmake/lua.cmake)
    target_compile_definitions(firstframe_simulation PRIVATE FIRSTFRAME_ENABLE_LUA=1)
    target_link_libraries(firstframe_simulation PRIVATE firstframe_lua)
endif()

add_library(firstframe_project STATIC shared/project/project.cpp shared/project/characters_json.cpp
    shared/project/standards.cpp)
target_include_directories(firstframe_project PUBLIC shared)
target_link_libraries(firstframe_project PUBLIC firstframe_simulation PRIVATE nlohmann_json::nlohmann_json)

if(FIRSTFRAME_BUILD_DESKTOP)
    set(SDL_SHARED OFF)
    set(SDL_STATIC ON)
    set(SDL_TEST_LIBRARY OFF)
    set(SDL_INSTALL OFF)
    firstframe_dependency(SDL3 libsdl-org/SDL f00dc919ca35b9756316e86c4777392de442f9b2)
    firstframe_dependency(imgui ocornut/imgui b61e56346a92cfcaf1f43a545ca37b0b32239654)
    FetchContent_MakeAvailable(SDL3 imgui)

    add_library(firstframe_desktop STATIC engine/platform/desktop.cpp engine/platform/local_input.cpp
        engine/platform/sprites.cpp engine/platform/match_view.cpp engine/platform/match_audio.cpp)
    target_link_libraries(firstframe_desktop PUBLIC firstframe_project SDL3::SDL3)

    add_library(firstframe_imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
    target_include_directories(firstframe_imgui PUBLIC ${imgui_SOURCE_DIR})
    target_link_libraries(firstframe_imgui PUBLIC SDL3::SDL3)

    add_executable(FirstFrameStudio studio/application/main.cpp studio/application/studio_ui.cpp studio/editors/character_editor.cpp
        studio/editors/combat_editor.cpp studio/editors/standards_editor.cpp studio/project/demo.cpp)
    target_include_directories(FirstFrameStudio PRIVATE studio)
    target_link_libraries(FirstFrameStudio PRIVATE firstframe_desktop firstframe_imgui firstframe_project)
    add_executable(FirstFrameRuntime runtime/main.cpp)
    target_link_libraries(FirstFrameRuntime PRIVATE firstframe_desktop)
    add_dependencies(FirstFrameStudio FirstFrameRuntime)
    add_custom_command(TARGET FirstFrameStudio POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/branding/logo.png" "$<TARGET_FILE_DIR:FirstFrameStudio>/FirstFrameLogo.png"
        VERBATIM)
    if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # GNU ld would otherwise embed a different PE timestamp on every link.
        foreach(app FirstFrameStudio FirstFrameRuntime)
            target_link_options(${app} PRIVATE "$<$<CONFIG:Release>:LINKER:--no-insert-timestamp>")
        endforeach()
        get_filename_component(firstframe_compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(dependency libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
            if(EXISTS "${firstframe_compiler_bin}/${dependency}")
                add_custom_command(TARGET FirstFrameRuntime POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "${firstframe_compiler_bin}/${dependency}" "$<TARGET_FILE_DIR:FirstFrameRuntime>"
                    VERBATIM)
            endif()
        endforeach()
    endif()

    if(BUILD_TESTING)
        add_test(NAME studio_launch COMMAND FirstFrameStudio --smoke-test)
        add_test(NAME runtime_launch COMMAND FirstFrameRuntime --smoke-test)
        add_test(NAME runtime_rooftop_relay COMMAND FirstFrameRuntime --smoke-test "${FIRSTFRAME_DEMO_PROJECT}")
        add_test(NAME runtime_single_character_selection COMMAND "${CMAKE_COMMAND}"
            "-DRUNTIME=$<TARGET_FILE:FirstFrameRuntime>" "-DDEMO=${FIRSTFRAME_DEMO_PROJECT}"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/runtime-selection" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/runtime_selection.cmake")
        add_test(NAME runtime_exported_game COMMAND "${CMAKE_COMMAND}"
            "-DSTUDIO=$<TARGET_FILE:FirstFrameStudio>" "-DRUNTIME_NAME=$<TARGET_FILE_NAME:FirstFrameRuntime>"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/runtime-export" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/runtime_export.cmake")
    endif()
endif()

if(BUILD_TESTING)
    firstframe_dependency(Catch2 catchorg/Catch2 6ee0826dcae55ed1e06b2c5701981221e979e1e6)
    FetchContent_MakeAvailable(Catch2)
    add_executable(firstframe_tests tests/project_tests.cpp tests/simulation_tests.cpp tests/commands_tests.cpp
        tests/combat_tests.cpp tests/advanced_combat_tests.cpp tests/script_tests.cpp tests/custom_gameplay_tests.cpp)
    if(FIRSTFRAME_ENABLE_LUA)
        target_compile_definitions(firstframe_tests PRIVATE FIRSTFRAME_TEST_LUA=1)
    endif()
    target_link_libraries(firstframe_tests PRIVATE firstframe_project firstframe_core Catch2::Catch2WithMain)
    target_compile_definitions(firstframe_tests PRIVATE FIRSTFRAME_EXPECTED_VERSION="${FIRSTFRAME_VERSION}"
        FIRSTFRAME_DEMO_PROJECT="${FIRSTFRAME_DEMO_PROJECT}")
    include(${catch2_SOURCE_DIR}/extras/Catch.cmake)
    catch_discover_tests(firstframe_tests)
    if(FIRSTFRAME_BUILD_DESKTOP)
        add_executable(firstframe_input_tests tests/local_input_tests.cpp)
        target_link_libraries(firstframe_input_tests PRIVATE firstframe_desktop Catch2::Catch2WithMain)
        catch_discover_tests(firstframe_input_tests)
    endif()
endif()
