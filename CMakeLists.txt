cmake_minimum_required(VERSION 3.22)
project(Nebula VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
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
add_executable(nebula_tests tests/main.cpp tests/engine_tests.cpp tests/freeze_tests.cpp tests/realtime_tests.cpp)
target_include_directories(nebula_tests SYSTEM PRIVATE third_party)
target_link_libraries(nebula_tests PRIVATE nebula_dsp nebula_warnings)
add_test(NAME nebula_tests COMMAND nebula_tests)
add_test(NAME render_tool COMMAND ${CMAKE_COMMAND}
  -DRENDER=$<TARGET_FILE:nebula-render> -DINPUT=${CMAKE_SOURCE_DIR}/tests/audio/trumpet.wav
  -DWORK=${CMAKE_BINARY_DIR} -P ${CMAKE_SOURCE_DIR}/tests/render_test.cmake)
