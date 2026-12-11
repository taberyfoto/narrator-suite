cmake_minimum_required(VERSION 3.22)

project(NarratorSuite VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

option(NS_BUILD_AAX "Build the AAX format (needs signing by Avid/PACE to load in retail Pro Tools)" OFF)
option(NS_BUILD_TESTS "Build the DSP test program" ON)

# ---- JUCE: use a local checkout if given (-DJUCE_DIR=...), otherwise download it
set(NS_JUCE_TAG "9.0.7")
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG ${NS_JUCE_TAG}
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

set(NS_FORMATS VST3)
if(APPLE)
    list(APPEND NS_FORMATS AU)
endif()
if(NS_BUILD_AAX)
    list(APPEND NS_FORMATS AAX)
endif()
if(UNIX AND NOT APPLE)
    list(APPEND NS_FORMATS Standalone)
endif()

juce_add_plugin(NarratorSuite
    COMPANY_NAME "Tabery"
    COMPANY_WEBSITE "https://github.com/taberyfoto/narrator-suite"
    BUNDLE_ID "cz.tabery.narratorsuite"
    PLUGIN_MANUFACTURER_CODE Tbry
    PLUGIN_CODE NrSt
    PRODUCT_NAME "Narrator Suite"
    DESCRIPTION "Voice processing for audiobook production"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Dynamics EQ
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics
    FORMATS ${NS_FORMATS})

target_sources(NarratorSuite PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/Presets.cpp
    Source/gui/EQGraph.cpp)

target_compile_definitions(NarratorSuite PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries(NarratorSuite
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(NarratorSuite PRIVATE /utf-8)
endif()

if(NS_BUILD_TESTS)
    add_executable(dsp_tests tests/dsp_tests.cpp)
    if(MSVC)
        target_compile_options(dsp_tests PRIVATE /utf-8)
    endif()
endif()

option(NS_BUILD_HOST_TEST "Build the plugin host validation program" ON)
if(NS_BUILD_HOST_TEST)
    juce_add_console_app(host_test PRODUCT_NAME "host_test")
    target_sources(host_test PRIVATE tests/host_test.cpp)
    target_compile_definitions(host_test PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=0 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(host_test PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
    if(MSVC)
        target_compile_options(host_test PRIVATE /utf-8)
    endif()
endif()

option(NS_BUILD_SCREENSHOT "Build the editor screenshot tool (development only)" OFF)
if(NS_BUILD_SCREENSHOT)
    juce_add_console_app(screenshot PRODUCT_NAME "screenshot")
    target_sources(screenshot PRIVATE tests/screenshot.cpp
        Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Parameters.cpp Source/Presets.cpp Source/gui/EQGraph.cpp)
    target_compile_definitions(screenshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(screenshot PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
endif()
