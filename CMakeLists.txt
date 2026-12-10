cmake_minimum_required(VERSION 3.25)
project(TimoxScFx VERSION 1.2.4 LANGUAGES CXX)
enable_testing()
add_executable(scfx_state_test test/PresetTest.cpp)
target_compile_features(scfx_state_test PRIVATE cxx_std_17)
add_test(NAME scfx_state COMMAND scfx_state_test)
# TimoxVasio relay: routing logic and API client run on any platform (the API test hosts a fake engine).
find_package(Threads REQUIRED)
add_executable(scfx_relay_routing_test test/RelayRoutingTest.cpp)
target_compile_features(scfx_relay_routing_test PRIVATE cxx_std_17)
add_test(NAME scfx_relay_routing COMMAND scfx_relay_routing_test)
add_executable(scfx_relay_api_test test/RelayApiTest.cpp)
target_compile_features(scfx_relay_api_test PRIVATE cxx_std_17)
target_link_libraries(scfx_relay_api_test PRIVATE Threads::Threads)
if(WIN32)
    target_compile_definitions(scfx_relay_api_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
    target_link_libraries(scfx_relay_api_test PRIVATE ws2_32)
endif()
add_test(NAME scfx_relay_api COMMAND scfx_relay_api_test)
# TimoxVasio SC FX latency probe, OUT -> ... -> IN (Direct does not use TimoxVasio).
add_executable(scfx_latency_probe_test test/LatencyProbeTest.cpp)
target_compile_features(scfx_latency_probe_test PRIVATE cxx_std_17)
add_test(NAME scfx_latency_probe COMMAND scfx_latency_probe_test)
add_executable(scfx_engine_check_test test/EngineCheckTest.cpp)
target_compile_features(scfx_engine_check_test PRIVATE cxx_std_17)
add_test(NAME scfx_engine_check COMMAND scfx_engine_check_test)
add_executable(scfx_declarations_test test/DeclarationsTest.cpp)
target_compile_features(scfx_declarations_test PRIVATE cxx_std_17)
add_test(NAME scfx_declarations COMMAND scfx_declarations_test)
add_executable(scfx_vasio_overview_test test/VasioOverviewTest.cpp)
target_compile_features(scfx_vasio_overview_test PRIVATE cxx_std_17)
add_test(NAME scfx_vasio_overview COMMAND scfx_vasio_overview_test)
add_executable(scfx_preset_names_test test/PresetNamesTest.cpp)
target_compile_features(scfx_preset_names_test PRIVATE cxx_std_17)
add_test(NAME scfx_preset_names COMMAND scfx_preset_names_test)
add_executable(scfx_language_test test/LanguageTest.cpp)
target_compile_features(scfx_language_test PRIVATE cxx_std_17)
target_compile_options(scfx_language_test PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
add_test(NAME scfx_language COMMAND scfx_language_test)
set(VST3_SDK_ROOT "" CACHE PATH "Steinberg VST3 SDK checkout")
if(NOT VST3_SDK_ROOT)
    return()
endif()
# Shared transport comes from one pinned TimoxVasio SDK revision, never a private copy.
include(FetchContent)
FetchContent_Declare(timoxvasio
    GIT_REPOSITORY https://github.com/timox/TimoxVasio.git
    GIT_TAG cd871d3c3c0b92a2797d1d8f74adb89c5f0ac9ba
    SOURCE_SUBDIR sdk/client)
FetchContent_MakeAvailable(timoxvasio)

set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "")
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "")
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "")
add_subdirectory("${VST3_SDK_ROOT}" sdk-build)
set(public_sdk_SOURCE_DIR "${VST3_SDK_ROOT}/public.sdk")
# Both editions embed the SuperCollider engine; TimoxVasio SC FX adds the TimoxVasio client around it.
include(direct/engine.cmake)
smtg_add_vst3plugin(TimoxScFx PACKAGE_NAME "TimoxVasio SC FX" SOURCES_LIST
    vst3/controller.cpp vst3/processor.cpp vst3/factory.cpp vst3/editor.rc
    direct/Runtime.cpp session/Bridge.cpp
    "${public_sdk_SOURCE_DIR}/source/main/dllmain.cpp")
