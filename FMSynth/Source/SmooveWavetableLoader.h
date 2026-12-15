#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <memory>

#include "SmooveWavetable.h"

namespace smoove::dsp
{
    /** Loads a .wav file into one single-cycle table. The file is mixed to
        mono, resampled across the cycle, seam-smoothed, and peak-normalised.
        Call this on the message thread, not on the audio thread. */
    inline bool loadWavetableFromFile (const juce::File& file, Wavetable& target,
                                       juce::String& error)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr)
        {
            error = "Cannot read this WAV file";
            return false;
        }

        if (reader->numChannels == 0 || reader->lengthInSamples <= 0)
        {
            error = "The WAV file is empty";
            return false;
        }

        // Keep only the first five seconds, so a long file cannot stall the UI.
        // Also cap the sample count in case a file reports an absurd rate.
        const double readerRate = reader->sampleRate > 0.0 ? reader->sampleRate : 44100.0;
        const juce::int64 capSamples = juce::jmin (
            (juce::int64) (readerRate * 5.0), (juce::int64) 2000000);
        const juce::int64 totalSamples = juce::jmin (reader->lengthInSamples, capSamples);

        if (totalSamples < 2)
        {
            error = "The WAV file is too short";
            return false;
        }

        const int numChannels = juce::jlimit (1, 2, (int) reader->numChannels);
        const int length = (int) totalSamples;

        juce::AudioBuffer<float> source (numChannels, length);
        source.clear();

        if (! reader->read (&source, 0, length, 0, true, numChannels > 1))
        {
            error = "Cannot read this WAV file";
            return false;
        }

        // Mono mix: average left and right (a mono file keeps channel 0).
        // Channels above two are ignored.
        if (numChannels > 1)
        {
            auto* left = source.getWritePointer (0);
            const auto* right = source.getReadPointer (1);

            for (int i = 0; i < length; ++i)
                left[i] = 0.5f * (left[i] + right[i]);
        }

        const auto* mono = source.getReadPointer (0);
        auto table = std::make_shared<Wavetable::Table>();

        for (int i = 0; i < Wavetable::tableSize; ++i)
        {
            const double pos = (double) i / (double) Wavetable::tableSize * (double) length;
            const int i0 = juce::jlimit (0, length - 1, (int) pos);
            const int i1 = juce::jlimit (0, length - 1, i0 + 1);
            const float frac = (float) (pos - (double) i0);
            const float a = mono[i0];
            const float b = mono[i1];
            table->data[(size_t) i] = a + (b - a) * frac;
        }

        // Remove DC so the table is centred on zero and uses the full range.
        // A constant or mostly-offset file then becomes silent or balanced.
        float mean = 0.0f;

        for (const float v : table->data)
            mean += v;

        mean /= (float) Wavetable::tableSize;

        for (auto& v : table->data)
            v -= mean;

        // Smooth the loop seam. A file that does not start and end at the same
        // value would click once per cycle when the table wraps. A short cosine
        // taper on both ends brings them to zero without touching the body.
        const int seamFade = juce::jmin (32, Wavetable::tableSize / 8);

        for (int i = 0; i < seamFade; ++i)
        {
            const float phase = (float) i / (float) seamFade;
            const float gain = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::pi * phase));
            table->data[(size_t) i] *= gain;
            table->data[(size_t) (Wavetable::tableSize - 1 - i)] *= gain;
        }

        float peak = 0.0f;

        for (const float v : table->data)
            peak = juce::jmax (peak, std::abs (v));

        // Treat anything below -80 dBFS as silent. This also catches the tiny
        // 16-bit rounding residue left by an anti-phase stereo mix, which would
        // otherwise be normalised up to full scale.
        if (peak < 1.0e-4f)
        {
            error = "The WAV file is silent";
            return false;
        }

        const float norm = 1.0f / peak;

        for (auto& v : table->data)
            v *= norm;

        target.setTable (table);
        error.clear();
        return true;
    }
}
