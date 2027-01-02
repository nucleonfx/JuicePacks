cmake_minimum_required(VERSION 3.22)
# The one version number. The card reads it from here: after a change run tools/juice_art.py
# (tests/unit_test.cpp notices when that was forgotten).
project(JuiceFactory VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static MSVC runtime: the plugin runs without the VC++ redistributable installed
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE: a local checkout if JUCE_DIR is given, otherwise downloaded.
set(JUCE_GIT_TAG "8.0.18-security" CACHE STRING "JUCE tag to fetch when JUCE_DIR is not set")
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                              GIT_TAG ${JUCE_GIT_TAG} GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

set(RACK_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
set(RACK_SOURCES Source/rack/UnitContract.h Source/rack/Keypad.h Source/rack/UnitRunner.h Source/rack/KnobGesture.h Source/rack/KeyRepeat.h
                 Source/rack/UnitHost.h Source/rack/PluginBase.h Source/rack/HostParameters.h Source/rack/UnitEditor.h Source/rack/UnitEditor.cpp
                 Source/rack/LcdFont.h Source/rack/LcdText.h Source/rack/Readout.h Source/rack/ReadoutFont.h Source/rack/GlyphText.h Source/rack/ScaledImage.h)

option(RACK_BUILD_TOOLS "Build the headless JUCE test and render tools" OFF)

#==============================================================================
# Juice Factory: the effects rack, four units in one window (Source/juice). Code and bundle ID are fixed from version 1.0 on: never change them.
juce_add_plugin(JuiceFactory
    VERSION ${PROJECT_VERSION} COMPANY_NAME "Nucleon FX" BUNDLE_ID com.nucleonfx.juicefactory PLUGIN_MANUFACTURER_CODE Nufx PLUGIN_CODE JuFa
    PRODUCT_NAME "Juice Factory" FORMATS VST3 AU VST3_CATEGORIES Fx AU_MAIN_TYPE kAudioUnitType_Effect
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE COPY_PLUGIN_AFTER_BUILD FALSE)
file(GLOB JUICE_ART CONFIGURE_DEPENDS Resources/juice/*.json Resources/juice/art/*.jpg Resources/juice/art/*.png)
juce_add_binary_data(JuiceFactoryData HEADER_NAME JuiceFactoryBinary.h NAMESPACE JuiceFactoryBinary SOURCES ${JUICE_ART})
set_target_properties(JuiceFactoryData PROPERTIES POSITION_INDEPENDENT_CODE ON)
set(JUICE_SOURCES Source/juice/JuicePlugin.cpp Source/juice/JuiceProcessor.cpp Source/juice/JuiceProcessor.h Source/juice/JuiceEditor.cpp Source/juice/JuiceEditor.h
                  Source/juice/JuiceRow.h Source/juice/JuicePresets.h)
target_sources(JuiceFactory PRIVATE ${JUICE_SOURCES} ${RACK_SOURCES})
target_include_directories(JuiceFactory PRIVATE Source)
target_compile_definitions(JuiceFactory PUBLIC ${RACK_DEFS})
target_link_libraries(JuiceFactory PRIVATE JuiceFactoryData juce::juce_audio_utils juce::juce_audio_processors
                                   PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if(RACK_BUILD_TOOLS)
    foreach(tool juice_plugin_test juice_render)
        juce_add_console_app(${tool} PRODUCT_NAME ${tool})
        target_include_directories(${tool} PRIVATE Source tests)
        target_compile_definitions(${tool} PRIVATE ${RACK_DEFS} RACK_TEST_HOOKS=1 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_ALSA=0 JUCE_JACK=0)
        target_link_libraries(${tool} PRIVATE JuiceFactoryData juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)
    endforeach()
    target_sources(juice_plugin_test PRIVATE tests/juice_plugin_test.cpp ${JUICE_SOURCES} ${RACK_SOURCES})
    target_sources(juice_render PRIVATE tools/render_juice.cpp ${JUICE_SOURCES} ${RACK_SOURCES})
endif()
if(RACK_BUILD_TOOLS)
    # loads the finished .vst3 files as a host does
    juce_add_console_app(vst3_host_test PRODUCT_NAME vst3_host_test)
    target_sources(vst3_host_test PRIVATE tests/vst3_host_test.cpp)
    target_compile_definitions(vst3_host_test PRIVATE ${RACK_DEFS} JUCE_PLUGINHOST_VST3=1 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0
                               JUCE_USE_XCURSOR=0 JUCE_ALSA=0 JUCE_JACK=0)
    target_link_libraries(vst3_host_test PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)
endif()

#==============================================================================
# JUCE-free tests (also built and run by CI on MSVC and Apple clang)
#   unit_test      contract, keypad, LCD text, gesture state machine, exit area, mapping of the detune unit, the tables of all units, version numbers
#   detune_test    detune engine
#   reverb_engine_test   reverb engine
#   reverb_test    the two reverb units: decay in seconds, bypass with tail, limits, clicks
#   rack_test      Juice Factory's audio row and presets: against the four units one after the other, switches, clicks, levels
#   delay_test     Delay unit: against the offline reference and the formulas, tempo, changes while playing, bypass, stability
foreach(t rack_test unit_test detune_test delay_test reverb_engine_test reverb_test)
    add_executable(${t} EXCLUDE_FROM_ALL tests/${t}.cpp)
    target_include_directories(${t} PRIVATE Source Source/dsp tests)
endforeach()
target_compile_definitions(unit_test PRIVATE RACK_ROOT="${CMAKE_SOURCE_DIR}")
