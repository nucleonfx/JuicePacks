cmake_minimum_required(VERSION 3.22)
# The one version number of the five plugins. The cards read it from here: after a change run tools/unit_art.py
# (tests/unit_test.cpp notices when that was forgotten).
project(JuicePacks VERSION 1.0.0 LANGUAGES C CXX)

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

# One single plugin per unit, all on the generic wrapper (Source/rack/UnitPlugin.cpp). Per unit: Source/<name>/<Name>Module.h (contract) and
# Resources/<name> (tools/unit_art.py).
#   rack_add_unit_plugin(<Target> NAME <name> MODULE <Name> PRODUCT "<name in the DAW>" CODE <4 chars> BUNDLE <id> CATEGORY "<vst3 cat>" ENGINE <files>)
# Tools (RACK_BUILD_TOOLS=ON): <name>_plugin_test (tests/<name>_plugin_test.cpp) and <name>_render (tools/render_unit.cpp).
function(rack_add_unit_plugin target)
    cmake_parse_arguments(U "" "NAME;MODULE;PRODUCT;CODE;BUNDLE;CATEGORY" "ENGINE" ${ARGN})
    set(sources Source/rack/UnitPlugin.cpp Source/rack/UnitProcessor.h Source/${U_NAME}/${U_MODULE}Module.h ${U_ENGINE} ${RACK_SOURCES})
    set(unit RACK_UNIT_HEADER="${U_NAME}/${U_MODULE}Module.h" RACK_UNIT=${U_NAME}::Module)
    juce_add_plugin(${target}
        VERSION ${PROJECT_VERSION}
        COMPANY_NAME "Nucleon FX"
        BUNDLE_ID ${U_BUNDLE}
        PLUGIN_MANUFACTURER_CODE Nufx
        PLUGIN_CODE ${U_CODE}
        PRODUCT_NAME "${U_PRODUCT}"
        FORMATS VST3 AU
        VST3_CATEGORIES Fx "${U_CATEGORY}"
        AU_MAIN_TYPE kAudioUnitType_Effect
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    set(res Resources/${U_NAME})
    juce_add_binary_data(${target}Data HEADER_NAME UnitBinary.h NAMESPACE UnitBinary SOURCES
        ${res}/layout.json ${res}/art/panel@2x.png ${res}/art/dimple@2x.png ${res}/art/settings@2x.png ${res}/art/credits@2x.png)
    set_target_properties(${target}Data PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_sources(${target} PRIVATE ${sources})
    target_include_directories(${target} PRIVATE Source)
    target_compile_definitions(${target} PUBLIC ${RACK_DEFS} PRIVATE ${unit})
    target_link_libraries(${target}
        PRIVATE ${target}Data juce::juce_audio_utils juce::juce_audio_processors
        PUBLIC  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    if(RACK_BUILD_TOOLS)
        foreach(kind plugin_test render)
            set(tool ${U_NAME}_${kind})
            juce_add_console_app(${tool} PRODUCT_NAME ${tool})
            if(kind STREQUAL "plugin_test")
                target_sources(${tool} PRIVATE tests/${U_NAME}_plugin_test.cpp ${sources})
            else()
                target_sources(${tool} PRIVATE tools/render_unit.cpp ${sources})
            endif()
            target_include_directories(${tool} PRIVATE Source tests)
            target_compile_definitions(${tool} PRIVATE ${RACK_DEFS} ${unit} RACK_TEST_HOOKS=1 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0
                                       JUCE_USE_XCURSOR=0 JUCE_ALSA=0 JUCE_JACK=0)
            target_link_libraries(${tool} PRIVATE ${target}Data juce::juce_audio_utils juce::juce_audio_processors
                                                  juce::juce_recommended_config_flags)
        endforeach()
    endif()
endfunction()

#==============================================================================
# The five single plugins. JF groups them in the plugin list of a DAW; the panel shows the name without JF and type (tools/units/<id>.json).
# Codes and bundle IDs are what a project looks a plugin up by: fixed from version 1.0 on, never change them.
rack_add_unit_plugin(LimeOut
    NAME gate MODULE Gate PRODUCT "JF Lime Out Gate" CODE Lime BUNDLE com.nucleonfx.limeout CATEGORY "Dynamics"
    ENGINE Source/dsp/GateEngine.h)
rack_add_unit_plugin(LemonTwist
    NAME detune MODULE Detune PRODUCT "JF Lemon Twist Detune" CODE Lemo BUNDLE com.nucleonfx.lemontwist CATEGORY "Pitch Shift"
    ENGINE Source/dsp/DetuneEngine.h)
rack_add_unit_plugin(CherryEcho
    NAME delay MODULE Delay PRODUCT "JF Cherry Echo Delay" CODE Cher BUNDLE com.nucleonfx.cherryecho CATEGORY "Delay"
    ENGINE Source/dsp/DelayEngine.h)
rack_add_unit_plugin(BlueberryHall
    NAME space MODULE Space PRODUCT "JF Blueberry Hall Reverb" CODE Blue BUNDLE com.nucleonfx.blueberryhall CATEGORY "Reverb"
    ENGINE Source/dsp/ReverbUnit.h Source/dsp/Reverb.h)
rack_add_unit_plugin(GrapeEscape
    NAME ambient MODULE Ambient PRODUCT "JF Grape Escape Ambient" CODE Grap BUNDLE com.nucleonfx.grapeescape CATEGORY "Reverb"
    ENGINE Source/dsp/ReverbUnit.h Source/dsp/Reverb.h)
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
#   gate_test      Gate unit: against a second gate written from the brief, timing, defaults, no flutter, clicks
#   delay_test     Delay unit: against the offline reference and the formulas, tempo, changes while playing, bypass, stability
foreach(t unit_test detune_test delay_test reverb_engine_test reverb_test gate_test)
    add_executable(${t} EXCLUDE_FROM_ALL tests/${t}.cpp)
    target_include_directories(${t} PRIVATE Source Source/dsp tests)
endforeach()
target_compile_definitions(unit_test PRIVATE RACK_ROOT="${CMAKE_SOURCE_DIR}")
