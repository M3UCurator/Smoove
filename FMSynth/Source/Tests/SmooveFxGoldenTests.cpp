#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "SmooveFxChain.h"

//==============================================================================
// Golden-render test for the FX rack. A fixed signal is pushed through the
// chain and a small set of audio features is compared with GoldFx.txt. Any
// change that alters the sound (but still compiles) moves a feature and fails.
//==============================================================================
namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int    blockSize  = 256;
    constexpr double seconds    = 2.0;
    constexpr int    numSamples = (int) (sampleRate * seconds);

    struct Features
    {
        float rmsL = 0.0f, rmsR = 0.0f;
        float peakL = 0.0f, peakR = 0.0f;
        float correlation = 0.0f;
        float dcL = 0.0f, dcR = 0.0f;
        float tailRms = 0.0f;
        float centroidHz = 0.0f;
        float lowBand = 0.0f, midBand = 0.0f, highBand = 0.0f;
    };

    void fillInput (juce::AudioBuffer<float>& buffer)
    {
        // A short two-tone burst, then silence, so delay/chorus tails are audible.
        const int burstSamples = (int) (0.30 * sampleRate);
        const int fadeSamples  = (int) (0.005 * sampleRate);

        for (int i = 0; i < numSamples; ++i)
        {
            float v = 0.0f;

            if (i < burstSamples)
            {
                const double t = (double) i / sampleRate;
                v = 0.40f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t)
                  + 0.20f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 660.0 * t);

                if (i < fadeSamples)
                    v *= (float) i / (float) fadeSamples;
                else if (i > burstSamples - fadeSamples)
                    v *= (float) (burstSamples - i) / (float) fadeSamples;
            }

            buffer.setSample (0, i, v);
            buffer.setSample (1, i, v);
        }
    }

    void applyFullFx (smoove::dsp::FxChainParams& p)
    {
        p.chorusVoices = 3;          // 4 voices
        p.chorusRate = 1.1f;
        p.chorusDepth = 0.45f;
        p.chorusMix = 0.35f;
        p.chorusSpread = 0.8f;
        p.chorusFeedback = 0.15f;
        p.chorusLowCut = 150.0f;

        p.eqBypass = false;
        p.eqMix = 1.0f;
        p.eqLowFreq = 120.0f;   p.eqLowGain = 3.0f;
        p.eqMidFreq = 900.0f;   p.eqMidGain = -2.5f; p.eqMidQ = 1.2f;
        p.eqHighFreq = 6000.0f; p.eqHighGain = 2.0f;

        p.delayBypass = false;
        p.delaySync = true;
        p.delayDiv = 4;          // 1/8 note -> 0.25 s at 120 BPM
        p.delayFeedback = 0.42f;
        p.delayDamping = 0.35f;
        p.delayWidth = 0.9f;
        p.delayMix = 0.35f;
        p.delayPingPong = false;
        p.bpm = 120.0;

        p.satType = 1;           // soft tube
        p.satDrive = 0.55f;
        p.satTone = 0.4f;
        p.satBias = 0.1f;
        p.satPostFilter = 1;     // LP 16 kHz
        p.satMix = 1.0f;

        p.masterGain = -2.0f;
        p.masterCeiling = -1.0f;
        p.masterRelease = 0.12f;
        p.masterMix = 1.0f;
        p.masterTone = 0.15f;
        p.masterWidth = 1.1f;
        p.masterClip = false;
    }

    void applyBypassFx (smoove::dsp::FxChainParams& p)
    {
        p.chorusVoices = 0;
        p.chorusMix = 0.0f;
        p.eqBypass = true;
        p.delayBypass = true;
        p.delayMix = 0.0f;
        p.satType = 0;
        p.satDrive = 0.0f;
        p.masterGain = -6.0f;
        p.masterCeiling = 0.0f;
        p.masterMix = 1.0f;
        p.masterTone = 0.0f;
        p.masterWidth = 1.0f;
    }

    void computeFeatures (const juce::AudioBuffer<float>& b, Features& f)
    {
        const auto* l = b.getReadPointer (0);
        const auto* r = b.getReadPointer (1);

        double sumLL = 0.0, sumRR = 0.0, sumLR = 0.0, sumL = 0.0, sumR = 0.0;

        for (int i = 0; i < numSamples; ++i)
        {
            sumLL += (double) l[i] * l[i];
            sumRR += (double) r[i] * r[i];
            sumLR += (double) l[i] * r[i];
            sumL  += l[i];
            sumR  += r[i];

            f.peakL = juce::jmax (f.peakL, std::abs (l[i]));
            f.peakR = juce::jmax (f.peakR, std::abs (r[i]));
        }

        f.rmsL = (float) std::sqrt (sumLL / numSamples);
        f.rmsR = (float) std::sqrt (sumRR / numSamples);
        f.dcL  = (float) (sumL / numSamples);
        f.dcR  = (float) (sumR / numSamples);

        const double denom = std::sqrt (sumLL * sumRR);
        f.correlation = denom > 1.0e-12 ? (float) (sumLR / denom) : 0.0f;

        // Delay/chorus tail energy after the dry burst has stopped.
        const int tailStart = (int) (1.0 * sampleRate);
        const int tailEnd   = (int) (1.5 * sampleRate);
        double tailSum = 0.0;

        for (int i = tailStart; i < tailEnd; ++i)
            tailSum += (double) l[i] * l[i] + (double) r[i] * r[i];

        f.tailRms = (float) std::sqrt (tailSum / (2.0 * (tailEnd - tailStart)));

        // Magnitude spectrum over a steady part of the burst.
        constexpr int fftOrder = 12;
        constexpr int fftSize  = 1 << fftOrder;
        const int windowStart  = (int) (0.05 * sampleRate);

        juce::dsp::FFT fft (fftOrder);
        std::vector<float> data ((size_t) fftSize * 2, 0.0f);

        for (int i = 0; i < fftSize; ++i)
        {
            const float w = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi
                                                    * (float) i / (float) (fftSize - 1));
            const int idx = windowStart + i;
            data[(size_t) i] = (idx < numSamples ? 0.5f * (l[idx] + r[idx]) : 0.0f) * w;
        }

        fft.performFrequencyOnlyForwardTransform (data.data());

        const double binHz = sampleRate / (double) fftSize;
        const int    numBins = fftSize / 2;

        double lowE = 0.0, midE = 0.0, highE = 0.0, totalE = 0.0, weighted = 0.0;

        for (int bin = 1; bin < numBins; ++bin)
        {
            const double hz = bin * binHz;
            const double e = (double) data[(size_t) bin] * (double) data[(size_t) bin];

            totalE += e;
            weighted += e * hz;

            if (hz < 300.0)        lowE += e;
            else if (hz < 2000.0)  midE += e;
            else if (hz < 12000.0) highE += e;
        }

        if (totalE > 0.0)
        {
            f.lowBand  = (float) (lowE / totalE);
            f.midBand  = (float) (midE / totalE);
            f.highBand = (float) (highE / totalE);
            f.centroidHz = (float) (weighted / totalE);
        }
    }

    Features render (const smoove::dsp::FxChainParams& p)
    {
        juce::AudioBuffer<float> buffer (2, numSamples);
        fillInput (buffer);

        smoove::dsp::FxChain chain;
        chain.prepare (sampleRate, blockSize);

        juce::AudioBuffer<float> block (2, blockSize);

        for (int start = 0; start < numSamples; start += blockSize)
        {
            const int n = juce::jmin (blockSize, numSamples - start);

            for (int ch = 0; ch < 2; ++ch)
                block.copyFrom (ch, 0, buffer, ch, start, n);

            chain.process (block, p, 0.0f);

            for (int ch = 0; ch < 2; ++ch)
                buffer.copyFrom (ch, start, block, ch, 0, n);
        }

        Features f;
        computeFeatures (buffer, f);
        return f;
    }

    struct Expected
    {
        const char* name;
        float value;
        float tolerance; // relative for large values, absolute for small ones
    };

    int compare (const char* scenario, const Features& f, const std::vector<Expected>& expected)
    {
        int bad = 0;

        auto checkOne = [&] (const char* key, float actual, float want, float tol)
        {
            const float diff = std::abs (actual - want);
            // Keep a small absolute floor so near-zero features stay checked.
            const float allowed = juce::jmax (1.0e-4f, std::abs (want) * tol);

            if (diff > allowed)
            {
                std::printf ("FAIL %s.%s: got %.6f, expected %.6f (+-%.6f)\n",
                             scenario, key, actual, want, allowed);
                ++bad;
            }
        };

        for (const auto& e : expected)
        {
            if (std::strcmp (e.name, "rmsL") == 0)            checkOne (e.name, f.rmsL, e.value, e.tolerance);
            else if (std::strcmp (e.name, "rmsR") == 0)       checkOne (e.name, f.rmsR, e.value, e.tolerance);
            else if (std::strcmp (e.name, "peakL") == 0)      checkOne (e.name, f.peakL, e.value, e.tolerance);
            else if (std::strcmp (e.name, "peakR") == 0)      checkOne (e.name, f.peakR, e.value, e.tolerance);
            else if (std::strcmp (e.name, "correlation") == 0) checkOne (e.name, f.correlation, e.value, e.tolerance);
            else if (std::strcmp (e.name, "dcL") == 0)        checkOne (e.name, f.dcL, e.value, e.tolerance);
            else if (std::strcmp (e.name, "dcR") == 0)        checkOne (e.name, f.dcR, e.value, e.tolerance);
            else if (std::strcmp (e.name, "tailRms") == 0)    checkOne (e.name, f.tailRms, e.value, e.tolerance);
            else if (std::strcmp (e.name, "centroidHz") == 0) checkOne (e.name, f.centroidHz, e.value, e.tolerance);
            else if (std::strcmp (e.name, "lowBand") == 0)    checkOne (e.name, f.lowBand, e.value, e.tolerance);
            else if (std::strcmp (e.name, "midBand") == 0)    checkOne (e.name, f.midBand, e.value, e.tolerance);
            else if (std::strcmp (e.name, "highBand") == 0)   checkOne (e.name, f.highBand, e.value, e.tolerance);
            else { std::printf ("FAIL unknown golden key %s\n", e.name); ++bad; }
        }

        return bad;
    }

    void printFeatures (const char* scenario, const Features& f)
    {
        std::printf ("%s.rmsL %.6f\n", scenario, f.rmsL);
        std::printf ("%s.rmsR %.6f\n", scenario, f.rmsR);
        std::printf ("%s.peakL %.6f\n", scenario, f.peakL);
        std::printf ("%s.peakR %.6f\n", scenario, f.peakR);
        std::printf ("%s.correlation %.6f\n", scenario, f.correlation);
        std::printf ("%s.dcL %.6f\n", scenario, f.dcL);
        std::printf ("%s.dcR %.6f\n", scenario, f.dcR);
        std::printf ("%s.tailRms %.6f\n", scenario, f.tailRms);
        std::printf ("%s.centroidHz %.6f\n", scenario, f.centroidHz);
        std::printf ("%s.lowBand %.6f\n", scenario, f.lowBand);
        std::printf ("%s.midBand %.6f\n", scenario, f.midBand);
        std::printf ("%s.highBand %.6f\n", scenario, f.highBand);
    }
}

