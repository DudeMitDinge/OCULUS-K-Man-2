smtg_add_vst3plugin(OCULUSKMan2 PACKAGE_NAME "OCULUSKMan2"
    SOURCES_LIST source/plugin/Factory.cpp source/plugin/Processor.cpp source/plugin/Controller.cpp)
target_link_libraries(OCULUSKMan2 PRIVATE kman2_dsp sdk)
set(KMAN2_JSON_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../kman/external/json" CACHE PATH "nlohmann/json root")
enable_language(RC)
set(KMAN2_WEBVIEW2_ROOT "${CMAKE_BINARY_DIR}/webview2" CACHE PATH "Extracted Microsoft.Web.WebView2 NuGet")
if(NOT EXISTS "${KMAN2_WEBVIEW2_ROOT}/build/native/include/WebView2.h")
    message(FATAL_ERROR "Extract Microsoft.Web.WebView2 1.0.3537.50 into ${KMAN2_WEBVIEW2_ROOT} (BUILD.txt)")
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB editor_src CONFIGURE_DEPENDS Entwurf/src/* source/presets/*.okick source/presets/*.okick2 source/presets/Factory.json)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/editor.rc" "${CMAKE_CURRENT_BINARY_DIR}/editor.html"
    COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/pack_editor.py" "${CMAKE_CURRENT_BINARY_DIR}" "${PROJECT_VERSION}"
    DEPENDS CMakeLists.txt tools/pack_editor.py Entwurf/build.py ${editor_src} source/plugin/Native.js source/dsp/reference/NoiseGainTable.cpp source/dsp/NoiseDesign.inc
    VERBATIM)
target_sources(OCULUSKMan2 PRIVATE source/plugin/EditorState.cpp source/plugin/Editor.cpp source/plugin/PresetFiles.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/editor.rc")
target_include_directories(OCULUSKMan2 SYSTEM PRIVATE "${KMAN2_WEBVIEW2_ROOT}/build/native/include")
target_link_libraries(OCULUSKMan2 PRIVATE "${KMAN2_WEBVIEW2_ROOT}/build/native/x64/WebView2LoaderStatic.lib"
    shlwapi ole32 oleaut32 user32 uuid comdlg32 shell32 comctl32 version advapi32)
set(license_dir "$<TARGET_FILE_DIR:OCULUSKMan2>/../Resources")
add_custom_command(TARGET OCULUSKMan2 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${license_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${KMAN2_WEBVIEW2_ROOT}/LICENSE.txt" "${license_dir}/WebView2-LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${KMAN2_WEBVIEW2_ROOT}/NOTICE.txt" "${license_dir}/WebView2-NOTICE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${KMAN2_JSON_ROOT}/LICENSE.MIT" "${license_dir}/json-LICENSE.MIT"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/source/plugin/LICENSE-SDK.txt" "${license_dir}/VST3-LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" "${license_dir}/LICENSE.txt"
    VERBATIM)
target_include_directories(OCULUSKMan2 SYSTEM PRIVATE "${KMAN2_JSON_ROOT}/single_include")
target_link_libraries(OCULUSKMan2 PRIVATE crypt32)
target_compile_definitions(OCULUSKMan2 PRIVATE KMAN2_VERSION="${PROJECT_VERSION}")
kman2_compile(OCULUSKMan2)

# The Windows SDK helper normally forces /Zi even for an embedded-debug build.
if(MSVC AND CMAKE_MSVC_DEBUG_INFORMATION_FORMAT STREQUAL "Embedded")
    get_target_property(kman_options OCULUSKMan2 COMPILE_OPTIONS)
    list(FILTER kman_options EXCLUDE REGEX "/Zi>")
    set_property(TARGET OCULUSKMan2 PROPERTY COMPILE_OPTIONS "${kman_options}")
    set_property(TARGET OCULUSKMan2 PROPERTY LINK_FLAGS_RELEASE "")
endif()

if(BUILD_TESTING AND WIN32)
    add_executable(kman2_host tests/host.cpp
        "${KMAN2_SDK_ROOT}/public.sdk/source/common/memorystream.cpp")
    target_include_directories(kman2_host PRIVATE source/plugin)
    target_link_libraries(kman2_host PRIVATE sdk_hosting ole32 user32)
    kman2_compile(kman2_host)
    add_dependencies(kman2_host OCULUSKMan2)
    add_executable(kman2_export tests/export.cpp source/plugin/EditorState.cpp
        "${KMAN2_SDK_ROOT}/public.sdk/source/common/memorystream.cpp")
    target_include_directories(kman2_export PRIVATE source/plugin)
    target_include_directories(kman2_export SYSTEM PRIVATE "${KMAN2_JSON_ROOT}/single_include")
    target_link_libraries(kman2_export PRIVATE kman2_dsp sdk crypt32 ole32 shell32 uuid)
    kman2_compile(kman2_export)
    add_dependencies(kman2_host kman2_export)
    add_test(NAME vst3_audio COMMAND kman2_host "$<TARGET_FILE:OCULUSKMan2>"
        "${CMAKE_CURRENT_SOURCE_DIR}/Referenz/KICK3-44100-MIDI48-V91.wav")
endif()
