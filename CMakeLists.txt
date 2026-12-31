cmake_minimum_required(VERSION 3.22)
project(TheDivineTouch VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(JUCE_DIR "" CACHE PATH "Local JUCE checkout (downloaded if empty)")
if(JUCE_DIR)
  add_subdirectory(${JUCE_DIR} JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(DivineTouch
  PRODUCT_NAME "THE DIVINE TOUCH"
  COMPANY_NAME "ERR3ONTHEBEAT"
  PLUGIN_MANUFACTURER_CODE Err3
  PLUGIN_CODE Tdt1
  FORMATS VST3 Standalone
  VST3_CATEGORIES Fx
  MICROPHONE_PERMISSION_ENABLED TRUE
  NEEDS_MIDI_INPUT FALSE)
juce_generate_juce_header(DivineTouch)
target_sources(DivineTouch PRIVATE Source/Plugin.cpp Source/Editor.cpp)
target_compile_definitions(DivineTouch PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(DivineTouch PRIVATE juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

juce_add_console_app(EngineTests)
juce_generate_juce_header(EngineTests)
target_sources(EngineTests PRIVATE Tests/EngineTests.cpp)
target_compile_definitions(EngineTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(EngineTests PRIVATE juce::juce_audio_formats juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags)

option(TDT_SNAPSHOT "Developer UI/processor check" OFF)
if(TDT_SNAPSHOT)
  juce_add_console_app(Snapshot)
  juce_generate_juce_header(Snapshot)
  target_sources(Snapshot PRIVATE Tests/Snapshot.cpp Source/Plugin.cpp Source/Editor.cpp)
  target_compile_definitions(Snapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(Snapshot PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
endif()
