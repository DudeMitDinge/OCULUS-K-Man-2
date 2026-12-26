# SPDX-License-Identifier: AGPL-3.0-only
set(KMAN2_AU_SDK "${CMAKE_SOURCE_DIR}/build-apple-sdk" CACHE PATH "Apple AudioUnitSDK")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB inputs CONFIGURE_DEPENDS Entwurf/src/* source/presets/*)
add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/editor.html"
    COMMAND Python3::Interpreter -B "${CMAKE_SOURCE_DIR}/tools/pack_editor.py" "${CMAKE_BINARY_DIR}" "${PROJECT_VERSION}"
    DEPENDS tools/pack_editor.py Entwurf/build.py ${inputs} source/plugin/Native.js
        source/dsp/reference/NoiseGainTable.cpp source/dsp/NoiseDesign.inc
    VERBATIM)
add_custom_target(editor_page ALL DEPENDS "${CMAKE_BINARY_DIR}/editor.html")

set(sdk_source "${KMAN2_SDK_ROOT}/public.sdk/source")
set(frameworks "-framework Cocoa" "-framework WebKit" "-framework UniformTypeIdentifiers" "-framework AudioToolbox"
    "-framework CoreAudio" "-framework CoreMIDI" "-framework AudioUnit" "-framework CoreFoundation")
file(GLOB audio_unit_sources CONFIGURE_DEPENDS "${KMAN2_AU_SDK}/src/AudioUnitSDK/*.cpp")
add_library(apple_au STATIC ${audio_unit_sources})
target_include_directories(apple_au SYSTEM PUBLIC "${KMAN2_AU_SDK}/include")
target_compile_features(apple_au PRIVATE cxx_std_23)
set_target_properties(apple_au PROPERTIES CXX_VISIBILITY_PRESET hidden)

add_library(KManVST MODULE source/plugin/Factory.cpp "${sdk_source}/main/macmain.cpp")
add_library(KManAU MODULE macos/AudioUnit.mm "${sdk_source}/common/memorystream.cpp")
target_compile_definitions(KManAU PRIVATE KMAN2_AUDIOUNIT=1)
target_link_libraries(KManAU PRIVATE apple_au sdk_hosting)
add_executable(KManCheck macos/Check.mm "${sdk_source}/common/memorystream.cpp"
    "${sdk_source}/vst/hosting/module_mac.mm")
target_link_libraries(KManCheck PRIVATE sdk_hosting kman2_dsp)
foreach(target KManVST KManAU KManCheck)
    if(NOT target STREQUAL "KManCheck")
        target_sources(${target} PRIVATE source/plugin/Processor.cpp source/plugin/Controller.cpp
            source/plugin/EditorState.cpp source/plugin/PresetFiles.cpp macos/Codec.mm macos/Editor.mm)
        target_link_libraries(${target} PRIVATE sdk kman2_dsp)
        add_dependencies(${target} editor_page)
    endif()
    target_link_libraries(${target} PRIVATE ${frameworks})
    target_include_directories(${target} PRIVATE source source/plugin macos)
    target_include_directories(${target} SYSTEM PRIVATE external/json/single_include)
    target_compile_definitions(${target} PRIVATE KMAN2_VERSION="${PROJECT_VERSION}" RELEASE=1)
    target_compile_options(${target} PRIVATE -ffp-contract=off -fvisibility=hidden -fvisibility-inlines-hidden
        "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
    set_target_properties(${target} PROPERTIES CXX_STANDARD 23 OBJCXX_STANDARD 23
        CXX_STANDARD_REQUIRED YES OBJCXX_STANDARD_REQUIRED YES PREFIX "" SUFFIX ""
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/products"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/products")
endforeach()
file(WRITE "${CMAKE_BINARY_DIR}/version.txt" "${PROJECT_VERSION}\n")
