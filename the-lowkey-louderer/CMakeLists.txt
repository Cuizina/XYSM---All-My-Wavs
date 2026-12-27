cmake_minimum_required(VERSION 3.22)

# Universal (Apple Silicon + Intel) Mac build, macOS 11 and newer.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

# No Visual C++ runtime installer needed on Windows.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(LowkeyLouderer VERSION 1.3.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

option(LOWKEY_TESTS "Build the offline test runner" OFF)

if(APPLE)
    set(LOWKEY_FORMATS AU VST3 Standalone)
else()
    set(LOWKEY_FORMATS VST3 Standalone)
endif()

juce_add_plugin(LowkeyLouderer
    PRODUCT_NAME "The Lowkey Louderer"
    PLUGIN_NAME "The Lowkey Louderer"
    COMPANY_NAME "All My Wavs"
    COMPANY_WEBSITE ""
    BUNDLE_ID com.allmywavs.thelowkeylouderer
    PLUGIN_MANUFACTURER_CODE Amwv
    PLUGIN_CODE Lwky
    FORMATS ${LOWKEY_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Dynamics Mastering
    HARDENED_RUNTIME_ENABLED TRUE)

juce_add_binary_data(LowkeyLoudererAssets SOURCES
    Resources/Montserrat-SemiBold.ttf)

target_sources(LowkeyLouderer PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(LowkeyLouderer PRIVATE Source)

target_compile_definitions(LowkeyLouderer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(LowkeyLouderer
    PRIVATE
        LowkeyLoudererAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(LOWKEY_TESTS)
    juce_add_console_app(LowkeyLoudererTests PRODUCT_NAME "LowkeyLoudererTests")
    target_sources(LowkeyLoudererTests PRIVATE
        Tests/TestMain.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
    target_include_directories(LowkeyLoudererTests PRIVATE Source)
    target_compile_definitions(LowkeyLoudererTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 LOWKEY_TEST_BUILD=1)
    target_link_libraries(LowkeyLoudererTests PRIVATE
        LowkeyLoudererAssets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
