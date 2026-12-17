cmake_minimum_required(VERSION 3.22)
project(OTTer VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(JUCE)

juce_add_plugin(OTTer
    COMPANY_NAME "Otter Collective"
    PLUGIN_MANUFACTURER_CODE Ottr
    PLUGIN_CODE Ot3r
    FORMATS VST3 Standalone
    PRODUCT_NAME "OTTer"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Dynamics
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(OTTerAssets
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES assets/OTTer-mascot.svg)

set(OTTER_SOURCES
    Source/PluginProcessor.cpp
    Source/Audition.cpp
    Source/PluginEditor.cpp
    Source/ui/Theme.cpp
    Source/ui/OtterLookAndFeel.cpp
    Source/ui/Widgets.cpp
    Source/ui/BandMeter.cpp
    Source/ui/Header.cpp
    Source/ui/ReleaseCheck.cpp
    Source/ui/UpdateNotice.cpp
    Source/ui/NerdZone.cpp)

target_sources(OTTer PRIVATE ${OTTER_SOURCES})

set(OTTER_DEFS OTTER_VERSION="${PROJECT_VERSION}" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
               JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(OTTer PUBLIC ${OTTER_DEFS})
if (MSVC)
    target_compile_options(OTTer PRIVATE /utf-8)
endif()

target_link_libraries(OTTer
    PRIVATE OTTerAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)

# ---- tests --------------------------------------------------------------
juce_add_console_app(OTTerTests PRODUCT_NAME "OTTerTests")
target_sources(OTTerTests PRIVATE tests/OTTerTests.cpp tests/VsOtt.cpp ${OTTER_SOURCES})
# JUCE_PLUGINHOST_VST3: the test tool can host a reference plug-in for measurements (tests/VsOtt.cpp)
target_compile_definitions(OTTerTests PRIVATE ${OTTER_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1 OTTER_DEV_ASSETS=1
                                              JUCE_PLUGINHOST_VST3=1)
if (MSVC)
    target_compile_options(OTTerTests PRIVATE /utf-8)
endif()
target_link_libraries(OTTerTests
    PRIVATE OTTerAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
