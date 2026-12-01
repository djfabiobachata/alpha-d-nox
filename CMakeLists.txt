cmake_minimum_required (VERSION 3.22)

set (CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project (AlphaDNOX VERSION 1.3.1 LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

option (DNOX_STUB_NEURAL "Developer build: replace the neural core with a stub (no Rust needed)" OFF)
option (DNOX_BUILD_TESTS "Build the engine test program" ON)
set (DNOX_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (otherwise JUCE is downloaded)")
if (APPLE)
    set (DNOX_FORMATS "VST3;AU;Standalone" CACHE STRING "Plugin formats to build")
else ()
    set (DNOX_FORMATS "VST3;Standalone" CACHE STRING "Plugin formats to build")
endif ()

# ---------------------------------------------------------------------------- JUCE
if (DNOX_JUCE_DIR)
    add_subdirectory ("${DNOX_JUCE_DIR}" JUCE EXCLUDE_FROM_ALL)
else ()
    include (FetchContent)
    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable (JUCE)
endif ()

# ---------------------------------------------------------------------------- neural core
if (DNOX_STUB_NEURAL)
    message (WARNING "Alpha D-NOX: STUB neural core - this build does NOT contain DeepFilterNet!")
    add_library (dnox_df STATIC Source/stub/dnox_df_stub.cpp)
    target_include_directories (dnox_df PUBLIC native/dnox_df/include)
    set_target_properties (dnox_df PROPERTIES POSITION_INDEPENDENT_CODE ON)
else ()
    include (cmake/DnoxRust.cmake)
endif ()

# ---------------------------------------------------------------------------- engine
add_library (dnox_engine STATIC Source/dsp/DnoxEngine.cpp Source/dsp/MusicRestorer.cpp)
target_include_directories (dnox_engine PUBLIC Source/dsp)
set_target_properties (dnox_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------- plugin
juce_add_plugin (AlphaDNOX
    COMPANY_NAME "Alpha Audio"
    COMPANY_WEBSITE "https://github.com/djfabiobachata/alpha-d-nox"
    BUNDLE_ID com.alphaaudio.dnox
    PRODUCT_NAME "Alpha D-NOX"
    VERSION ${PROJECT_VERSION}
    PLUGIN_MANUFACTURER_CODE Alfa
    PLUGIN_CODE Dnox
    FORMATS ${DNOX_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Restoration
    AU_MAIN_TYPE kAudioUnitType_Effect
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Alpha D-NOX uses the audio input to remove noise in LIVE mode."
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data (DnoxAssets
    HEADER_NAME DnoxAssets.h
    NAMESPACE DnoxAssets
    SOURCES
        assets/fonts/BlackOpsOne-Regular.ttf
        assets/fonts/Rajdhani-Bold.ttf
        assets/fonts/Rajdhani-SemiBold.ttf
        assets/fonts/ShareTechMono-Regular.ttf)
set_target_properties (DnoxAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources (AlphaDNOX PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/DnoxLookAndFeel.cpp
    Source/ui/Widgets.cpp
    Source/ui/FileBar.cpp
    Source/app/AppSession.cpp
    Source/app/FfmpegTools.cpp)

target_include_directories (AlphaDNOX PRIVATE Source)

target_compile_definitions (AlphaDNOX PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_USE_MP3AUDIOFORMAT=1)

if (DNOX_LINUX_MINIMAL_X11)
    target_compile_definitions (AlphaDNOX PUBLIC JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
endif ()

target_link_libraries (AlphaDNOX
    PRIVATE
        DnoxAssets
        dnox_engine
        dnox_df
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------- command line tool
option (DNOX_BUILD_CLI "Build the dnox command line tool" ON)
if (DNOX_BUILD_CLI)
    add_executable (dnox tools/cli/main.cpp)
    target_include_directories (dnox PRIVATE Source tools/cli)
    target_compile_definitions (dnox PRIVATE DNOX_VERSION="${PROJECT_VERSION}")
    target_link_libraries (dnox PRIVATE dnox_engine dnox_df)
endif ()

# ---------------------------------------------------------------------------- tests
if (DNOX_BUILD_TESTS)
    add_executable (dnox_engine_tests tests/EngineTests.cpp)
    target_link_libraries (dnox_engine_tests PRIVATE dnox_engine dnox_df)
    if (NOT DNOX_STUB_NEURAL)
        target_compile_definitions (dnox_engine_tests PRIVATE DNOX_TEST_REAL_DF=1)
    endif ()
endif ()

# ---------------------------------------------------------------------------- dev tool
option (DNOX_BUILD_SNAPSHOT "Build the editor screenshot tool (developers only)" OFF)
if (DNOX_BUILD_SNAPSHOT)
    juce_add_gui_app (dnox_snapshot PRODUCT_NAME "dnox_snapshot")
    target_sources (dnox_snapshot PRIVATE tools/Snapshot.cpp)
    target_include_directories (dnox_snapshot PRIVATE Source)
    target_link_libraries (dnox_snapshot PRIVATE AlphaDNOX juce::juce_audio_processors juce::juce_gui_basics)
endif ()
