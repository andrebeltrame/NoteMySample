cmake_minimum_required(VERSION 3.22)

# These have to precede project().  project() creates the cache entries itself
# during platform setup, and a later `set(... CACHE STRING ...)` without FORCE
# is silently a no-op -- which produced a macOS binary containing only the
# build machine's own architecture.  Harmless on Linux and Windows.
set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "macOS build architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

project(NoteMySample VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(NMS_BUILD_TESTS "Build the analysis test runner" ON)

# ---------------------------------------------------------------------------
# JUCE.  Point NMS_JUCE_PATH at an existing checkout to skip the download.
# ---------------------------------------------------------------------------
set(NMS_JUCE_PATH "" CACHE PATH "Path to an existing JUCE checkout")

if(NMS_JUCE_PATH)
    add_subdirectory(${NMS_JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
# The analysis layer is a plain C++ library with no JUCE dependency, so the DSP
# can be exercised by the test runner without spinning up a plugin host.
# ---------------------------------------------------------------------------
add_library(nms_analysis STATIC
    Source/Analysis/AnalysisEngine.cpp
    Source/Analysis/ChordDetector.cpp
    Source/Analysis/ChromaAnalyzer.cpp
    Source/Analysis/Fft.cpp
    Source/Analysis/KeyDetector.cpp
    Source/Analysis/MusicNames.cpp
    Source/Analysis/YinPitchDetector.cpp)

target_include_directories(nms_analysis PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source)
set_target_properties(nms_analysis PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------
# The plugin
# ---------------------------------------------------------------------------
# AU builds only on macOS; the rest are cross-platform.
set(NMS_FORMATS VST3 Standalone)

if(APPLE)
    list(APPEND NMS_FORMATS AU)
endif()

juce_add_plugin(NoteMySample
    # COMPANY_NAME is what a DAW files the plug-in under: Live groups its
    # plug-in browser by manufacturer, so this decides which folder it lands in
    # alongside the rest of the catalogue.
    COMPANY_NAME             "Nowhr Dynamics"
    BUNDLE_ID                com.nowhrdynamics.notemysample
    PLUGIN_MANUFACTURER_CODE Nwhr
    PLUGIN_CODE              Nms1
    FORMATS                  ${NMS_FORMATS}
    PRODUCT_NAME             "NoteMySample"
    IS_SYNTH                 FALSE
    NEEDS_MIDI_INPUT         FALSE
    NEEDS_MIDI_OUTPUT        FALSE
    IS_MIDI_EFFECT           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD  FALSE
    AU_MAIN_TYPE             kAudioUnitType_Effect
    VST3_CATEGORIES          "Analyzer" "Tools")

set(NMS_PLUGIN_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/UI/Theme.cpp
    Source/UI/Theme.h
    Source/UI/TunerDisplay.cpp
    Source/UI/TunerDisplay.h
    Source/UI/ChromaDisplay.cpp
    Source/UI/ChromaDisplay.h
    Source/UI/ChordTimelineDisplay.cpp
    Source/UI/ChordTimelineDisplay.h
    Source/UI/ReadoutPanel.cpp
    Source/UI/ReadoutPanel.h)

foreach(target NoteMySample)
    target_sources(${target} PRIVATE ${NMS_PLUGIN_SOURCES})

    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_REPORT_APP_USAGE=0)

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # The Linux build is for CI and for headless plugin validation; skipping
        # the audio backends keeps ALSA and JACK development headers off the
        # list of things a contributor has to install.
        target_compile_definitions(${target} PUBLIC JUCE_ALSA=0 JUCE_JACK=0)
    endif()

    target_link_libraries(${target}
        PRIVATE
            nms_analysis
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endforeach()

# ---------------------------------------------------------------------------
# Preview renderer: paints the editor to a PNG without a plugin host, which is
# how the screenshot in the README is produced and a quick way to check a layout
# change on a machine with no DAW.
# ---------------------------------------------------------------------------
option(NMS_BUILD_PREVIEW "Build the offline editor preview renderer" OFF)

if(NMS_BUILD_PREVIEW)
    juce_add_console_app(nms_preview PRODUCT_NAME "NoteMySamplePreview")
    target_sources(nms_preview PRIVATE Tools/RenderPreview.cpp)
    # The renderer has to pump the message loop by hand so the editor's timer
    # fires; that needs modal loops, which plugin builds rightly forbid.
    target_compile_definitions(nms_preview PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(nms_preview
        PRIVATE
            NoteMySample
            nms_analysis
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags)
endif()

# ---------------------------------------------------------------------------
# Host-side scanner: loads the built plug-in the way a DAW does.  Useful for
# telling "the host never found it" apart from "the host found it and refused".
# ---------------------------------------------------------------------------
option(NMS_BUILD_SCANNER "Build the VST3 scanner/validator tool" OFF)

if(NMS_BUILD_SCANNER)
    juce_add_console_app(nms_scan PRODUCT_NAME "NoteMySampleScan")
    target_sources(nms_scan PRIVATE Tools/ScanPlugin.cpp)
    target_compile_definitions(nms_scan PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_VST=0
        JUCE_PLUGINHOST_AU=0
        # Without these juce_gui_extra pulls in GTK for its web browser
        # component, which a console scanner has no use for.
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(nms_scan
        PRIVATE juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(NMS_BUILD_TESTS)
    enable_testing()
    add_executable(nms_analysis_tests Tests/AnalysisTests.cpp)
    target_link_libraries(nms_analysis_tests PRIVATE nms_analysis)
    add_test(NAME analysis COMMAND nms_analysis_tests)
endif()