int main (int argc, char** argv)
{
    const std::string goldenPath = argc > 1 ? argv[1] : "GoldFx.txt";
    const bool writeMode = argc > 2 && std::strcmp (argv[2], "--write") == 0;

    smoove::dsp::FxChainParams full;
    applyFullFx (full);

    smoove::dsp::FxChainParams bypass;
    applyBypassFx (bypass);

    const Features fullFeatures   = render (full);
    const Features bypassFeatures = render (bypass);

    if (writeMode)
    {
        FILE* out = std::fopen (goldenPath.c_str(), "w");

        if (out == nullptr)
        {
            std::printf ("FAIL cannot write golden file %s\n", goldenPath.c_str());
            return 1;
        }

        // A tiny helper that writes to the file while keeping printf for the log.
        auto emit = [out] (const char* key, float v)
        {
            std::fprintf (out, "%s %.6f\n", key, (double) v);
        };

        auto emitFeatures = [&emit] (const char* scenario, const Features& f)
        {
            char key[64];
            #define EMIT(field) std::snprintf (key, sizeof (key), "%s.%s", scenario, #field); emit (key, f.field)
            EMIT (rmsL); EMIT (rmsR); EMIT (peakL); EMIT (peakR);
            EMIT (correlation); EMIT (dcL); EMIT (dcR); EMIT (tailRms);
            EMIT (centroidHz); EMIT (lowBand); EMIT (midBand); EMIT (highBand);
            #undef EMIT
        };

        emitFeatures ("full", fullFeatures);
        emitFeatures ("bypass", bypassFeatures);
        std::fclose (out);

        std::printf ("Wrote golden file %s\n", goldenPath.c_str());
        printFeatures ("full", fullFeatures);
        printFeatures ("bypass", bypassFeatures);
        return 0;
    }

    FILE* in = std::fopen (goldenPath.c_str(), "r");

    if (in == nullptr)
    {
        std::printf ("FAIL cannot read golden file %s. Run with --write to create it.\n",
                     goldenPath.c_str());
        return 1;
    }

    std::vector<Expected> expected;
    std::vector<std::string> names;
    char key[128];
    float value = 0.0f;

    while (std::fscanf (in, "%127s %f", key, &value) == 2)
    {
        names.emplace_back (key);
        expected.push_back ({ names.back().c_str(), value, 0.01f });
    }

    std::fclose (in);

    // Point the stored names at the stable string storage.
    for (size_t i = 0; i < expected.size(); ++i)
        expected[i].name = names[i].c_str();

    std::vector<Expected> fullExpected, bypassExpected;

    for (const auto& e : expected)
    {
        if (std::strncmp (e.name, "full.", 5) == 0)
            fullExpected.push_back ({ e.name + 5, e.value, e.tolerance });
        else if (std::strncmp (e.name, "bypass.", 7) == 0)
            bypassExpected.push_back ({ e.name + 7, e.value, e.tolerance });
    }

    int failures = 0;
    failures += compare ("full", fullFeatures, fullExpected);
    failures += compare ("bypass", bypassFeatures, bypassExpected);

    if (failures == 0)
        std::printf ("All FX golden checks passed.\n");

    return failures == 0 ? 0 : 1;
}
