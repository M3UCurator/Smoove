#pragma once
#pragma GCC optimize ("O3,unroll-loops")

#include <juce_core/juce_core.h>

#include <cmath>

//==============================================================================
namespace smoove::dsp
{
    /** A 4096-point sine table. The voice and the chorus call it millions of
        times per second; std::sin is far too slow for that hot path. Linear
        interpolation keeps the error below -80 dB, which is inaudible. */
    struct SineTable
    {
        static constexpr int size = 4096;
        float values[size + 1] {};

        SineTable() noexcept
        {
            for (int i = 0; i <= size; ++i)
                values[i] = std::sin (juce::MathConstants<float>::twoPi
                                      * (float) i / (float) size);
        }
    };

    inline const SineTable& sineTable() noexcept
    {
        static const SineTable table;
        return table;
    }

    /** sin (twoPi * phase), where phase is in cycles. */
    inline float fastSin (float phase) noexcept
    {
        if (! (phase >= 0.0f && phase < 1.0f))
        {
            const int whole = (int) phase;
            phase -= (float) whole;
            if (phase < 0.0f)
                phase += 1.0f;
            if (phase >= 1.0f)
                phase -= 1.0f;
        }

        const float scaled = phase * (float) SineTable::size;
        const int index = (int) scaled;
        const float* values = sineTable().values;

        return values[index] + (values[index + 1] - values[index]) * (scaled - (float) index);
    }
}
