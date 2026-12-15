cmake_minimum_required(VERSION 3.22)

project(FMSynth VERSION 1.0.0)

# Link the C runtime statically so a Windows host does not need the
# VC++ 2015-2022 redistributable installed. Set before the JUCE targets
# exist so every JUCE module links against the same runtime.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Byte-reproducible binaries. Without /Brepro the linker stamps the build time
# into the PE header (and the compiler stamps its objects), so two builds of
# the same source differed by a handful of bytes and the CI dist commit
# churned on every run. BuildStamp.h pins the __DATE__/__TIME__ strings JUCE
# records, and is force-included because /D does not override them.
if(MSVC)
    add_compile_options(/Brepro)
    add_link_options(/Brepro)
    add_compile_options("/FI${CMAKE_CURRENT_SOURCE_DIR}/Source/BuildStamp.h")
endif()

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

# Set the runtime on the plug-in target itself as well as the variable above,
# so no CMake scope can leave it on the dynamic CRT.
if(MSVC)
    set_property(TARGET FMSynth PROPERTY MSVC_RUNTIME_LIBRARY
                 "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

target_sources(FMSynth
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/SynthVoice.cpp
        Source/SynthVoice.h
        Source/PresetManager.cpp
        Source/PresetManager.h
        Source/BuildStamp.h
        Source/FxParameters.h
        Source/SynthPresets.h
        Source/SmooveTempoSync.h
        Source/SmooveAutoGain.h
        Source/SmooveLfo.h
        Source/SmooveModMatrix.h
        Source/ModMatrixCard.h
        Source/SmooveEq.h
        Source/SmooveFxChain.h
        Source/SmooveFormat.h
        Source/SmooveWavetable.h
        Source/SmooveWavetableLoader.h
        Source/SmooveWavetableSerialisation.h
        Source/SmooveLayout.h
        Source/SmooveLookAndFeel.h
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

#== Logo asset ==============================================================
# Embed the logo when the PNG is present, so the plug-in needs no external file.
# Without it the editor draws a text fallback.
set(SMOOVE_LOGO_FILE "${CMAKE_CURRENT_SOURCE_DIR}/Source/Assets/smoove-logo.png")

if(EXISTS "${SMOOVE_LOGO_FILE}")
    juce_add_binary_data(FMSynthBinaryData SOURCES "${SMOOVE_LOGO_FILE}")
    target_link_libraries(FMSynth PRIVATE FMSynthBinaryData)
    target_compile_definitions(FMSynth PRIVATE SMOOVE_HAS_LOGO=1)
else()
    target_compile_definitions(FMSynth PRIVATE SMOOVE_HAS_LOGO=0)
endif()

#== Offline DSP regression tests =============================================
# A tiny console runner over the voice DSP and the shared value formatter,
# so a CI run can catch broken audio maths without a plug-in host.
option(FMSYNTH_BUILD_TESTS "Build the offline DSP regression tests" ON)

if(FMSYNTH_BUILD_TESTS)
    juce_add_console_app(SmooveTests PRODUCT_NAME "SmooveTests")

    target_sources(SmooveTests
        PRIVATE
            Source/Tests/SmooveTests.cpp
            Source/SynthVoice.cpp
            Source/PresetManager.cpp
    )
    target_include_directories(SmooveTests PRIVATE Source)

    target_compile_definitions(SmooveTests
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
    )

    target_link_libraries(SmooveTests
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    enable_testing()
    add_test(NAME smoove-dsp COMMAND SmooveTests)

    # Golden-render test over the FX rack. The chain is GUI-free, so this
    # target needs only juce_dsp and runs without a plug-in host.
    juce_add_console_app(SmooveFxGoldenTests PRODUCT_NAME "SmooveFxGoldenTests")

    target_sources(SmooveFxGoldenTests
        PRIVATE
            Source/Tests/SmooveFxGoldenTests.cpp
    )
    target_include_directories(SmooveFxGoldenTests PRIVATE Source)

    target_compile_definitions(SmooveFxGoldenTests
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
    )

    target_link_libraries(SmooveFxGoldenTests
        PRIVATE
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    add_test(NAME smoove-fx-golden
             COMMAND SmooveFxGoldenTests "${CMAKE_CURRENT_SOURCE_DIR}/Source/Tests/GoldFx.txt")

    # CPU and RAM profile for a lightweight host. It renders the same voice ->
    # FX -> auto-gain path as the plug-in and enforces a minimum real-time
    # factor and a maximum engine memory footprint.
    juce_add_console_app(SmoovePerf PRODUCT_NAME "SmoovePerf")

    target_sources(SmoovePerf
        PRIVATE
            Source/Tests/SmoovePerf.cpp
            Source/SynthVoice.cpp
    )
    target_include_directories(SmoovePerf PRIVATE Source)

    target_compile_definitions(SmoovePerf
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
    )

    target_link_libraries(SmoovePerf
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    add_test(NAME smoove-perf COMMAND SmoovePerf)

    # Plug-in-level checks that need the real processor and editor: host state
    # and program order, and the wave menus of the real editor. Runs on a
    # desktop session (the Windows runner has one).
    juce_add_console_app(SmoovePluginTests PRODUCT_NAME "SmoovePluginTests")

    target_sources(SmoovePluginTests
        PRIVATE
            Source/Tests/SmoovePluginTests.cpp
            Source/PluginProcessor.cpp
            Source/PluginEditor.cpp
            Source/SynthVoice.cpp
            Source/PresetManager.cpp
    )
    target_include_directories(SmoovePluginTests PRIVATE Source)

    target_compile_definitions(SmoovePluginTests
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            SMOOVE_HAS_LOGO=0
    )

    target_link_libraries(SmoovePluginTests
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    add_test(NAME smoove-plugin COMMAND SmoovePluginTests)
endif()
