cmake_minimum_required(VERSION 3.22)

# Universal (Apple Silicon + Intel) Mac build, macOS 11 and newer.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

# No Visual C++ runtime installer needed on Windows.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(SuckySucky VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

option(SUCKY_TESTS "Build the offline test runner" OFF)

if(APPLE)
    set(SUCKY_FORMATS AU VST3 Standalone)
else()
    set(SUCKY_FORMATS VST3 Standalone)
endif()

juce_add_plugin(SuckySucky
    PRODUCT_NAME "Sucky Sucky"
    PLUGIN_NAME "Sucky Sucky"
    COMPANY_NAME "All My Wavs"
    COMPANY_WEBSITE ""
    BUNDLE_ID com.allmywavs.suckysucky
    PLUGIN_MANUFACTURER_CODE Amwv
    PLUGIN_CODE Suky
    FORMATS ${SUCKY_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Dynamics
    HARDENED_RUNTIME_ENABLED TRUE)

juce_add_binary_data(SuckySuckyAssets SOURCES
    Resources/Montserrat-SemiBold.ttf
    Resources/logo.png)

target_sources(SuckySucky PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(SuckySucky PRIVATE Source)

target_compile_definitions(SuckySucky PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(SuckySucky
    PRIVATE
        SuckySuckyAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(SUCKY_TESTS)
    juce_add_console_app(SuckySuckyTests PRODUCT_NAME "SuckySuckyTests")
    target_sources(SuckySuckyTests PRIVATE
        Tests/TestMain.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
    target_include_directories(SuckySuckyTests PRIVATE Source)
    target_compile_definitions(SuckySuckyTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 SUCKY_TEST_BUILD=1)
    target_link_libraries(SuckySuckyTests PRIVATE
        SuckySuckyAssets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
