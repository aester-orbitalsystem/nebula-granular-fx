cmake_minimum_required(VERSION 3.22)
project(Nebula VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Windows users then need no separate Visual C++ runtime.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(nebula_warnings INTERFACE)
if(MSVC)
  target_compile_options(nebula_warnings INTERFACE /W4)
else()
  target_compile_options(nebula_warnings INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wno-sign-conversion)
endif()

# The engine. No JUCE. Its only dependency is the header-only transposer.
add_library(nebula_dsp STATIC dsp/GrainEngine.cpp dsp/algorithms/Afterimage.cpp dsp/algorithms/Halo.cpp dsp/algorithms/Tide.cpp dsp/fx/Aurora.cpp dsp/fx/Comb.cpp dsp/fx/FxChain.cpp dsp/fx/Recast.cpp dsp/fx/Sift.cpp dsp/fx/Sink.cpp dsp/fx/Smear.cpp dsp/modulation/LfoShapes.cpp dsp/output/GlobalTranspose.cpp)
target_include_directories(nebula_dsp PUBLIC dsp)
target_include_directories(nebula_dsp SYSTEM PRIVATE third_party/signalsmith)
set_target_properties(nebula_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(nebula_dsp PRIVATE nebula_warnings)

# The nebula. OpenGL 3.2, no JUCE. It loads OpenGL through a function the plugin passes in.
add_library(nebula_visual STATIC visual/Listener.cpp visual/Nebula.cpp visual/NebulaRenderer.cpp visual/NebulaSignatures.cpp visual/NebulaSurprises.cpp)
target_include_directories(nebula_visual PUBLIC visual)
set_target_properties(nebula_visual PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(nebula_visual PRIVATE nebula_warnings)

add_executable(nebula-render tools/render/main.cpp)
target_include_directories(nebula-render SYSTEM PRIVATE third_party)
target_link_libraries(nebula-render PRIVATE nebula_dsp)

enable_testing()
add_executable(nebula_tests tests/main.cpp tests/engine_tests.cpp tests/limiter_tests.cpp tests/freeze_tests.cpp tests/sync_tests.cpp tests/modulation_tests.cpp tests/lfo_tests.cpp tests/connection_tests.cpp tests/colour_tests.cpp tests/drift_tests.cpp tests/orbit_tests.cpp tests/halo_tests.cpp tests/tide_tests.cpp tests/afterimage_tests.cpp tests/fx_tests.cpp tests/fx_sound_tests.cpp tests/space_tests.cpp tests/stress_tests.cpp tests/realtime_tests.cpp tests/search_tests.cpp tests/panic_tests.cpp tests/visual_feed_tests.cpp)
target_include_directories(nebula_tests SYSTEM PRIVATE third_party)
target_link_libraries(nebula_tests PRIVATE nebula_dsp nebula_warnings)
add_test(NAME nebula_tests COMMAND nebula_tests)
add_test(NAME render_tool COMMAND ${CMAKE_COMMAND}
  -DRENDER=$<TARGET_FILE:nebula-render> -DINPUT=${CMAKE_SOURCE_DIR}/tests/audio/phrase.wav
  -DWORK=${CMAKE_BINARY_DIR} -P ${CMAKE_SOURCE_DIR}/tests/render_test.cmake)

option(NEBULA_BUILD_PLUGIN "Build the VST3 plugin. Downloads JUCE unless FETCHCONTENT_SOURCE_DIR_JUCE is set." ON)
if(NEBULA_BUILD_PLUGIN)
  enable_language(C)
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW ON)
  FetchContent_MakeAvailable(JUCE)

  # clang-cl needs AVX2 switched on for the two files that use it. JUCE runs that code only on
  # processors that support it.
  if(MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set_source_files_properties(
      "${juce_SOURCE_DIR}/modules/juce_graphics/juce_graphics_libwebp_dsp_dec_avx2.c"
      "${juce_SOURCE_DIR}/modules/juce_graphics/juce_graphics_libwebp_dsp_enc_avx2.c"
      PROPERTIES COMPILE_OPTIONS "-mavx2")
    set_source_files_properties("${juce_SOURCE_DIR}/modules/juce_graphics/juce_graphics_Harfbuzz.cpp"
      PROPERTIES COMPILE_OPTIONS "/FI${CMAKE_CURRENT_SOURCE_DIR}/cmake/clang-nan.h")
  endif()

  # Writing the VST3 manifest runs the built plugin, which is impossible when cross-compiling.
  set(NEBULA_AUTO_MANIFEST TRUE)
  if(CMAKE_CROSSCOMPILING)
    set(NEBULA_AUTO_MANIFEST FALSE)
  endif()

  juce_add_plugin(Nebula
    COMPANY_NAME "ORBITAL SYSTEM"
    BUNDLE_ID com.orbitalsystem.nebula
    PLUGIN_MANUFACTURER_CODE Orbs
    PLUGIN_CODE Nebu
    FORMATS VST3
    PRODUCT_NAME "Nebula"
    VST3_CATEGORIES Fx
    VST3_AUTO_MANIFEST ${NEBULA_AUTO_MANIFEST}
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE)
  target_sources(Nebula PRIVATE
    plugin/About.cpp
    plugin/Connections.cpp
    plugin/Interlude.cpp
    plugin/NebulaEditor.cpp
    plugin/NebulaGuest.cpp
    plugin/NebulaProcessor.cpp
    plugin/Parameters.cpp
    plugin/Presets.cpp
    plugin/RandomSound.cpp
    plugin/UpdateCheck.cpp
    plugin/ui/AdvView.cpp
    plugin/ui/AlgorithmPanel.cpp
    plugin/ui/AlgorithmPicture.cpp
    plugin/ui/Controls.cpp
    plugin/ui/Filaments.cpp
    plugin/ui/FxView.cpp
    plugin/ui/Glass.cpp
    plugin/ui/HeardBands.cpp
    plugin/ui/Hints.cpp
    plugin/ui/LfoBank.cpp
    plugin/ui/LfoDisplay.cpp
    plugin/ui/LfoLinks.cpp
    plugin/ui/LfoTabs.cpp
    plugin/ui/Light.cpp
    plugin/ui/Menu.cpp
    plugin/ui/ModulationPanel.cpp
    plugin/ui/NebulaView.cpp
    plugin/ui/Panel.cpp
    plugin/ui/PresetBrowser.cpp
    plugin/ui/SkyCaption.cpp
    plugin/ui/SkyDates.cpp
    plugin/ui/Theme.cpp
    plugin/ui/TypedValue.cpp
    plugin/ui/ValueControl.cpp
    plugin/ui/AboutPanel.cpp
    plugin/ui/Views.cpp)
  target_include_directories(Nebula PRIVATE plugin)
  # What the plugin calls itself. GitHub's build passes the version that the installer gets too.
  set(NEBULA_VERSION "${PROJECT_VERSION}-dev" CACHE STRING "The full version, for example 0.1.0-alpha.2")
  set_source_files_properties(plugin/About.cpp PROPERTIES COMPILE_DEFINITIONS "NEBULA_VERSION=\"${NEBULA_VERSION}\"")
  juce_add_binary_data(nebula_fonts HEADER_NAME NebulaFonts.h NAMESPACE fonts SOURCES
    assets/fonts/GildaDisplay-Regular.ttf assets/fonts/Inter-Medium.ttf assets/fonts/Inter-Regular.ttf)
  set_target_properties(nebula_fonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

  # Every preset in assets/presets is built in: Factory/<group>/ and Artist/<artist>/. A zip keeps the folders.
  file(GLOB_RECURSE NEBULA_PRESETS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/presets/*.nebula")
  set(NEBULA_PRESETS_ZIP "${CMAKE_BINARY_DIR}/presets.zip")
  add_custom_command(OUTPUT "${NEBULA_PRESETS_ZIP}"
    COMMAND ${CMAKE_COMMAND} -E tar cf "${NEBULA_PRESETS_ZIP}" --format=zip -- .
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/assets/presets" DEPENDS ${NEBULA_PRESETS} VERBATIM)
  juce_add_binary_data(nebula_presets HEADER_NAME NebulaPresets.h NAMESPACE presets SOURCES "${NEBULA_PRESETS_ZIP}")
  set_target_properties(nebula_presets PROPERTIES POSITION_INDEPENDENT_CODE ON)

  # Recordings that are not in this repository and not under its licence. Without the file the plugin does without them.
  set(NEBULA_ASIDE "" CACHE FILEPATH "Recordings that are built into the plugin")
  if(NEBULA_ASIDE)
    configure_file("${NEBULA_ASIDE}" "${CMAKE_BINARY_DIR}/aside.bin" COPYONLY)
    juce_add_binary_data(nebula_aside HEADER_NAME NebulaAsideData.h NAMESPACE asideData SOURCES "${CMAKE_BINARY_DIR}/aside.bin")
    set_target_properties(nebula_aside PROPERTIES POSITION_INDEPENDENT_CODE ON)
    file(WRITE "${CMAKE_BINARY_DIR}/aside/NebulaAside.h" "#pragma once\n#include <NebulaAsideData.h>\nnamespace aside { inline const void* data() { return asideData::aside_bin; } inline int size() { return asideData::aside_binSize; } }\n")
    target_include_directories(Nebula PRIVATE "${CMAKE_BINARY_DIR}/aside")
    target_compile_definitions(Nebula PRIVATE NEBULA_HAS_ASIDE=1)
    target_link_libraries(Nebula PRIVATE nebula_aside)
  endif()

  target_compile_definitions(Nebula PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(Nebula
    PRIVATE nebula_dsp nebula_visual nebula_fonts nebula_presets juce::juce_audio_utils juce::juce_opengl
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

  add_executable(nebula_plugin_tests tests/plugin_tests.cpp tests/editor_tests.cpp tests/picture_tests.cpp tests/preset_tests.cpp tests/typing_tests.cpp tests/menu_tests.cpp tests/update_tests.cpp tests/manual_tests.cpp tests/interlude_tests.cpp tests/sky_tests.cpp)
  target_include_directories(nebula_plugin_tests PRIVATE plugin)
  target_compile_definitions(nebula_plugin_tests PRIVATE "NEBULA_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\"")
  target_include_directories(nebula_plugin_tests SYSTEM PRIVATE third_party)
  target_link_libraries(nebula_plugin_tests PRIVATE Nebula nebula_dsp nebula_visual nebula_fonts nebula_presets juce::juce_audio_utils juce::juce_opengl)
  add_test(NAME nebula_plugin_tests COMMAND nebula_plugin_tests)

  add_executable(nebula-preview tools/preview/main.cpp)
  target_include_directories(nebula-preview PRIVATE plugin)
  target_include_directories(nebula-preview SYSTEM PRIVATE third_party)
  target_link_libraries(nebula-preview PRIVATE Nebula nebula_dsp nebula_visual nebula_fonts nebula_presets juce::juce_audio_utils juce::juce_opengl)

  add_executable(nebula-presets tools/presets/main.cpp)
  target_include_directories(nebula-presets PRIVATE plugin)
  target_include_directories(nebula-presets SYSTEM PRIVATE third_party)
  target_link_libraries(nebula-presets PRIVATE Nebula nebula_dsp nebula_visual nebula_fonts nebula_presets juce::juce_audio_utils juce::juce_opengl)

  if(WIN32)
    add_test(NAME windows_manifest COMMAND ${CMAKE_COMMAND} -DPLUGIN=$<TARGET_FILE:Nebula_VST3>
      -P ${CMAKE_SOURCE_DIR}/tests/windows_manifest_test.cmake)
  endif()
endif()
