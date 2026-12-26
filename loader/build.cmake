# One VST3 effect in its own process, placed on TimoxVasio streams (Windows).
add_executable(scfx_loader WIN32 loader/main.cpp "${sc_hosting}/module_win32.cpp" "${sc_hosting}/plugprovider.cpp"
    "${VST3_SDK_ROOT}/public.sdk/source/common/memorystream.cpp")
set_target_properties(scfx_loader PROPERTIES OUTPUT_NAME timoxvasio-sc-loader
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/loader/$<CONFIG>")
target_compile_features(scfx_loader PRIVATE cxx_std_17)
target_compile_definitions(scfx_loader PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(scfx_loader PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8;/bigobj>")
target_link_libraries(scfx_loader PRIVATE sdk_hosting TimoxVasio::Client avrt comctl32 gdi32 user32 shell32 ole32 uuid ws2_32 advapi32)
if(MINGW)
    target_link_options(scfx_loader PRIVATE -municode -static)
endif()

smtg_add_vst3plugin(ScfxLoaderEffect PACKAGE_NAME "Loader Test Effect" SOURCES_LIST test/LoaderEffect.cpp
    "${VST3_SDK_ROOT}/public.sdk/source/vst/vstsinglecomponenteffect.cpp"
    "${VST3_SDK_ROOT}/public.sdk/source/main/dllmain.cpp")
target_compile_features(ScfxLoaderEffect PRIVATE cxx_std_17)
target_link_libraries(ScfxLoaderEffect PRIVATE sdk)
add_executable(scfx_loader_test test/LoaderTest.cpp)
target_compile_features(scfx_loader_test PRIVATE cxx_std_17)
target_link_libraries(scfx_loader_test PRIVATE TimoxVasio::Client user32 shell32 ole32 uuid)
if(MINGW)
    target_link_options(scfx_loader_test PRIVATE -municode -static)
    target_link_options(ScfxLoaderEffect PRIVATE -static)
endif()
add_dependencies(scfx_loader_test scfx_loader ScfxLoaderEffect)
add_test(NAME scfx_loader COMMAND scfx_loader_test "$<TARGET_FILE:scfx_loader>" "$<TARGET_FILE:ScfxLoaderEffect>")
set_tests_properties(scfx_loader PROPERTIES TIMEOUT 180)
