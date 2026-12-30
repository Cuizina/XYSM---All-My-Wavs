cmake_minimum_required(VERSION 3.22)

# Universal (Apple Silicon + Intel) Mac build, macOS 11 and newer.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

project(PluginCPUChecker VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(PluginCPUChecker
    PRODUCT_NAME "Plugin CPU Checker"
    COMPANY_NAME "All My Wavs"
    BUNDLE_ID com.allmywavs.plugincpuchecker
    ICON_BIG Resources/icon.png
    # Also links the Mac frameworks that hosting Audio Units needs.
    PLUGINHOST_AU TRUE
    HARDENED_RUNTIME_ENABLED TRUE
    # Without these, a hardened app may not load other makers' plug-ins.
    HARDENED_RUNTIME_OPTIONS com.apple.security.cs.disable-library-validation com.apple.security.cs.allow-jit com.apple.security.cs.allow-unsigned-executable-memory com.apple.security.cs.disable-executable-page-protection)

juce_add_binary_data(CheckerAssets SOURCES Resources/Montserrat-SemiBold.ttf)

target_sources(PluginCPUChecker PRIVATE
    Source/Main.cpp
    Source/Window.cpp
    Source/Measure.cpp
    Source/Installed.cpp)

target_compile_definitions(PluginCPUChecker PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:PluginCPUChecker,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:PluginCPUChecker,JUCE_VERSION>")

target_link_libraries(PluginCPUChecker
    PRIVATE
        CheckerAssets
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(APPLE)
    target_link_libraries(PluginCPUChecker PRIVATE "-framework AudioToolbox")
endif()
