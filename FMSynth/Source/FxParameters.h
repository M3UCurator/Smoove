#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace smoove::params
{

/** The four-stage FX chain:
      TONE & GRIT  ->  CHORUS  ->  DELAY  ->  MASTER POLISH
    Each stage has a small control set and its own on/off switch, except the
    master stage, which is always on. */
inline void addFxParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    using APF = juce::AudioParameterFloat;
    using APC = juce::AudioParameterChoice;
    using APB = juce::AudioParameterBool;
    using NR  = juce::NormalisableRange<float>;

    //== Stage 1: Tone & Grit ================================================
    // Cutting the lows before the chorus and the delay keeps the mud out of
    // the time-based stages. The drive adds analog warmth, not distortion.
    layout.add(std::make_unique<APB>("grit_on",      "Tone & Grit",   false));
    // 0..100 %. Skew 0.65 and the square curve in the shaper keep the low
    // end subtle: 2 % barely colours the signal.
    layout.add(std::make_unique<APF>("grit_drive",   "Drive",
                                     NR(0.0f, 100.0f, 0.1f, 0.65f), 25.0f));
    layout.add(std::make_unique<APF>("grit_tone",    "Tone",          NR(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("grit_low_cut", "Low Cut",       NR(20.0f, 400.0f, 1.0f, 0.40f), 80.0f));

    //== Stage 2: Chorus =====================================================
    layout.add(std::make_unique<APB>("chorus_on",    "Chorus",        false));
    layout.add(std::make_unique<APF>("chorus_rate",  "Rate",          NR(0.1f, 8.0f, 0.01f, 0.45f), 0.8f));
    layout.add(std::make_unique<APF>("chorus_depth", "Depth",         NR(0.0f, 100.0f, 0.1f), 35.0f));
    layout.add(std::make_unique<APF>("chorus_mix",   "Mix",           NR(0.0f, 100.0f, 0.1f), 35.0f));

    //== Stage 3: Delay ======================================================
    layout.add(std::make_unique<APB>("delay_on",       "Delay",      false));
    layout.add(std::make_unique<APB>("delay_sync",     "Sync",       true));
    layout.add(std::make_unique<APC>("delay_div",      "Division",
                                     juce::StringArray { "1/4", "1/8", "1/8D", "1/16" }, 1));
    layout.add(std::make_unique<APF>("delay_time",     "Time",       NR(1.0f, 2000.0f, 1.0f, 0.35f), 350.0f));
    layout.add(std::make_unique<APF>("delay_feedback", "Feedback",   NR(0.0f, 85.0f, 0.1f), 30.0f));
    layout.add(std::make_unique<APF>("delay_mix",      "Mix",        NR(0.0f, 100.0f, 0.1f), 30.0f));
    layout.add(std::make_unique<APB>("delay_ping_pong", "Ping-Pong", false));

    //== Stage 4: Master Polish ==============================================
    layout.add(std::make_unique<APF>("master_gain",    "Gain",       NR(-24.0f, 12.0f, 0.1f), -4.0f));
    layout.add(std::make_unique<APC>("master_mode",    "Output Mode",
                                     juce::StringArray { "Limiter", "Soft Clip" }, 0));
    layout.add(std::make_unique<APF>("master_ceiling", "Ceiling",    NR(-3.0f, 0.0f, 0.1f), -1.0f));
}

} // namespace smoove::params
