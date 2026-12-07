#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace smoove::params
{

inline void addFxParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    using APF = juce::AudioParameterFloat;
    using APC = juce::AudioParameterChoice;
    using APB = juce::AudioParameterBool;
    using NR  = juce::NormalisableRange<float>;

    // Chorus
    layout.add(std::make_unique<APF>("chorusRate",     "Chorus Rate",     NR(0.05f, 10.0f, 0.01f, 0.45f), 1.4f));
    layout.add(std::make_unique<APF>("chorusDepth",    "Chorus Depth",    NR(0.0f,  1.0f,  0.001f), 0.35f));
    layout.add(std::make_unique<APF>("chorusMix",      "Chorus Mix",      NR(0.0f,  1.0f,  0.001f), 0.0f));
    layout.add(std::make_unique<APC>("chorusVoices",   "Chorus Voices",   juce::StringArray { "Off", "2", "3", "4" }, 0));
    layout.add(std::make_unique<APF>("chorusSpread",   "Chorus Spread",   NR(0.0f,  1.0f,  0.001f), 0.75f));
    layout.add(std::make_unique<APF>("chorusFeedback", "Chorus Feedback", NR(0.0f,  0.75f, 0.001f), 0.0f));
    layout.add(std::make_unique<APF>("chorusLowCut",   "Chorus Low Cut",  NR(20.0f, 500.0f, 1.0f, 0.40f), 120.0f));

    // Equaliser (3-Band Parametric)
    layout.add(std::make_unique<APF>("eqLowFreq",  "EQ Low Freq",  NR(30.0f,  400.0f,  1.0f, 0.45f), 120.0f));
    layout.add(std::make_unique<APF>("eqLowGain",  "EQ Low Gain",  NR(-12.0f, 12.0f,   0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqMidFreq",  "EQ Mid Freq",  NR(200.0f, 6000.0f, 1.0f, 0.40f), 1200.0f));
    layout.add(std::make_unique<APF>("eqMidGain",  "EQ Mid Gain",  NR(-12.0f, 12.0f,   0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqMidQ",     "EQ Mid Q",     NR(0.3f,   6.0f,    0.05f, 0.50f), 1.0f));
    layout.add(std::make_unique<APF>("eqHighFreq", "EQ High Freq", NR(2000.0f,16000.0f,1.0f, 0.45f), 8000.0f));
    layout.add(std::make_unique<APF>("eqHighGain", "EQ High Gain", NR(-12.0f, 12.0f,   0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqMix",      "EQ Mix",      NR(0.0f,   1.0f,    0.001f), 1.0f));
    layout.add(std::make_unique<APB>("eqBypass",   "EQ Bypass",   false));

    // Tempo-Synced Delay
    layout.add(std::make_unique<APB>("delaySync",     "Delay Sync",     true));
    layout.add(std::make_unique<APC>("delayDiv",      "Delay Division", juce::StringArray { "1/1", "1/2", "1/4", "1/4D", "1/8", "1/8D", "1/8T", "1/16" }, 2));
    layout.add(std::make_unique<APF>("delayTime",     "Delay Time",     NR(0.01f, 2.0f,  0.001f, 0.40f), 0.25f));
    layout.add(std::make_unique<APF>("delayFeedback", "Delay Feedback", NR(0.0f,  0.92f, 0.001f), 0.35f));
    layout.add(std::make_unique<APF>("delayDamping",  "Delay Damping",  NR(0.0f,  1.0f,  0.001f), 0.30f));
    layout.add(std::make_unique<APB>("delayPingPong", "Delay PingPong", false));
    layout.add(std::make_unique<APF>("delayWidth",    "Delay Width",    NR(0.0f,  1.0f,  0.001f), 0.80f));
    layout.add(std::make_unique<APF>("delayMix",      "Delay Mix",      NR(0.0f,  1.0f,  0.001f), 0.0f));
    layout.add(std::make_unique<APB>("delayBypass",   "Delay Bypass",   false));

    // Drive / Saturation
    layout.add(std::make_unique<APC>("satType",       "Saturation Type",   juce::StringArray { "Off", "Soft Tube", "Warm Tape", "Hard Clip" }, 0));
    layout.add(std::make_unique<APF>("satDrive",      "Saturation Drive",  NR(0.0f, 1.0f, 0.001f, 0.65f), 0.0f));
    layout.add(std::make_unique<APF>("satTone",       "Saturation Tone",   NR(0.0f, 1.0f, 0.001f), 0.50f));
    layout.add(std::make_unique<APF>("satMix",        "Saturation Mix",    NR(0.0f, 1.0f, 0.001f), 1.0f));
    layout.add(std::make_unique<APF>("satBias",       "Saturation Bias",   NR(0.0f, 1.0f, 0.001f), 0.0f));
    layout.add(std::make_unique<APC>("satPostFilter", "Sat Post-Filter",   juce::StringArray { "Off", "LP 16kHz", "LP 12kHz", "LP 8kHz" }, 0));

    // Master Output & Limiter
    layout.add(std::make_unique<APF>("masterGain",    "Master Gain",    NR(-24.0f, 12.0f, 0.1f), -4.0f));
    layout.add(std::make_unique<APB>("masterClip",    "Master Clip",    true));
    layout.add(std::make_unique<APF>("masterCeiling", "Master Ceiling", NR(-6.0f,  0.0f,  0.1f), 0.0f));
    layout.add(std::make_unique<APF>("masterRelease", "Master Release", NR(0.01f,  0.50f, 0.001f, 0.45f), 0.15f));
    layout.add(std::make_unique<APF>("masterMix",     "Master Mix",     NR(0.0f,   1.0f,  0.001f), 1.0f));
}

} // namespace smoove::params
