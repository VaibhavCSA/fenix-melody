cmake_minimum_required(VERSION 3.22)
project(FenixMelody VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(DEFINED JUCE_DIR)
  add_subdirectory(${JUCE_DIR} JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

add_library(FenixEngine STATIC core/Engine.cpp)
target_include_directories(FenixEngine PUBLIC core)
set_target_properties(FenixEngine PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
  target_compile_options(FenixEngine PRIVATE -ffp-contract=off)   # same notes on every platform
endif()

set(FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND FORMATS AU)
endif()
juce_add_plugin(FenixMelody
  PRODUCT_NAME "FENIX Melody"
  COMPANY_NAME "FENIX"
  BUNDLE_ID com.fenix.melody
  PLUGIN_MANUFACTURER_CODE Fnix
  PLUGIN_CODE FxMl
  FORMATS ${FORMATS}
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT TRUE
  VST3_CATEGORIES Instrument Generator)
target_sources(FenixMelody PRIVATE plugin/Processor.cpp plugin/Editor.cpp)
target_compile_definitions(FenixMelody PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(FenixMelody
  PRIVATE FenixEngine juce::juce_audio_utils juce::juce_gui_extra
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

enable_testing()
add_executable(engine_tests tests/engine_tests.cpp)
target_link_libraries(engine_tests PRIVATE FenixEngine)
add_test(NAME engine COMMAND engine_tests)

juce_add_console_app(smoke)
target_sources(smoke PRIVATE tests/smoke.cpp plugin/Processor.cpp plugin/Editor.cpp)
target_include_directories(smoke PRIVATE plugin)
target_compile_definitions(smoke PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(smoke PRIVATE FenixEngine juce::juce_audio_utils juce::juce_gui_extra juce::juce_recommended_config_flags)
add_test(NAME smoke COMMAND smoke)
