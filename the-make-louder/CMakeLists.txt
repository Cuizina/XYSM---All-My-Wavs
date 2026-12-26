cmake_minimum_required(VERSION 3.22)

# Universal (Apple Silicon + Intel) Mac build, macOS 11 and newer.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

# No Visual C++ runtime installer needed on Windows.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(MakeLouder VERSION 1.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

option(MAKE_LOUDER_TESTS "Build the offline test runner" OFF)

if(APPLE)
    set(MAKE_LOUDER_FORMATS AU VST3 Standalone)
else()
    set(MAKE_LOUDER_FORMATS VST3 Standalone)
endif()

juce_add_plugin(MakeLouder
    # The name on screen has an apostrophe, the files don't. The codes and the bundle id stay as they
    # were under the first name (The Make Louder), so songs made with it still open.
    PRODUCT_NAME "The Make Er Louderer"
    PLUGIN_NAME "The Make 'Er Louderer"
    COMPANY_NAME "All My Wavs"
    COMPANY_WEBSITE ""
    BUNDLE_ID com.allmywavs.themakelouder
    PLUGIN_MANUFACTURER_CODE Amwv
    PLUGIN_CODE Mklr
    FORMATS ${MAKE_LOUDER_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Dynamics Mastering
    HARDENED_RUNTIME_ENABLED TRUE)

juce_add_binary_data(MakeLouderAssets SOURCES
    Resources/Montserrat-SemiBold.ttf)

target_sources(MakeLouder PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(MakeLouder PRIVATE Source)

target_compile_definitions(MakeLouder PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(MakeLouder
    PRIVATE
        MakeLouderAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MAKE_LOUDER_TESTS)
    juce_add_console_app(MakeLouderTests PRODUCT_NAME "MakeLouderTests")
    target_sources(MakeLouderTests PRIVATE
        Tests/TestMain.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
    target_include_directories(MakeLouderTests PRIVATE Source)
    target_compile_definitions(MakeLouderTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 MAKE_LOUDER_TEST_BUILD=1)
    target_link_libraries(MakeLouderTests PRIVATE
        MakeLouderAssets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
