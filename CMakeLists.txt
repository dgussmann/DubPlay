cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "macOS architectures to build")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(Dubplay VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(DP_BUILD_TESTS "Build the command-line self-test" OFF)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(DP_FORMATS VST3)
if(APPLE)
    list(APPEND DP_FORMATS AU)
endif()

juce_add_plugin(Dubplay
    PRODUCT_NAME "Dubplay"
    COMPANY_NAME "dgussmann"
    BUNDLE_ID com.dgussmann.dubplay
    PLUGIN_MANUFACTURER_CODE Dgsm
    PLUGIN_CODE Dbpl
    FORMATS ${DP_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth Drum
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)

juce_generate_juce_header(Dubplay)

target_sources(Dubplay PRIVATE Source/PluginProcessor.cpp)
target_include_directories(Dubplay PRIVATE Source)
target_compile_definitions(Dubplay PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(Dubplay
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(DP_BUILD_TESTS)
    add_executable(DubplayTests Tests/SelfTest.cpp)
    target_include_directories(DubplayTests PRIVATE Source)
endif()
