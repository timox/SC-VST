set(SC_SOURCE_ROOT "" CACHE PATH "SuperCollider 3.14.1 source tree")
set(SC_BUILD_ROOT "" CACHE PATH "SuperCollider 3.14.1 static MSVC build tree")
function(scfx_link_direct_engine target)
    if(NOT EXISTS "${SC_SOURCE_ROOT}/server/scsynth/SC_World.cpp" OR NOT EXISTS "${SC_BUILD_ROOT}/CMakeCache.txt")
        message(FATAL_ERROR "Set SC_SOURCE_ROOT and SC_BUILD_ROOT to the SuperCollider source and build directories.")
    endif()
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/Engine.cpp")
    target_include_directories(${target} PRIVATE
        "${SC_SOURCE_ROOT}/include/common" "${SC_SOURCE_ROOT}/include/plugin_interface"
        "${SC_SOURCE_ROOT}/include/server" "${SC_SOURCE_ROOT}/server/scsynth"
        "${SC_SOURCE_ROOT}/common" "${SC_SOURCE_ROOT}/external_libraries/boost"
        "${SC_SOURCE_ROOT}/external_libraries/TLSF-2.4.6/src")
    target_compile_definitions(${target} PRIVATE SC_MEMORY_ALIGNMENT=32 BOOST_ALL_NO_LIB)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(${target} PRIVATE NO_LIBSNDFILE SC_FFT_GREEN)
        target_link_libraries(${target} PRIVATE
            "${SC_BUILD_ROOT}/server/scsynth/libscsynth.a"
            "${SC_BUILD_ROOT}/external_libraries/libtlsf.a"
            "${SC_BUILD_ROOT}/external_libraries/portaudio/portaudio_submodule/libportaudio.a")
        return()
    endif()
    target_link_libraries(${target} PRIVATE
        "${SC_BUILD_ROOT}/server/scsynth/$<CONFIG>/libscsynth.lib"
        "${SC_BUILD_ROOT}/external_libraries/$<CONFIG>/tlsf.lib"
        "${SC_BUILD_ROOT}/external_libraries/portaudio/portaudio_submodule/$<CONFIG>/portaudio.lib"
        dsound uuid setupapi wsock32 ws2_32 winmm)
endfunction()
