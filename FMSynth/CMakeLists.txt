cmake_minimum_required(VERSION 3.22)

project(FMSynth VERSION 1.0.0)

option(FMSYNTH_COPY_PLUGIN_AFTER_BUILD
    "Copy the built plug-in into the system plug-in folder after building" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(FMSynth
    COMPANY_NAME                "AudioDev"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${FMSYNTH_COPY_PLUGIN_AFTER_BUILD}
    PLUGIN_MANUFACTURER_CODE    Adev
    PLUGIN_CODE                 Smoo
    FORMATS                     Standalone VST3
    PRODUCT_NAME                "Smoove"
)

juce_generate_juce_header(FMSynth)

target_sources(FMSynth
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/SynthVoice.cpp
        Source/SynthVoice.h
        Source/PresetManager.cpp
        Source/PresetManager.h
        Source/SynthLookAndFeel.h
        Source/SmooveLayout.h
        Source/SmooveLookAndFeel.h
        Source/SmooveEditorWiring.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
)

target_compile_definitions(FMSynth
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

# MSVC reads our sources as UTF-8 (the header contains characters such as the bullet).
if(MSVC)
    target_compile_options(FMSynth PRIVATE /utf-8)
endif()

target_link_libraries(FMSynth
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
