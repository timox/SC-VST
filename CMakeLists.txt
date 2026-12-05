cmake_minimum_required(VERSION 3.25)
project(TimoxScFx VERSION 1.0.0 LANGUAGES CXX)
enable_testing()
add_executable(scfx_state_test test/PresetTest.cpp)
target_compile_features(scfx_state_test PRIVATE cxx_std_17)
add_test(NAME scfx_state COMMAND scfx_state_test)
set(VST3_SDK_ROOT "" CACHE PATH "Steinberg VST3 SDK checkout")
if(NOT VST3_SDK_ROOT)
    return()
endif()
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "")
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "")
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "")
add_subdirectory("${VST3_SDK_ROOT}" sdk-build)
set(public_sdk_SOURCE_DIR "${VST3_SDK_ROOT}/public.sdk")
smtg_add_vst3plugin(TimoxScFx PACKAGE_NAME "TimoxVasio SC FX" SOURCES_LIST
    vst3/controller.cpp vst3/processor.cpp vst3/factory.cpp vst3/editor.rc
    session/Runtime.cpp transport/audio_transport.cpp
    "${public_sdk_SOURCE_DIR}/source/main/dllmain.cpp")
target_include_directories(TimoxScFx PRIVATE transport)
target_compile_definitions(TimoxScFx PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(TimoxScFx PRIVATE sdk ole32 ws2_32 shell32 comctl32)
target_compile_features(TimoxScFx PRIVATE cxx_std_17)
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
scfx_resources(TimoxScFx session/SystemOverwrites
    session/SystemOverwrites/SessionStartup.sc)
add_executable(scfx_editor_test test/EditorTest.cpp)
target_link_libraries(scfx_editor_test PRIVATE sdk_hosting)
add_test(NAME scfx_router COMMAND powershell.exe -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/test/RouterTest.ps1")
add_test(NAME scfx_editor COMMAND scfx_editor_test "$<TARGET_FILE:TimoxScFx>")

option(SCFX_BUILD_DIRECT "Build the embedded SuperCollider edition" OFF)
if(SCFX_BUILD_DIRECT)
    include(direct/engine.cmake)
    set(PROJECT_VERSION 1.1.4)
    smtg_add_vst3plugin(TimoxScFxDirect PACKAGE_NAME "Timox SC FX Direct" SOURCES_LIST
        vst3/controller.cpp vst3/processor.cpp vst3/factory.cpp vst3/editor.rc direct/Runtime.cpp
        "${public_sdk_SOURCE_DIR}/source/main/dllmain.cpp")
    target_compile_definitions(TimoxScFxDirect PRIVATE SCFX_DIRECT NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_definitions(TimoxScFxDirect PRIVATE SCFX_VERSION="${PROJECT_VERSION}")
    target_compile_options(TimoxScFxDirect PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>")
    target_compile_features(TimoxScFxDirect PRIVATE cxx_std_17)
    target_link_libraries(TimoxScFxDirect PRIVATE sdk ole32 shell32 comctl32)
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
    add_test(NAME scfx_direct_editor COMMAND scfx_direct_editor_test "$<TARGET_FILE:TimoxScFxDirect>")
endif()

add_executable(scfx_router_peer EXCLUDE_FROM_ALL test/RouterPeer.cpp transport/audio_transport.cpp)
target_include_directories(scfx_router_peer PRIVATE transport)
target_compile_definitions(scfx_router_peer PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_features(scfx_router_peer PRIVATE cxx_std_17)
