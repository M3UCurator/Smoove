#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>

namespace smoove::dsp
{
    /** Used whenever the host does not report a usable tempo. */
    inline constexpr double defaultFallbackBpm = 120.0;

    struct TempoInfo
    {
        double bpm = defaultFallbackBpm;
    };

    /** Allocation-free host tempo query with a musical BPM fallback. */
    inline TempoInfo queryTempoInfo (juce::AudioPlayHead* playHead) noexcept
    {
        TempoInfo info;

        if (playHead != nullptr)
        {
            if (auto position = playHead->getPosition())
            {
                if (auto hostBpm = position->getBpm())
                {
                    if (*hostBpm > 20.0 && *hostBpm < 400.0)
                        info.bpm = *hostBpm;
                }
            }
        }

        return info;
    }
}