target_link_libraries(TimoxScFx PRIVATE TimoxVasio::Client)
target_compile_definitions(TimoxScFx PRIVATE SCFX_VERSION="${PROJECT_VERSION}" NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(TimoxScFx PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>")
target_link_libraries(TimoxScFx PRIVATE sdk ole32 ws2_32 shell32 comctl32 winhttp uxtheme)
target_compile_features(TimoxScFx PRIVATE cxx_std_17)
scfx_link_direct_engine(TimoxScFx)
if(WIN32 AND NOT CMAKE_CONFIGURATION_TYPES)
    set(scfx_binary_dir "${CMAKE_BINARY_DIR}/VST3/${CMAKE_BUILD_TYPE}/TimoxVasio SC FX.vst3/Contents/x86_64-win")
    set_target_properties(TimoxScFx PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${scfx_binary_dir}"
        RUNTIME_OUTPUT_DIRECTORY "${scfx_binary_dir}")
endif()
# Quote bundle paths with spaces for MSBuild as well as Ninja.
function(scfx_resources target directory)
    set(destination "$<TARGET_FILE_DIR:${target}>/../Resources/${directory}")
    set(files ${ARGN})
    list(TRANSFORM files PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${files})
    target_sources(${target} PRIVATE ${files})
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${destination}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${files} "${destination}" VERBATIM)
endfunction()
scfx_resources(TimoxScFx session
    session/runtime.ps1 session/router.ps1 session/session.ps1 session/fx.scd)
# Native TimoxVasio client of each instance, shipped next to the session scripts it replaces.
add_executable(scfx_relay relay/main.cpp)
set_target_properties(scfx_relay PROPERTIES OUTPUT_NAME scfx-relay)
target_compile_definitions(scfx_relay PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00 UNICODE _UNICODE)
target_compile_options(scfx_relay PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
target_compile_features(scfx_relay PRIVATE cxx_std_17)
target_link_libraries(scfx_relay PRIVATE ws2_32 ole32 shell32 uuid)
add_dependencies(TimoxScFx scfx_relay)
add_custom_command(TARGET TimoxScFx POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:TimoxScFx>/../Resources/session"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:scfx_relay>" "$<TARGET_FILE_DIR:TimoxScFx>/../Resources/session/" VERBATIM)
scfx_resources(TimoxScFx session/SystemOverwrites
    session/SystemOverwrites/SessionStartup.sc)
scfx_resources(TimoxScFx direct direct/compile.scd)
scfx_resources(TimoxScFx direct/SystemOverwrites
    session/SystemOverwrites/SessionStartup.sc)
add_executable(scfx_editor_test test/EditorTest.cpp)
target_link_libraries(scfx_editor_test PRIVATE sdk_hosting)
target_compile_options(scfx_editor_test PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
add_test(NAME scfx_router COMMAND powershell.exe -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/test/RouterTest.ps1")
add_test(NAME scfx_editor COMMAND scfx_editor_test "$<TARGET_FILE:TimoxScFx>")

option(SCFX_BUILD_DIRECT "Build the embedded SuperCollider edition" OFF)
if(SCFX_BUILD_DIRECT)
    smtg_add_vst3plugin(TimoxScFxDirect PACKAGE_NAME "Timox SC FX Direct" SOURCES_LIST
        vst3/controller.cpp vst3/processor.cpp vst3/factory.cpp vst3/editor.rc direct/Runtime.cpp
        "${public_sdk_SOURCE_DIR}/source/main/dllmain.cpp")
    target_compile_definitions(TimoxScFxDirect PRIVATE SCFX_DIRECT NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_definitions(TimoxScFxDirect PRIVATE SCFX_VERSION="${PROJECT_VERSION}")
    target_compile_options(TimoxScFxDirect PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>")
    target_compile_features(TimoxScFxDirect PRIVATE cxx_std_17)
    target_link_libraries(TimoxScFxDirect PRIVATE sdk ole32 shell32 comctl32 uxtheme)
    scfx_link_direct_engine(TimoxScFxDirect)
    if(WIN32 AND NOT CMAKE_CONFIGURATION_TYPES)
        set(direct_dir "${CMAKE_BINARY_DIR}/VST3/${CMAKE_BUILD_TYPE}/Timox SC FX Direct.vst3/Contents/x86_64-win")
        set_target_properties(TimoxScFxDirect PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${direct_dir}"
            RUNTIME_OUTPUT_DIRECTORY "${direct_dir}")
    endif()
    scfx_resources(TimoxScFxDirect direct direct/compile.scd)
    scfx_resources(TimoxScFxDirect direct/SystemOverwrites
        session/SystemOverwrites/SessionStartup.sc)
    add_executable(scfx_direct_editor_test test/EditorTest.cpp)
    target_compile_definitions(scfx_direct_editor_test PRIVATE SCFX_DIRECT)
    target_link_libraries(scfx_direct_editor_test PRIVATE sdk_hosting)
    target_compile_options(scfx_direct_editor_test PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
    add_test(NAME scfx_direct_editor COMMAND scfx_direct_editor_test "$<TARGET_FILE:TimoxScFxDirect>")
endif()

add_executable(scfx_router_peer EXCLUDE_FROM_ALL test/RouterPeer.cpp)
target_link_libraries(scfx_router_peer PRIVATE TimoxVasio::Client)
target_compile_definitions(scfx_router_peer PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_features(scfx_router_peer PRIVATE cxx_std_17)
