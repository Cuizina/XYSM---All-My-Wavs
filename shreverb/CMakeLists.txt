cmake_minimum_required(VERSION 3.22)

# Universal (Apple Silicon + Intel) Mac build, macOS 11 and newer.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

# No Visual C++ runtime installer needed on Windows.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(ShReverb VERSION 1.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

option(SHREVERB_TESTS "Build the offline test runner" OFF)

if(APPLE)
    set(SHREVERB_FORMATS AU VST3 Standalone)
else()
    set(SHREVERB_FORMATS VST3 Standalone)
endif()

juce_add_plugin(ShReverb
    PRODUCT_NAME "ShReverb"
    PLUGIN_NAME "Sh'Reverb"
    COMPANY_NAME "All My Wavs"
    COMPANY_WEBSITE ""
    BUNDLE_ID com.allmywavs.shreverb
    PLUGIN_MANUFACTURER_CODE Amwv
    PLUGIN_CODE Shrv
    FORMATS ${SHREVERB_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Reverb
    HARDENED_RUNTIME_ENABLED TRUE)

juce_add_binary_data(ShReverbAssets SOURCES
    Resources/Montserrat-SemiBold.ttf)

target_sources(ShReverb PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
        Source/Light.cpp)

target_include_directories(ShReverb PRIVATE Source)

target_compile_definitions(ShReverb PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(ShReverb
    PRIVATE
        ShReverbAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(SHREVERB_TESTS)
    juce_add_console_app(ShReverbTests PRODUCT_NAME "ShReverbTests")
    target_sources(ShReverbTests PRIVATE
        Tests/TestMain.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Light.cpp)
    target_include_directories(ShReverbTests PRIVATE Source)
    target_compile_definitions(ShReverbTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 SHREVERB_TEST_BUILD=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(ShReverbTests PRIVATE
        ShReverbAssets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()

# The picture's loops: lets the compiler do several pixels at once. None of these change what comes out.
if(NOT MSVC)
    set_source_files_properties(Source/Light.cpp PROPERTIES COMPILE_OPTIONS "-O3;-fno-math-errno;-fno-trapping-math;-ffinite-math-only;-fno-signed-zeros")
endif()
