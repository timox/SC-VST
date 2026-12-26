# Native Direct. No TimoxVasio client, external server or JACK transport.
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "")
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "")
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "")
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "")
add_subdirectory("${VST3_SDK_ROOT}" sdk-build)
include(direct/engine.cmake)
find_library(X11_LIBRARY X11 REQUIRED)
smtg_add_vst3plugin(TimoxScFxDirect PACKAGE_NAME "Timox SC FX Direct" SOURCES_LIST
    vst3/controller.cpp vst3/processor.cpp vst3/factory.cpp direct/Runtime.cpp
    "${VST3_SDK_ROOT}/public.sdk/source/main/linuxmain.cpp")
target_compile_definitions(TimoxScFxDirect PRIVATE SCFX_DIRECT SCFX_VERSION="${PROJECT_VERSION}")
target_compile_features(TimoxScFxDirect PRIVATE cxx_std_17)
target_link_libraries(TimoxScFxDirect PRIVATE sdk "${X11_LIBRARY}" Threads::Threads ${CMAKE_DL_LIBS})
target_link_options(TimoxScFxDirect PRIVATE -Wl,--no-undefined -Wl,--exclude-libs,ALL)
scfx_link_direct_engine(TimoxScFxDirect)
add_executable(scfx_export linux/export.cpp)
target_compile_features(scfx_export PRIVATE cxx_std_17)
find_library(CAIRO_LIBRARY cairo REQUIRED)
include(analyzer/build.cmake)
target_link_libraries(TimoxScFxDirect PRIVATE "${CAIRO_LIBRARY}")
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(scfx_resources_dir "$<TARGET_FILE_DIR:TimoxScFxDirect>/../Resources")
add_custom_target(scfx_linux_bundle ALL
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/linux/bank.py"
        "${scfx_resources_dir}/Bank" "$<TARGET_FILE:scfx_export>"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${SC_BUILD_ROOT}/scfx-plugins" "${scfx_resources_dir}/plugins"
    DEPENDS TimoxScFxDirect scfx_export VERBATIM)
add_executable(scfx_linux_audio test/LinuxAudio.cpp)
target_compile_definitions(scfx_linux_audio PRIVATE SCFX_DIRECT)
target_link_libraries(scfx_linux_audio PRIVATE sdk_hosting ${CMAKE_DL_LIBS})
add_test(NAME scfx_linux_audio COMMAND scfx_linux_audio "$<TARGET_FILE:TimoxScFxDirect>")
add_executable(scfx_linux_editor test/LinuxEditor.cpp)
target_compile_definitions(scfx_linux_editor PRIVATE SCFX_DIRECT)
target_link_libraries(scfx_linux_editor PRIVATE sdk_hosting "${X11_LIBRARY}" ${CMAKE_DL_LIBS})
add_test(NAME scfx_linux_editor COMMAND scfx_linux_editor "$<TARGET_FILE:TimoxScFxDirect>")
set_tests_properties(scfx_linux_editor PROPERTIES SKIP_RETURN_CODE 77)
