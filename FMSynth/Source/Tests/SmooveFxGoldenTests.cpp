#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "SmooveFxChain.h"

//==============================================================================
// Golden-render test for the FX rack at several sample rates. A fixed signal
// is pushed through the chain and a small set of audio features is compared
// with GoldFx.txt. Any change that alters the sound (but still compiles) moves
// a feature and fails. The sample-rate sweep also catches DSP that is only
// correct at one rate.
//==============================================================================
namespace
{
    constexpr int    blockSize       = 256;
    constexpr double durationSeconds = 2.0;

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

    void fillInput (juce::AudioBuffer<float>& buffer, double sampleRate)
    {
        const int numSamples = buffer.getNumSamples();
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

    void computeFeatures (const juce::AudioBuffer<float>& b, double sampleRate, Features& f)
    {
        const int numSamples = b.getNumSamples();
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

    Features render (const smoove::dsp::FxChainParams& p, double sampleRate)
    {
        const int numSamples = (int) (durationSeconds * sampleRate);

        juce::AudioBuffer<float> buffer (2, numSamples);
        fillInput (buffer, sampleRate);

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
        computeFeatures (buffer, sampleRate, f);
        return f;
    }

    /** Renders a steady tone in blocks and applies a parameter change at
        0.7 s, so a test can check for a click at that point. */
    juce::AudioBuffer<float> renderWithChange (
        smoove::dsp::FxChainParams p, double sampleRate,
        const std::function<void (smoove::dsp::FxChainParams&)>& change,
        int& changeSampleOut)
    {
        const int numSamples = (int) (1.5 * sampleRate);
        const int changeAt   = (int) (0.7 * sampleRate);
        changeSampleOut = changeAt;

        juce::AudioBuffer<float> buffer (2, numSamples);

        for (int i = 0; i < numSamples; ++i)
        {
            const double t = (double) i / sampleRate;
            const float v = 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t)
                          + 0.20f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * t);

            buffer.setSample (0, i, v);
            buffer.setSample (1, i, v);
        }

        smoove::dsp::FxChain chain;
        chain.prepare (sampleRate, blockSize);

        juce::AudioBuffer<float> block (2, blockSize);
        bool changed = false;

        for (int start = 0; start < numSamples; start += blockSize)
        {
            const int n = juce::jmin (blockSize, numSamples - start);

            if (! changed && start + n > changeAt)
            {
                change (p);
                changeSampleOut = start;
                changed = true;
            }

            for (int ch = 0; ch < 2; ++ch)
                block.copyFrom (ch, 0, buffer, ch, start, n);

            chain.process (block, p, 0.0f);

            for (int ch = 0; ch < 2; ++ch)
                buffer.copyFrom (ch, start, block, ch, 0, n);
        }

        return buffer;
    }

    bool clickFree (const juce::AudioBuffer<float>& b, double sampleRate, int changeSample)
    {
        const int window = (int) (0.05 * sampleRate);
        const int from = juce::jlimit (1, b.getNumSamples() - 1, changeSample - window);
        const int to   = juce::jlimit (from, b.getNumSamples(), changeSample + window);
        const auto* data = b.getReadPointer (0);
        float local = 0.0f;

        // The step that a control jump makes, against the largest normal step
        // around it (the boundary sample itself excluded).
        for (int i = from; i < to; ++i)
            if (i != changeSample)
                local = juce::jmax (local, std::abs (data[i] - data[i - 1]));

        const float atChange = std::abs (data[changeSample] - data[changeSample - 1]);
        return atChange <= 1.5f * local + 0.002f;
    }

    struct Field
    {
        const char* name;
        float value;
    };

    std::vector<Field> fieldsOf (const Features& f)
    {
        return {
            { "rmsL", f.rmsL }, { "rmsR", f.rmsR },
            { "peakL", f.peakL }, { "peakR", f.peakR },
            { "correlation", f.correlation },
            { "dcL", f.dcL }, { "dcR", f.dcR },
            { "tailRms", f.tailRms },
            { "centroidHz", f.centroidHz },
            { "lowBand", f.lowBand }, { "midBand", f.midBand },
            { "highBand", f.highBand }
        };
    }

    std::string keyFor (int rate, const char* scenario, const char* field)
    {
        return std::to_string (rate) + "." + scenario + "." + field;
    }
}

