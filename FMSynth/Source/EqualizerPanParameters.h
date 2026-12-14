#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace smoove::dsp
{

inline void addEqualizerPanParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using NR  = juce::NormalisableRange<float>;

    layout.add(std::make_unique<APF>(
        "eqPanFreq", "EQ Freq", NR(20.0f, 20000.0f, 1.0f, 0.25f), 1000.0f));

    layout.add(std::make_unique<APF>(
        "eqPanLevel", "EQ Level", NR(-18.0f, 18.0f, 0.1f), 0.0f));

    layout.add(std::make_unique<APF>(
        "eqPanQ", "EQ Q", NR(0.25f, 10.0f, 0.01f, 0.45f), 1.0f));

    layout.add(std::make_unique<APF>(
        "eqPanTone", "EQ Tone", NR(-12.0f, 12.0f, 0.1f), 0.0f));

    layout.add(std::make_unique<APF>(
        "eqPanLR", "Pan L-R", NR(-1.0f, 1.0f, 0.01f), 0.0f));

    layout.add(std::make_unique<APF>(
        "eqPanWidth", "EQ Width", NR(0.0f, 1.0f, 0.01f), 0.5f));

    layout.add(std::make_unique<APB>(
        "eqPanEnabled", "Equalizer / Pan On", true));
}

} // namespace smoove::dsp