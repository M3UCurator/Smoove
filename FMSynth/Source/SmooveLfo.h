#pragma once

#include <juce_core/juce_core.h>

#include "SmooveSine.h"

#include <cmath>

namespace smoove::dsp
{
    /** A tiny allocation-free LFO that can run free or host-synced.
        Waveforms match the UI list:
        0 sine, 1 triangle, 2 saw, 3 square, 4 sample & hold. */
    class Lfo
    {
    public:
        void prepare (double newSampleRate) noexcept
        {
            sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
            reset();
        }

        void setWaveform (int newWave) noexcept      { wave = newWave; }
        void setSync (bool shouldSync) noexcept      { sync = shouldSync; }
        void setFreeRateHz (float hz) noexcept       { freeRateHz = hz; }
        void setDivisionBeats (float beats) noexcept { divisionBeats = beats; }
        void setTempoBpm (double bpm) noexcept       { tempoBpm = bpm; }

        /** Restarts the cycle (and reseeds S&H) on note-on. */
        void reset() noexcept
        {
            phase = 0.0f;
            holdValue = random.nextFloat() * 2.0f - 1.0f;
            lastValue = 0.0f;
        }

        float nextSample() noexcept
        {
            const float rateHz = sync
                ? (float) ((tempoBpm / 60.0) / (double) juce::jmax (0.05f, divisionBeats))
                : freeRateHz;

            phase += juce::jlimit (0.0f, 0.45f, rateHz / (float) sampleRate);

            if (phase >= 1.0f)
            {
                phase -= std::floor (phase);
                holdValue = random.nextFloat() * 2.0f - 1.0f;
            }

            switch (wave)
            {
                case 0:  lastValue = smoove::dsp::fastSin (phase); break;
                case 1:  lastValue = 4.0f * std::abs (phase - 0.5f) - 1.0f; break;
                case 2:  lastValue = 2.0f * phase - 1.0f; break;
                case 3:  lastValue = phase < 0.5f ? 1.0f : -1.0f; break;
                default: lastValue = holdValue; break;
            }

            return lastValue;
        }

    private:
        double sampleRate = 44100.0;
        double tempoBpm   = 120.0;

        float phase         = 0.0f;
        float freeRateHz    = 5.0f;
        float divisionBeats = 1.0f;
        float holdValue     = 0.0f;
        float lastValue     = 0.0f;

        int  wave      = 0;
        bool sync      = false;

        juce::Random random;
    };
}
