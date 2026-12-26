# SPDX-FileCopyrightText: 2026 Glosmira contributors
# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.22)
project(Glosmira VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # no VC++ redistributable needed
option(GLOSMIRA_BUILD_APPS "Build the plug-in and the app" ON)
option(GLOSMIRA_BUILD_TESTS "Build tests and tools" ON)
if(MSVC)
  add_compile_options(/utf-8 /MP)
endif()

# ---- DSP core: no JUCE, no UI ------------------------------------------------------------
add_library(vf_core STATIC
  core/dsp/Effects.cpp core/pitch/PitchDetector.cpp core/pitch/PitchCorrector.cpp
  core/pitch/PsolaShifter.cpp core/pitch/Harmony.cpp core/engine/Parameters.cpp core/engine/VocalEngine.cpp)
target_include_directories(vf_core PUBLIC core)
if(MSVC)
  target_compile_options(vf_core PRIVATE /W4 /fp:contract)
endif()

if(GLOSMIRA_BUILD_TESTS)
  enable_testing()
  add_library(catch2 STATIC external/catch2/catch_amalgamated.cpp)
  target_include_directories(catch2 PUBLIC external/catch2)
  add_library(catch2_custom_main STATIC external/catch2/catch_amalgamated.cpp)
  target_include_directories(catch2_custom_main PUBLIC external/catch2)
  target_compile_definitions(catch2_custom_main PRIVATE CATCH_AMALGAMATED_CUSTOM_MAIN)
endif()

if(GLOSMIRA_BUILD_APPS)
  # RNNoise 0.2, unmodified sources (noise suppression in Glosmira)
  file(GLOB VF_RNNOISE CONFIGURE_DEPENDS external/rnnoise/src/*.c)
  add_library(rnnoise STATIC ${VF_RNNOISE})
  target_include_directories(rnnoise PUBLIC external/rnnoise/include PRIVATE external/rnnoise/src)
  target_compile_definitions(rnnoise PRIVATE RNNOISE_BUILD _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
  if(MSVC)
    target_compile_definitions(rnnoise PRIVATE __SSE__=1 __SSE2__=1)   # always there on x64; MSVC does not say so
    target_compile_options(rnnoise PRIVATE /W0)
  endif()
  add_subdirectory(external/JUCE EXCLUDE_FROM_ALL)
  include(cmake/Apps.cmake)
endif()

if(GLOSMIRA_BUILD_TESTS)
  add_executable(vf_core_tests tests/PitchTests.cpp tests/HarmonyTests.cpp tests/EffectTests.cpp tests/EngineTests.cpp)
  target_link_libraries(vf_core_tests PRIVATE vf_core catch2)
  foreach(tag pitch effects engine)
    add_test(NAME core_${tag} COMMAND vf_core_tests "[${tag}]")
  endforeach()
  add_executable(vf_render tools/render.cpp)      # offline WAV renderer / analyser
  target_link_libraries(vf_render PRIVATE vf_core)
endif()
