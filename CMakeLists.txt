cmake_minimum_required(VERSION 3.22)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
endif()

project(NAMEvo VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  add_compile_options(/MP)
endif()

option(NAMEVO_WERROR "Treat warnings as errors in NAM Evo targets" OFF)
option(NAMEVO_BUILD_PLUGIN "Build JUCE VST3, CLAP, and Standalone plugin targets" ON)
option(NAMEVO_BUILD_CLAP "Build CLAP plugin target via clap-juce-extensions" ON)
option(NAMEVO_BUILD_TESTS "Build automated unit tests" ON)
option(NAMEVO_BUILD_SNAPSHOT_TOOL "Build optional UI screenshot generator tool" OFF)

include(FetchContent)

# -------------------------------------------------------------------------------------------------
# Dependency 1: namturbo (local sibling checkout if present, otherwise FetchContent pinned v1.5.0)
# -------------------------------------------------------------------------------------------------
set(NAMTURBO_DIR "" CACHE PATH "Optional path to a local nam-turbo-runtime checkout")
if(NOT NAMTURBO_DIR AND EXISTS "${CMAKE_CURRENT_LIST_DIR}/../nam-turbo-runtime/CMakeLists.txt")
  set(NAMTURBO_DIR "${CMAKE_CURRENT_LIST_DIR}/../nam-turbo-runtime")
elseif(NOT NAMTURBO_DIR AND EXISTS "${CMAKE_CURRENT_LIST_DIR}/../nam-runtime-x86-turbo/CMakeLists.txt")
  set(NAMTURBO_DIR "${CMAKE_CURRENT_LIST_DIR}/../nam-runtime-x86-turbo")
endif()

if(NAMTURBO_DIR)
  message(STATUS "NAM Evo: using local namturbo at ${NAMTURBO_DIR}")
  add_subdirectory("${NAMTURBO_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/_deps/namturbo-build" EXCLUDE_FROM_ALL)
else()
  message(STATUS "NAM Evo: fetching namturbo v1.5.0 via FetchContent")
  FetchContent_Declare(
    namturbo
    GIT_REPOSITORY https://github.com/MihirShrivastav/nam-turbo-runtime.git
    GIT_TAG v1.5.0
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(namturbo)
endif()

# -------------------------------------------------------------------------------------------------
# Dependency 2: JUCE (local checkout if present, otherwise FetchContent pinned 9.0.4)
# -------------------------------------------------------------------------------------------------
if(NAMEVO_BUILD_PLUGIN)
  set(JUCE_DIR "" CACHE PATH "Optional path to a local JUCE checkout")
  if(NOT JUCE_DIR AND EXISTS "${CMAKE_CURRENT_LIST_DIR}/../VST Plugins/JUCE/CMakeLists.txt")
    set(JUCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../VST Plugins/JUCE")
  endif()

  if(JUCE_DIR)
    message(STATUS "NAM Evo: using local JUCE at ${JUCE_DIR}")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/_deps/juce-build" EXCLUDE_FROM_ALL)
  else()
    message(STATUS "NAM Evo: fetching JUCE 9.0.4 via FetchContent")
    FetchContent_Declare(
      JUCE
      GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
      GIT_TAG 9.0.4
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)
  endif()

  if(NAMEVO_BUILD_CLAP)
    set(CLAP_JUCE_EXTENSIONS_DIR "" CACHE PATH "Optional path to a local clap-juce-extensions checkout")
    if(CLAP_JUCE_EXTENSIONS_DIR)
      message(STATUS "NAM Evo: using local clap-juce-extensions at ${CLAP_JUCE_EXTENSIONS_DIR}")
      add_subdirectory("${CLAP_JUCE_EXTENSIONS_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/_deps/clap-juce-extensions-build" EXCLUDE_FROM_ALL)
    else()
      message(STATUS "NAM Evo: fetching clap-juce-extensions via FetchContent")
      FetchContent_Declare(
        clap-juce-extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG main
      )
      FetchContent_MakeAvailable(clap-juce-extensions)
    endif()
  endif()
endif()

# Helper to apply consistent strict warning flags to our own targets (not third-party deps)
function(namevo_apply_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8 /FS)
    if(NAMEVO_WERROR)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
    if(NAMEVO_WERROR)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
endfunction()

# Helper to apply strict warnings ONLY to our own source files on JUCE targets
# (so JUCE's vendored C/C++ libraries like opusfile/libwebp/harfbuzz don't inherit -Werror).
function(namevo_apply_source_warnings)
  set(flags "")
  if(MSVC)
    list(APPEND flags /W4 /utf-8 /FS)
    if(NAMEVO_WERROR)
      list(APPEND flags /WX)
    endif()
  else()
    list(APPEND flags -Wall -Wextra)
    if(NAMEVO_WERROR)
      list(APPEND flags -Werror)
    endif()
  endif()
  set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "${flags}")
endfunction()

# -------------------------------------------------------------------------------------------------
# Core DSP Engine (100% JUCE-free C++20)
# -------------------------------------------------------------------------------------------------
add_library(nam_evo_core STATIC
  Source/core/Version.h
  Source/core/Types.h
  Source/core/SpscQueue.h
  Source/core/Biquad.h
  Source/core/DelayLine.h
  Source/core/Fft.h
  Source/core/WavLoader.h
  Source/core/WavLoader.cpp
  Source/core/IrConvolver.h
  Source/core/IrConvolver.cpp
  Source/core/IrBlock.h
  Source/core/IrBlock.cpp
  Source/core/NamBlock.h
  Source/core/NamBlock.cpp
  Source/core/PhaseAligner.h
  Source/core/PhaseAligner.cpp
  Source/core/SignalGraph.h
  Source/core/SignalGraph.cpp
  Source/core/Metering.h
  Source/core/Metering.cpp
  Source/core/Calibration.h
  Source/core/Calibration.cpp
  Source/core/NoiseGate.h
  Source/core/NoiseGate.cpp
  Source/core/SafetyLimiter.h
  Source/core/Tuner.h
  Source/core/Tuner.cpp
  Source/core/ResourceMonitor.h
  Source/core/RigEngine.h
  Source/core/RigEngine.cpp
)
target_compile_features(nam_evo_core PUBLIC cxx_std_20)
target_include_directories(nam_evo_core PUBLIC "${CMAKE_CURRENT_LIST_DIR}/Source")
target_link_libraries(nam_evo_core PUBLIC namturbo::namturbo)
namevo_apply_warnings(nam_evo_core)

# -------------------------------------------------------------------------------------------------
# Unit Tests (JUCE-free core tests)
# -------------------------------------------------------------------------------------------------
if(NAMEVO_BUILD_TESTS)
  enable_testing()
  add_executable(nam_evo_core_tests Tests/CoreTests.cpp)
  target_link_libraries(nam_evo_core_tests PRIVATE nam_evo_core)
  namevo_apply_warnings(nam_evo_core_tests)
  set(NAMEVO_TEST_MODEL "")
  if(NAMTURBO_DIR AND EXISTS "${NAMTURBO_DIR}/tests/data/a2-example.nam")
    set(NAMEVO_TEST_MODEL "${NAMTURBO_DIR}/tests/data/a2-example.nam")
  elseif(DEFINED namturbo_SOURCE_DIR AND EXISTS "${namturbo_SOURCE_DIR}/tests/data/a2-example.nam")
    set(NAMEVO_TEST_MODEL "${namturbo_SOURCE_DIR}/tests/data/a2-example.nam")
  endif()
  if(NAMEVO_TEST_MODEL)
    add_test(NAME nam_evo_core COMMAND nam_evo_core_tests "${NAMEVO_TEST_MODEL}")
  else()
    add_test(NAME nam_evo_core COMMAND nam_evo_core_tests)
  endif()

  add_executable(nam_evo_ui_tests Tests/UiLogicTests.cpp Source/ui/KnobLogic.h Source/ui/Layout.h)
  target_compile_features(nam_evo_ui_tests PRIVATE cxx_std_20)
  target_include_directories(nam_evo_ui_tests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/Source")
  namevo_apply_warnings(nam_evo_ui_tests)
  add_test(NAME nam_evo_ui COMMAND nam_evo_ui_tests)
endif()

# -------------------------------------------------------------------------------------------------
# JUCE Plugin (VST3 + Standalone)
# -------------------------------------------------------------------------------------------------
if(NAMEVO_BUILD_PLUGIN)
  juce_add_binary_data(NamEvoAssets
    NAMESPACE NamEvoAssets
    HEADER_NAME "NamEvoAssets.h"
    SOURCES
      Source/ui/fonts/ChakraPetch-Regular.ttf
      Source/ui/fonts/ChakraPetch-Medium.ttf
      Source/ui/fonts/ChakraPetch-SemiBold.ttf
      Source/ui/icons/t3k_logo.png
  )

  set(NAMEVO_PLUGIN_FORMATS VST3 Standalone)
  if(APPLE)
    list(APPEND NAMEVO_PLUGIN_FORMATS AU)
  elseif(UNIX)
    list(APPEND NAMEVO_PLUGIN_FORMATS LV2)
  endif()

  juce_add_plugin(NAMEvo
    COMPANY_NAME "Mihir Shrivastava"
    BUNDLE_ID "com.mihirshrivastava.namevo"
    LV2URI "https://github.com/MihirShrivastav/nam-evo-plugin"
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "NAM Evo needs audio input access to process guitar and bass audio."
    NEEDS_CURL TRUE
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE "Mshr"
    PLUGIN_CODE "NmEv"
    FORMATS ${NAMEVO_PLUGIN_FORMATS}
    PRODUCT_NAME "NAM Evo"
  )

  set(NAMEVO_PLUGIN_SOURCES
    Source/ui/Palette.h
    Source/ui/KnobLogic.h
    Source/ui/Layout.h
    Source/ui/Painter.h
    Source/ui/Painter.cpp
    Source/plugin/AssetLibrary.h
    Source/plugin/AssetLibrary.cpp
    Source/plugin/T3kClient.h
    Source/plugin/T3kClient.cpp
    Source/plugin/PresetManager.h
    Source/plugin/PresetManager.cpp
    Source/plugin/MidiMapper.h
    Source/plugin/MidiMapper.cpp
    Source/plugin/WorkerThread.h
    Source/plugin/WorkerThread.cpp
    Source/plugin/PluginProcessor.h
    Source/plugin/PluginProcessor.cpp
    Source/plugin/PluginEditor.h
    Source/plugin/PluginEditor.cpp
  )

  target_sources(NAMEvo PRIVATE ${NAMEVO_PLUGIN_SOURCES})

  target_compile_features(NAMEvo PRIVATE cxx_std_20)
  target_compile_definitions(NAMEvo PUBLIC
    $<$<NOT:$<AND:$<BOOL:${UNIX}>,$<NOT:$<BOOL:${APPLE}>>>>:JUCE_WEB_BROWSER=0>
    $<$<NOT:$<AND:$<BOOL:${UNIX}>,$<NOT:$<BOOL:${APPLE}>>>>:JUCE_USE_CURL=0>
    $<$<AND:$<BOOL:${UNIX}>,$<NOT:$<BOOL:${APPLE}>>>:JUCE_LOAD_CURL_SYMBOLS_LAZILY=1>
    $<$<AND:$<BOOL:${UNIX}>,$<NOT:$<BOOL:${APPLE}>>>:JUCE_ALSA=1>
    $<$<AND:$<BOOL:${UNIX}>,$<NOT:$<BOOL:${APPLE}>>>:JUCE_JACK=1>
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_OPUS=0
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_USE_WINDOWS_MEDIA_FORMAT=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    $<$<BOOL:${WIN32}>:JUCE_ASIO=1>
  )
  namevo_apply_source_warnings(${NAMEVO_PLUGIN_SOURCES})

  if(TARGET NAMEvo_Standalone)
    target_sources(NAMEvo_Standalone PRIVATE Source/plugin/StandaloneApp.cpp)
    namevo_apply_source_warnings(Source/plugin/StandaloneApp.cpp)
    target_compile_definitions(NAMEvo_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
    if(WIN32)
      target_link_libraries(NAMEvo_Standalone PRIVATE dwmapi)
    endif()
  endif()

  target_link_libraries(NAMEvo PRIVATE
    nam_evo_core
    NamEvoAssets
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_gui_basics
    juce::juce_recommended_config_flags
  )

  if(NAMEVO_BUILD_CLAP)
    clap_juce_extensions_plugin(
      TARGET NAMEvo
      CLAP_ID "com.mihirshrivastava.namevo"
      CLAP_FEATURES audio-effect guitar stereo
    )
  endif()

  if(NAMEVO_BUILD_TESTS)
    # Link directly against NAMEvo (SharedCode) so JUCE and plugin sources are compiled ONCE,
    # not recompiled from scratch for every test executable.
    add_executable(nam_evo_plugin_smoke Tests/PluginSmoke.cpp)
    target_compile_features(nam_evo_plugin_smoke PRIVATE cxx_std_20)
    target_include_directories(nam_evo_plugin_smoke PRIVATE
      "${CMAKE_CURRENT_LIST_DIR}/Source"
      $<TARGET_PROPERTY:NAMEvo,INCLUDE_DIRECTORIES>
    )
    target_compile_definitions(nam_evo_plugin_smoke PRIVATE
      $<TARGET_PROPERTY:NAMEvo,COMPILE_DEFINITIONS>
    )
    namevo_apply_source_warnings(Tests/PluginSmoke.cpp)
    target_link_libraries(nam_evo_plugin_smoke PRIVATE NAMEvo)
    if(NAMEVO_TEST_MODEL)
      add_test(NAME nam_evo_plugin COMMAND nam_evo_plugin_smoke "${NAMEVO_TEST_MODEL}")
    else()
      add_test(NAME nam_evo_plugin COMMAND nam_evo_plugin_smoke)
    endif()

    if(NAMEVO_BUILD_SNAPSHOT_TOOL)
      add_executable(nam_evo_ui_snapshot Tests/UiSnapshot.cpp)
      target_compile_features(nam_evo_ui_snapshot PRIVATE cxx_std_20)
      target_include_directories(nam_evo_ui_snapshot PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/Source"
        $<TARGET_PROPERTY:NAMEvo,INCLUDE_DIRECTORIES>
      )
      target_compile_definitions(nam_evo_ui_snapshot PRIVATE
        $<TARGET_PROPERTY:NAMEvo,COMPILE_DEFINITIONS>
      )
      namevo_apply_source_warnings(Tests/UiSnapshot.cpp)
      target_link_libraries(nam_evo_ui_snapshot PRIVATE NAMEvo)
    endif()
  endif()
endif()
