cmake_minimum_required(VERSION 3.22)
project(GridTransitionRack VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(GridTransitionRack
    COMPANY_NAME "RealYamniAudio"
    PLUGIN_MANUFACTURER_CODE RYAM
    PLUGIN_CODE GTDR
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "Grid Transition & Drop Rack"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    VST3_CATEGORIES "Fx" "Modulation"
    AU_MAIN_TYPE "kAudioUnitType_Effect"
)

target_sources(GridTransitionRack PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/Sync/DawTransportSync.h
    Source/Engine/MacroCurveMapper.h
    Source/DSP/DJFilter.h
    Source/DSP/StereoWidth.h
    Source/DSP/BeatDelay.h
    Source/DSP/WashReverb.h
    Source/DSP/TapeStop.h
)

target_include_directories(GridTransitionRack PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
)

target_compile_definitions(GridTransitionRack
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(GridTransitionRack
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
