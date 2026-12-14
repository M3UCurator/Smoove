#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

#include "SmooveEq.h"

namespace smoove::dsp
{

/** Stereo Equalizer / Pan stage (zero-allocation in process()):

    Parametric Peak EQ (freq, level, Q) -> High-Shelf Tone -> Constant-Power Pan (L-R) -> M/S Width

    Filter coefficient changes are ramped over the block (see SmooveEq::Biquad)
    so moving a band no longer clicks. The on/off switch is smoothed as a
    wet/dry mix so enabling the stage fades in instead of jumping. */
class EqualizerPan
{
public:
    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = (spec.sampleRate > 1.0) ? spec.sampleRate : 44100.0;
        const int numChannels = juce::jmax(1, static_cast<int>(spec.numChannels));
        const int maxBlock = juce::jmax(1, static_cast<int>(spec.maximumBlockSize));

        eqFilters.assign(static_cast<size_t>(numChannels), Biquad());
        toneFilters.assign(static_cast<size_t>(numChannels), Biquad());

        for (int ch = 0; ch < numChannels; ++ch)
        {
            eqFilters[static_cast<size_t>(ch)].reset();
            toneFilters[static_cast<size_t>(ch)].reset();
        }

        dryBuffer.setSize(numChannels, maxBlock, false, false, true);
        wetRamp.assign(static_cast<size_t>(maxBlock), 0.0f);

        panSmoothed.reset(sampleRate, 0.015);
        panSmoothed.setCurrentAndTargetValue(0.0f);

        widthSmoothed.reset(sampleRate, 0.015);
        widthSmoothed.setCurrentAndTargetValue(1.0f);

        wetGainSmoothed.reset(sampleRate, 0.005);
        wetGainSmoothed.setCurrentAndTargetValue(1.0f);

        lastFreq  = -1.0f;
        lastLevel = -999.0f;
        lastQ     = -1.0f;
        lastTone  = -999.0f;

        updateCoefficients(1000.0f, 0.0f, 1.0f, 0.0f, 1);
        reset();
    }

    void reset() noexcept
    {
        for (auto& eq : eqFilters)
            eq.reset();

        for (auto& tone : toneFilters)
            tone.reset();

        panSmoothed.setCurrentAndTargetValue(panSmoothed.getTargetValue());
        widthSmoothed.setCurrentAndTargetValue(widthSmoothed.getTargetValue());
        wetGainSmoothed.setCurrentAndTargetValue(wetGainSmoothed.getTargetValue());
    }

    void process(juce::AudioBuffer<float>& buffer,
                 float freqHz,
                 float levelDb,
                 float qFactor,
                 float toneDb,
                 float panNorm,
                 float width01,
                 bool enabled = true) noexcept
    {
        const int numSamples = buffer.getNumSamples();
        if (numSamples <= 0)
            return;

        // Defensive sizing: the host may (rarely) deliver a block larger than
        // the value reported to prepare(). Grow the preallocated buffers only
        // in that case so the common path stays allocation-free.
        const int neededChannels = juce::jmax(1, buffer.getNumChannels());
        if (static_cast<int>(eqFilters.size()) < neededChannels)
        {
            const size_t old = eqFilters.size();
            eqFilters.resize(static_cast<size_t>(neededChannels));
            toneFilters.resize(static_cast<size_t>(neededChannels));
            for (size_t ch = old; ch < eqFilters.size(); ++ch)
            {
                eqFilters[ch].reset();
                toneFilters[ch].reset();
            }
        }

        if (dryBuffer.getNumChannels() < neededChannels || dryBuffer.getNumSamples() < numSamples)
            dryBuffer.setSize(juce::jmax(dryBuffer.getNumChannels(), neededChannels),
                              juce::jmax(dryBuffer.getNumSamples(), numSamples),
                              false, false, true);

        if (static_cast<int>(wetRamp.size()) < numSamples)
            wetRamp.resize(static_cast<size_t>(numSamples));

        const int numChannels = juce::jmin(buffer.getNumChannels(),
                                           static_cast<int>(eqFilters.size()));
        if (numChannels <= 0)
            return;

        const float clampedFreq  = juce::jlimit(20.0f, 20000.0f, freqHz);
        const float clampedLevel = juce::jlimit(-18.0f, 18.0f, levelDb);
        const float clampedQ     = juce::jlimit(0.25f, 10.0f, qFactor);
        const float clampedTone  = juce::jlimit(-12.0f, 12.0f, toneDb);
        const float clampedPan   = juce::jlimit(-1.0f, 1.0f, panNorm);
        const float targetWidth  = juce::jlimit(0.0f, 1.0f, width01) * 2.0f;

        updateCoefficients(clampedFreq, clampedLevel, clampedQ, clampedTone, numSamples);

        panSmoothed.setTargetValue(clampedPan);
        widthSmoothed.setTargetValue(targetWidth);
        wetGainSmoothed.setTargetValue(enabled ? 1.0f : 0.0f);

        // dryBuffer and wetRamp are preallocated in prepare(); process() must not allocate.
        // Keep a dry copy for the wet/dry blend.
        jassert (dryBuffer.getNumChannels() >= numChannels);
        jassert (dryBuffer.getNumSamples() >= numSamples);
        jassert ((int) wetRamp.size() >= numSamples);

        for (int ch = 0; ch < numChannels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);

        // Filter stage.
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* samples = buffer.getWritePointer(ch);
            auto& eq = eqFilters[static_cast<size_t>(ch)];
            auto& tone = toneFilters[static_cast<size_t>(ch)];

            for (int i = 0; i < numSamples; ++i)
            {
                float x = eq.process(samples[i]);
                samples[i] = tone.process(x);
            }
        }

