cmake_minimum_required(VERSION 3.25)
project(OCULUSKMan2 VERSION 1.0.2 LANGUAGES CXX)

function(kman2_compile target)
    target_compile_features(${target} PUBLIC cxx_std_20)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /fp:precise)
        target_compile_definitions(${target} PRIVATE NOMINMAX)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    endif()
endfunction()

add_library(kman2_dsp STATIC
    source/dsp/Patch.cpp
    source/dsp/Body.cpp
    source/dsp/Resample.cpp
    source/dsp/Engine.cpp
    source/dsp/reference/NoiseGainTable.cpp)
target_include_directories(kman2_dsp PUBLIC source)
set_target_properties(kman2_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
kman2_compile(kman2_dsp)

add_executable(kman2_render tools/render.cpp)
target_link_libraries(kman2_render PRIVATE kman2_dsp)
kman2_compile(kman2_render)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/audio.cpp")
    option(BUILD_TESTING "Local regression tests" OFF)
endif()
include(CTest)
if(BUILD_TESTING)
    add_executable(kman2_tests tests/audio.cpp)
    target_link_libraries(kman2_tests PRIVATE kman2_dsp)
    kman2_compile(kman2_tests)
    add_test(NAME core COMMAND kman2_tests "${CMAKE_CURRENT_SOURCE_DIR}/Referenz/KICK3-44100-MIDI48-V91.wav")
endif()

set(KMAN2_SDK_ROOT "" CACHE PATH "Optional local Steinberg VST3 SDK directory")
if(KMAN2_SDK_ROOT)
    enable_language(C)
    set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
    set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
    set(SMTG_CREATE_MODULE_INFO ON CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SMTG_CXX_STANDARD "20" CACHE STRING "" FORCE)
    set(vst3sdk_SOURCE_DIR "${KMAN2_SDK_ROOT}")
    add_subdirectory("${KMAN2_SDK_ROOT}" "${PROJECT_BINARY_DIR}/sdk" EXCLUDE_FROM_ALL)
    smtg_enable_vst3_sdk()
    include(source/plugin/Plugin.cmake)
endif()