int main (int argc, char** argv)
{
    const std::string goldenPath = argc > 1 ? argv[1] : "GoldFx.txt";
    const bool writeMode = argc > 2 && std::strcmp (argv[2], "--write") == 0;

    const double rates[] = { 44100.0, 48000.0, 96000.0 };

    smoove::dsp::FxChainParams full;
    applyFullFx (full);

    smoove::dsp::FxChainParams bypass;
    applyBypassFx (bypass);

    struct Result
    {
        int rate;
        const char* scenario;
        Features features;
    };

    std::vector<Result> results;

    for (double rate : rates)
    {
        results.push_back ({ (int) rate, "full",   render (full, rate) });
        results.push_back ({ (int) rate, "bypass", render (bypass, rate) });
    }

    if (writeMode)
    {
        FILE* out = std::fopen (goldenPath.c_str(), "w");

        if (out == nullptr)
        {
            std::printf ("FAIL cannot write golden file %s\n", goldenPath.c_str());
            return 1;
        }

        for (const auto& r : results)
            for (const auto& field : fieldsOf (r.features))
                std::fprintf (out, "%s %.6f\n",
                              keyFor (r.rate, r.scenario, field.name).c_str(),
                              (double) field.value);

        std::fclose (out);
        std::printf ("Wrote golden file %s\n", goldenPath.c_str());
        return 0;
    }

    FILE* in = std::fopen (goldenPath.c_str(), "r");

    if (in == nullptr)
    {
        std::printf ("FAIL cannot read golden file %s. Run with --write to create it.\n",
                     goldenPath.c_str());
        return 1;
    }

    std::map<std::string, float> golden;
    char key[160];
    float value = 0.0f;

    while (std::fscanf (in, "%159s %f", key, &value) == 2)
        golden[key] = value;

    std::fclose (in);

    int failures = 0;

    for (const auto& r : results)
    {
        for (const auto& field : fieldsOf (r.features))
        {
            const auto name = keyFor (r.rate, r.scenario, field.name);
            const auto it = golden.find (name);

            if (it == golden.end())
            {
                std::printf ("FAIL missing golden key %s\n", name.c_str());
                ++failures;
                continue;
            }

            const float want = it->second;
            const float diff = std::abs (field.value - want);

            // 1% relative, with a small absolute floor so near-zero stays checked.
            const float allowed = juce::jmax (1.0e-4f, std::abs (want) * 0.01f);

            if (diff > allowed)
            {
                std::printf ("FAIL %s: got %.6f, expected %.6f (+-%.6f)\n",
                             name.c_str(), field.value, want, allowed);
                ++failures;
            }
        }
    }

    //== No clicks while turning the FX controls ============================
    // Each case starts with the effect off or at a neutral value, then moves
    // one control while the tone plays. A jump in any mix, width or tone is a
    // sample step much larger than the steady tone.
    {
        const double rate = 44100.0;
        int changeSample = 0;

        auto base = []
        {
            smoove::dsp::FxChainParams p;
            return p;
        };

        auto checkCase = [&] (const char* what,
                              const std::function<void (smoove::dsp::FxChainParams&)>& setup,
                              const std::function<void (smoove::dsp::FxChainParams&)>& change)
        {
            auto p = base();
            setup (p);
            const auto buffer = renderWithChange (p, rate, change, changeSample);

            if (! clickFree (buffer, rate, changeSample))
            {
                std::printf ("FAIL click at %s: step %.4f at the change\n",
                             what, (double) std::abs (buffer.getSample (0, changeSample)
                                                     - buffer.getSample (0, changeSample - 1)));
                ++failures;
            }
        };

        checkCase ("chorus mix",
            [] (auto& p) { p.chorusVoices = 3; p.chorusMix = 0.0f; },
            [] (auto& p) { p.chorusMix = 0.5f; });

        checkCase ("chorus voices",
            [] (auto& p) { p.chorusVoices = 0; p.chorusMix = 0.6f; },
            [] (auto& p) { p.chorusVoices = 3; });

        checkCase ("delay mix",
            [] (auto& p) { p.delayBypass = false; p.delaySync = true; p.delayMix = 0.0f; },
            [] (auto& p) { p.delayMix = 0.5f; });

        checkCase ("delay bypass",
            [] (auto& p) { p.delayBypass = false; p.delaySync = true; p.delayMix = 0.5f; },
            [] (auto& p) { p.delayBypass = true; });

        checkCase ("eq bypass",
            [] (auto& p)
            {
                p.eqBypass = true;
                p.eqLowGain = 6.0f;
                p.eqHighGain = -6.0f;
            },
            [] (auto& p) { p.eqBypass = false; });

        checkCase ("saturation drive",
            [] (auto& p) { p.satType = 1; p.satDrive = 0.0f; },
            [] (auto& p) { p.satDrive = 0.6f; });

        checkCase ("master width",
            [] (auto& p) { p.masterWidth = 1.0f; },
            [] (auto& p) { p.masterWidth = 2.0f; });

        checkCase ("master tone",
            [] (auto& p) { p.masterTone = 0.0f; },
            [] (auto& p) { p.masterTone = 1.0f; });
    }

    if (failures == 0)
        std::printf ("All FX golden and click checks passed at 44.1, 48 and 96 kHz.\n");

    return failures == 0 ? 0 : 1;
}
