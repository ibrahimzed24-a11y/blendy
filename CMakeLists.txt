cmake_minimum_required(VERSION 3.22)
project(Blendy VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

option(BLENDY_BUILD_APP "Build the Blendy GUI application" ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

set(BLENDY_ENGINE_SOURCES
    Source/Analysis/TrackAnalyzer.cpp
    Source/Audio/Deck.cpp
    Source/Audio/TransitionRack.cpp
    Source/Audio/MixEngine.cpp
)

set(BLENDY_ENGINE_INCLUDES
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/GridTransitionRack/Source
)

set(BLENDY_COMMON_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=1
)

# ---------------------------------------------------------------------------
# GUI application
# ---------------------------------------------------------------------------
if(BLENDY_BUILD_APP)
    juce_add_gui_app(Blendy
        PRODUCT_NAME "Blendy"
        COMPANY_NAME "Ibrahim Zid"
        BUNDLE_ID "com.ibrahimzid.blendy"
        VERSION ${PROJECT_VERSION}
        MICROPHONE_PERMISSION_ENABLED FALSE
        DOCUMENT_EXTENSIONS "wav" "aiff" "aif" "mp3" "flac" "ogg" "m4a"
    )

    target_sources(Blendy PRIVATE
        Source/Main.cpp
        Source/MainComponent.cpp
        Source/UI/BlendyLookAndFeel.cpp
        Source/UI/DeckView.cpp
        Source/UI/WaveformView.cpp
        ${BLENDY_ENGINE_SOURCES}
    )

    target_include_directories(Blendy PRIVATE ${BLENDY_ENGINE_INCLUDES})

    target_compile_definitions(Blendy PRIVATE
        ${BLENDY_COMMON_DEFINITIONS}
        JUCE_STANDALONE_APPLICATION=1
    )

    target_link_libraries(Blendy PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )

    if(APPLE)
        set_target_properties(Blendy PROPERTIES
            XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
            XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
            XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
        )
    endif()
endif()

# ---------------------------------------------------------------------------
# Offline verification harness (no GUI, no audio device): used by CI and by
# local measurement runs.
# ---------------------------------------------------------------------------
juce_add_console_app(blendy_selftest PRODUCT_NAME "blendy_selftest")

target_sources(blendy_selftest PRIVATE
    Tests/SelfTest.cpp
    ${BLENDY_ENGINE_SOURCES}
)

target_include_directories(blendy_selftest PRIVATE ${BLENDY_ENGINE_INCLUDES})

target_compile_definitions(blendy_selftest PRIVATE
    ${BLENDY_COMMON_DEFINITIONS}
    JUCE_STANDALONE_APPLICATION=1
)

target_link_libraries(blendy_selftest PRIVATE
    juce::juce_audio_formats
    juce::juce_dsp
PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)
