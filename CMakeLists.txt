cmake_minimum_required(VERSION 3.22)

project(Chord15 VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Chord15
    ICON_BIG Assets/chord15-icon.png
    COMPANY_NAME "Pixel & Glitch"
    BUNDLE_ID "io.github.chord15vst"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Chrd
    PLUGIN_CODE Ch15
    FORMATS VST3 Standalone
    PRODUCT_NAME "Chord15")

target_sources(Chord15 PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(Chord15 PRIVATE dsp)

target_compile_definitions(Chord15 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

juce_add_binary_data(Chord15Assets SOURCES
    Assets/board-top.png
    Assets/board-lights.png
    Assets/sxlab-white-pd.png)

target_link_libraries(Chord15
    PRIVATE
        Chord15Assets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
