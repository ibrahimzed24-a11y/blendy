cmake_minimum_required(VERSION 3.22)
project(Blendy VERSION 0.2.0 LANGUAGES C CXX)

# The build string the header shows, kept in step with the project version.
add_compile_definitions(BLENDY_BUILD_STRING="${PROJECT_VERSION}")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

option(BLENDY_BUILD_APP "Build the Blendy GUI application" ON)
option(BLENDY_PLAIN_ENGINE_TARGET "Build the harness with plain CMake targets (no juceaide, headless Linux)" OFF)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)

# The JUCE CMake helpers build `juceaide`, which needs the GUI stack (X11 on
# Linux). When only the offline harness is wanted, populate JUCE without adding
# its project, and compile the audio modules straight into the harness.
if(BLENDY_PLAIN_ENGINE_TARGET)
    FetchContent_GetProperties(JUCE)
    if(NOT juce_POPULATED)
        FetchContent_Populate(JUCE)
    endif()
    set(BLENDY_JUCE_MODULES ${juce_SOURCE_DIR}/modules)
else()
    FetchContent_MakeAvailable(JUCE)
endif()

set(BLENDY_ENGINE_SOURCES
    Source/Analysis/TrackAnalyzer.cpp
    Source/Diagnostics/TrailLog.cpp
    Source/Audio/Deck.cpp
    Source/Audio/DeckFilter.cpp
    Source/Audio/DeckEcho.cpp
    Source/Audio/MasterReverb.cpp
    Source/Audio/TapTempo.cpp
    Source/Audio/SignalsmithTimeStretch.cpp
    Source/Audio/TransitionRack.cpp
    Source/Audio/MixEngine.cpp
    Source/Audio/CueFeed.cpp
    Source/Audio/MasterLimiter.cpp
    Source/Library/LibraryModel.cpp
    Source/Library/FolderWatch.cpp
    Source/Library/Crates.cpp
    Source/Midi/MidiMapping.cpp
    Source/Queue/AutoMixQueue.cpp
)

set(BLENDY_ENGINE_INCLUDES
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/GridTransitionRack/Source
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/signalsmith-stretch
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/signalsmith-linear/include
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/signalsmith-linear
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

set(BLENDY_COMMON_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=1
)

# JUCE 8 renders through Direct2D on Windows by default. The Windows runner has no GPU
# and the windowed app died there before its first line; Direct2D off is the software
# path every Windows machine can run. It is set for every target that builds the app,
# so the app and the proofs it is measured with are the same build.
if(WIN32)
    list(APPEND BLENDY_COMMON_DEFINITIONS JUCE_DIRECT2D=0)
endif()

# Signalsmith Stretch is up to ten times slower when built without optimisation,
# so its translation unit is optimised even in Debug builds.
set_source_files_properties(Source/Audio/SignalsmithTimeStretch.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CONFIG:Debug>:-O2>")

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
        Source/UI/FxView.cpp
        Source/UI/JogWheel.cpp
        Source/UI/LibraryView.cpp
        Source/UI/PreviewWell.cpp
        Source/UI/LevelMeter.cpp
        Source/UI/QueueView.cpp
        Source/UI/WaveformView.cpp
        Source/UI/WaveformStrip.cpp
        Source/Audio/CueDeviceOutput.cpp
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

    # A crash report is only readable if the binary carries symbols, and the app
    # that crashed tonight carried none. Release keeps the optimisation and gains
    # the debug information; the workflow turns it into a dSYM beside the dmg.
    # -g is a GCC/Clang flag; MSVC carries symbols in Release through /Zi, which the
    # recommended config flags already set, so the flag is only added off Windows.
    if(NOT MSVC)
        target_compile_options(Blendy PRIVATE $<$<CONFIG:Release>:-g>)
    endif()
endif()

# ---------------------------------------------------------------------------
# Offline verification harness: no GUI, no audio device. CI runs it on macOS;
# the plain target below runs it on a headless Linux box.
# ---------------------------------------------------------------------------
if(NOT BLENDY_PLAIN_ENGINE_TARGET)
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
endif()

if(BLENDY_PLAIN_ENGINE_TARGET)
    add_executable(blendy_selftest
        Tests/SelfTest.cpp
        Tests/CompilationStamp.cpp
        ${BLENDY_ENGINE_SOURCES}
        ${BLENDY_JUCE_MODULES}/juce_core/juce_core.cpp
        ${BLENDY_JUCE_MODULES}/juce_audio_basics/juce_audio_basics.cpp
        ${BLENDY_JUCE_MODULES}/juce_audio_formats/juce_audio_formats.cpp
        ${BLENDY_JUCE_MODULES}/juce_dsp/juce_dsp.cpp
    )

    target_include_directories(blendy_selftest PRIVATE
        ${BLENDY_ENGINE_INCLUDES}
        ${BLENDY_JUCE_MODULES}
    )

    target_compile_definitions(blendy_selftest PRIVATE
        ${BLENDY_COMMON_DEFINITIONS}
        JUCE_STANDALONE_APPLICATION=1
        JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
        JUCE_MODULE_AVAILABLE_juce_core=1
        JUCE_MODULE_AVAILABLE_juce_audio_basics=1
        JUCE_MODULE_AVAILABLE_juce_audio_formats=1
        JUCE_MODULE_AVAILABLE_juce_dsp=1
        JUCE_USE_FLAC=1
        JUCE_USE_OGGVORBIS=1
        JUCE_USE_MP3AUDIOFORMAT=1
    )

    if(UNIX AND NOT APPLE)
        target_link_libraries(blendy_selftest PRIVATE pthread dl m)
    endif()
endif()

# ---------------------------------------------------------------------------
# Library proof: the same sources as the app, driven by a scripted run that
# imports a real folder, adds and deletes files behind the app's back, presses
# the real chips and rows, and writes the captures plus the measured numbers.
# Not packaged and not shipped; CI runs it on macOS.
# ---------------------------------------------------------------------------
if(BLENDY_BUILD_APP)
    juce_add_gui_app(blendy_library_proof
        PRODUCT_NAME "blendy_library_proof"
        COMPANY_NAME "Ibrahim Zid"
        BUNDLE_ID "com.ibrahimzid.blendy.libraryproof"
        VERSION ${PROJECT_VERSION}
    )

    target_sources(blendy_library_proof PRIVATE
        Tests/LibraryProofMain.cpp
        Source/MainComponent.cpp
        Source/Audio/CueDeviceOutput.cpp
        Source/UI/BlendyLookAndFeel.cpp
        Source/UI/DeckView.cpp
        Source/UI/FxView.cpp
        Source/UI/JogWheel.cpp
        Source/UI/LibraryView.cpp
        Source/UI/PreviewWell.cpp
        Source/UI/LevelMeter.cpp
        Source/UI/QueueView.cpp
        Source/UI/WaveformView.cpp
        Source/UI/WaveformStrip.cpp
        ${BLENDY_ENGINE_SOURCES}
    )

    target_include_directories(blendy_library_proof PRIVATE ${BLENDY_ENGINE_INCLUDES})

    target_compile_definitions(blendy_library_proof PRIVATE
        ${BLENDY_COMMON_DEFINITIONS}
        JUCE_STANDALONE_APPLICATION=1
    )

    target_link_libraries(blendy_library_proof PRIVATE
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
        set_target_properties(blendy_library_proof PROPERTIES
            XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
            XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
            XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
        )
    endif()

    if(NOT MSVC)
        target_compile_options(blendy_library_proof PRIVATE $<$<CONFIG:Release>:-g>)
    endif()
endif()
