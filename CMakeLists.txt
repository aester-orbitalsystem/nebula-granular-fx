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
add_library(nebula_dsp STATIC dsp/GrainEngine.cpp dsp/output/GlobalTranspose.cpp)
target_include_directories(nebula_dsp PUBLIC dsp)
target_include_directories(nebula_dsp SYSTEM PRIVATE third_party/signalsmith)
set_target_properties(nebula_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(nebula_dsp PRIVATE nebula_warnings)

add_executable(nebula-render tools/render/main.cpp)
target_include_directories(nebula-render SYSTEM PRIVATE third_party)
target_link_libraries(nebula-render PRIVATE nebula_dsp)

enable_testing()
add_executable(nebula_tests tests/main.cpp tests/engine_tests.cpp tests/freeze_tests.cpp tests/sync_tests.cpp tests/modulation_tests.cpp tests/realtime_tests.cpp)
target_include_directories(nebula_tests SYSTEM PRIVATE third_party)
target_link_libraries(nebula_tests PRIVATE nebula_dsp nebula_warnings)
add_test(NAME nebula_tests COMMAND nebula_tests)
add_test(NAME render_tool COMMAND ${CMAKE_COMMAND}
  -DRENDER=$<TARGET_FILE:nebula-render> -DINPUT=${CMAKE_SOURCE_DIR}/tests/audio/trumpet.wav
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
  target_sources(Nebula PRIVATE plugin/NebulaProcessor.cpp plugin/Parameters.cpp)
  target_compile_definitions(Nebula PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(Nebula
    PRIVATE nebula_dsp juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

  add_executable(nebula_plugin_tests tests/plugin_tests.cpp)
  target_include_directories(nebula_plugin_tests PRIVATE plugin)
  target_include_directories(nebula_plugin_tests SYSTEM PRIVATE third_party)
  target_link_libraries(nebula_plugin_tests PRIVATE Nebula nebula_dsp juce::juce_audio_utils)
  add_test(NAME nebula_plugin_tests COMMAND nebula_plugin_tests)

  if(WIN32)
    add_test(NAME windows_manifest COMMAND ${CMAKE_COMMAND} -DPLUGIN=$<TARGET_FILE:Nebula_VST3>
      -P ${CMAKE_SOURCE_DIR}/tests/windows_manifest_test.cmake)
  endif()
endif()
