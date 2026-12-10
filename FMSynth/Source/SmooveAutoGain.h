#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>

namespace smoove::dsp
{
    /** Keeps the master signal below a safe peak. The gain moves per sample,
        so a level change between blocks never steps the signal. A gain step
        once per block is a click. */
    class AutoGain
    {
    public:
        static constexpr float targetPeak = 0.9f;
        static constexpr double rampSeconds = 0.02;

        void prepare (double sampleRate) noexcept
        {
            const double sr = sampleRate > 0.0 ? sampleRate : 44100.0;
            coeff = (float) (1.0 - std::exp (-1.0 / (sr * rampSeconds)));
            reset();
        }

        void reset() noexcept { gain = 1.0f; }

        /** Applies the gain in place. peak is the peak of the buffer before
            the gain is applied. */
        void process (juce::AudioBuffer<float>& buffer, float peak, bool enabled) noexcept
        {
            const int numSamples  = buffer.getNumSamples();
            const int numChannels = buffer.getNumChannels();

            if (numSamples <= 0 || numChannels <= 0)
                return;

            const float desired = (enabled && peak > targetPeak && peak > 1.0e-6f)
                                    ? targetPeak / peak : 1.0f;

            float* left  = buffer.getWritePointer (0);
            float* right = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

            for (int i = 0; i < numSamples; ++i)
            {
                gain += (desired - gain) * coeff;

                left[i] *= gain;

                if (right != nullptr)
                    right[i] *= gain;
            }
        }

        float getGain() const noexcept { return gain; }

    private:
        float gain  = 1.0f;
        float coeff = 0.0f;
    };
} // namespace smoove::dsp