        // Pan / width stage.
        if (numChannels >= 2)
        {
            float* leftPtr  = buffer.getWritePointer(0);
            float* rightPtr = buffer.getWritePointer(1);

            static constexpr float quarterPi = juce::MathConstants<float>::pi * 0.25f;
            const bool smoothingPan   = panSmoothed.isSmoothing();
            const bool smoothingWidth = widthSmoothed.isSmoothing();

            if (smoothingPan || smoothingWidth)
            {
                for (int i = 0; i < numSamples; ++i)
                {
                    const float p = panSmoothed.getNextValue();
                    const float w = widthSmoothed.getNextValue();

                    const float angle = (p + 1.0f) * quarterPi;
                    const float pL = leftPtr[i]  * std::cos(angle);
                    const float pR = rightPtr[i] * std::sin(angle);

                    const float mid  = 0.5f * (pL + pR);
                    const float side = 0.5f * (pL - pR) * w;

                    leftPtr[i]  = mid + side;
                    rightPtr[i] = mid - side;
                }
            }
            else
            {
                const float p = panSmoothed.getCurrentValue();
                const float w = widthSmoothed.getCurrentValue();

                const float angle = (p + 1.0f) * quarterPi;
                const float gainL = std::cos(angle);
                const float gainR = std::sin(angle);

                const bool widthIsUnity = (std::abs(w - 1.0f) <= 0.0005f);

                if (widthIsUnity)
                {
                    juce::FloatVectorOperations::multiply(leftPtr,  gainL, numSamples);
                    juce::FloatVectorOperations::multiply(rightPtr, gainR, numSamples);
                }
                else
                {
                    for (int i = 0; i < numSamples; ++i)
                    {
                        const float pL = leftPtr[i]  * gainL;
                        const float pR = rightPtr[i] * gainR;

                        const float mid  = 0.5f * (pL + pR);
                        const float side = 0.5f * (pL - pR) * w;

                        leftPtr[i]  = mid + side;
                        rightPtr[i] = mid - side;
                    }
                }
            }
        }

        // Precompute the wet/dry mix ramp.
        for (int i = 0; i < numSamples; ++i)
            wetRamp[static_cast<size_t>(i)] = wetGainSmoothed.getNextValue();

        // Blend dry (original) with wet (processed) so on/off and any residual
        // transient fade instead of stepping.
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* out = buffer.getWritePointer(ch);
            const float* dry = dryBuffer.getReadPointer(ch);

            for (int i = 0; i < numSamples; ++i)
            {
                const float mix = wetRamp[static_cast<size_t>(i)];
                out[i] = dry[i] + (out[i] - dry[i]) * mix;
            }
        }
    }

private:
    void updateCoefficients(float freqHz, float levelDb, float qFactor, float toneDb,
                            int numSamples) noexcept
    {
        // Only rebuild when something moved; otherwise the ramp is a no-op.
        const bool changed = std::abs(freqHz - lastFreq) > 0.25f ||
                             std::abs(levelDb - lastLevel) > 0.05f ||
                             std::abs(qFactor - lastQ) > 0.01f ||
                             std::abs(toneDb - lastTone) > 0.05f;

        lastFreq  = freqHz;
        lastLevel = levelDb;
        lastQ     = qFactor;
        lastTone  = toneDb;

        Biquad eqTarget = Biquad::peak(sampleRate, freqHz, qFactor, levelDb);
        Biquad toneTarget = Biquad::highShelf(sampleRate, 1200.0, toneDb, 0.707);

        const int ramp = changed ? numSamples : 0;

        for (auto& eq : eqFilters)
            eq.setCoefficientsRamped(eqTarget, ramp);

        for (auto& tone : toneFilters)
            tone.setCoefficientsRamped(toneTarget, ramp);
    }

    double sampleRate = 44100.0;
    float lastFreq  = -1.0f;
    float lastLevel = -999.0f;
    float lastQ     = -1.0f;
    float lastTone  = -999.0f;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> panSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> widthSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetGainSmoothed;

    std::vector<Biquad> eqFilters;
    std::vector<Biquad> toneFilters;

    juce::AudioBuffer<float> dryBuffer;
    std::vector<float> wetRamp;
};

} // namespace smoove::dsp
