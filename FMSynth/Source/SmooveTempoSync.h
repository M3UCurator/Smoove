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
        bool hostValid = false;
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
                    {
                        info.bpm = *hostBpm;
                        info.hostValid = true;
                    }
                }
            }
        }

        return info;
    }

    /** Cycles per second for a synced LFO, given a musical division in beats. */
    inline float syncRateHz (double bpm, float divisionBeats) noexcept
    {
        const double beats = juce::jmax (0.05, (double) divisionBeats);
        return (float) ((bpm / 60.0) / beats);
    }
}
