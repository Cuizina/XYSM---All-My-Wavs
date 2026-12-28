cmake_minimum_required(VERSION 3.22)

# Universal (Apple Silicon + Intel) Mac build, macOS 11 and newer.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

# No Visual C++ runtime installer needed on Windows.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(ReliantMeter VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

option(RELIANT_TESTS "Build the offline test runner" OFF)

if(APPLE)
    set(RELIANT_FORMATS AU VST3 Standalone)
else()
    set(RELIANT_FORMATS VST3 Standalone)
endif()

juce_add_plugin(ReliantMeter
    PRODUCT_NAME "Reliant Meter"
    PLUGIN_NAME "Reliant Meter"
    COMPANY_NAME "All My Wavs"
    COMPANY_WEBSITE ""
    BUNDLE_ID com.allmywavs.reliantmeter
    PLUGIN_MANUFACTURER_CODE Amwv
    PLUGIN_CODE Rlnt
    FORMATS ${RELIANT_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Analyzer
    HARDENED_RUNTIME_ENABLED TRUE)

juce_add_binary_data(ReliantMeterAssets SOURCES
    Resources/InterDisplay-Medium.otf
    Resources/InterDisplay-SemiBold.otf)

target_sources(ReliantMeter PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Stage.cpp)

target_include_directories(ReliantMeter PRIVATE Source)

target_compile_definitions(ReliantMeter PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(ReliantMeter
    PRIVATE
        ReliantMeterAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(RELIANT_TESTS)
    juce_add_console_app(ReliantMeterTests PRODUCT_NAME "ReliantMeterTests")
    target_sources(ReliantMeterTests PRIVATE
        Tests/TestMain.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Stage.cpp)
    target_include_directories(ReliantMeterTests PRIVATE Source)
    target_compile_definitions(ReliantMeterTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 RELIANT_TEST_BUILD=1)
    target_link_libraries(ReliantMeterTests PRIVATE
        ReliantMeterAssets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
