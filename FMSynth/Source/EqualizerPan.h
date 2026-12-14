#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace smoove::dsp
{

/**
 * Stereo Equalizer / Pan stage (zero-allocation in process()):
 *   Parametric Peak EQ (freq, level, Q) -> High-Shelf Tone -> Constant-Power Pan (L-R) -> M/S Width
 */
class EqualizerPan
{
public:
    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = (spec.sampleRate > 1.0) ? spec.sampleRate : 44100.0;
        const int numChannels = juce::jmax(1, static_cast<int>(spec.numChannels));

        eqFilters.clear();
        toneFilters.clear();

        juce::dsp::ProcessSpec monoSpec = spec;
        monoSpec.numChannels = 1;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto eq = std::make_unique<juce::dsp::IIR::Filter<float>>();
            eq->prepare(monoSpec);
            eqFilters.push_back(std::move(eq));

            auto tone = std::make_unique<juce::dsp::IIR::Filter<float>>();
            tone->prepare(monoSpec);
            toneFilters.push_back(std::move(tone));
        }

        panSmoothed.reset(sampleRate, 0.015);
        panSmoothed.setCurrentAndTargetValue(0.0f);

        widthSmoothed.reset(sampleRate, 0.015);
        widthSmoothed.setCurrentAndTargetValue(1.0f);

        lastFreq  = -1.0f;
        lastLevel = -999.0f;
        lastQ     = -1.0f;
        lastTone  = -999.0f;

        updateCoefficients(1000.0f, 0.0f, 1.0f, 0.0f);
        reset();
    }

    void reset() noexcept
    {
        for (auto& eq : eqFilters)
            if (eq != nullptr) eq->reset();

        for (auto& tone : toneFilters)
            if (tone != nullptr) tone->reset();

        panSmoothed.setCurrentAndTargetValue(panSmoothed.getTargetValue());
        widthSmoothed.setCurrentAndTargetValue(widthSmoothed.getTargetValue());
    }

    /**
     * Processes buffer in-place.
     */
    void process(juce::AudioBuffer<float>& buffer,
                 float freqHz,
                 float levelDb,
                 float qFactor,
                 float toneDb,
                 float panNorm,
                 float width01,
                 bool enabled = true) noexcept
    {
        if (!enabled)
            return;

        const int numChannels = juce::jmin(buffer.getNumChannels(),
                                           static_cast<int>(eqFilters.size()));
        const int numSamples = buffer.getNumSamples();
        if (numChannels <= 0 || numSamples <= 0)
            return;

        const float clampedFreq  = juce::jlimit(20.0f, 20000.0f, freqHz);
        const float clampedLevel = juce::jlimit(-18.0f, 18.0f, levelDb);
        const float clampedQ     = juce::jlimit(0.25f, 10.0f, qFactor);
        const float clampedTone  = juce::jlimit(-12.0f, 12.0f, toneDb);
        const float clampedPan   = juce::jlimit(-1.0f, 1.0f, panNorm);
        const float targetWidth  = juce::jlimit(0.0f, 1.0f, width01) * 2.0f;

        if (std::abs(clampedFreq - lastFreq) > 0.25f ||
            std::abs(clampedLevel - lastLevel) > 0.05f ||
            std::abs(clampedQ - lastQ) > 0.01f ||
            std::abs(clampedTone - lastTone) > 0.05f)
        {
            updateCoefficients(clampedFreq, clampedLevel, clampedQ, clampedTone);
        }

        panSmoothed.setTargetValue(clampedPan);
        widthSmoothed.setTargetValue(targetWidth);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* samples = buffer.getWritePointer(ch);
            auto& eq = *eqFilters[static_cast<size_t>(ch)];
            auto& tone = *toneFilters[static_cast<size_t>(ch)];

            for (int i = 0; i < numSamples; ++i)
            {
                float x = eq.processSample(samples[i]);
                samples[i] = tone.processSample(x);
            }
        }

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
    }

private:
    void updateCoefficients(float freqHz, float levelDb, float qFactor, float toneDb) noexcept
    {
        lastFreq  = freqHz;
        lastLevel = levelDb;
        lastQ     = qFactor;
        lastTone  = toneDb;

        auto eqCoeffs = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
            sampleRate,
            static_cast<double>(freqHz),
            static_cast<double>(qFactor),
            juce::Decibels::decibelsToGain(levelDb));

        auto toneCoeffs = juce::dsp::IIR::Coefficients<float>::makeHighShelf(
            sampleRate,
            1200.0,
            0.707,
            juce::Decibels::decibelsToGain(toneDb));

        for (auto& eq : eqFilters)
            if (eq != nullptr) eq->coefficients = eqCoeffs;

        for (auto& tone : toneFilters)
            if (tone != nullptr) tone->coefficients = toneCoeffs;
    }

    double sampleRate = 44100.0;
    float lastFreq  = -1.0f;
    float lastLevel = -999.0f;
    float lastQ     = -1.0f;
    float lastTone  = -999.0f;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> panSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> widthSmoothed;

    std::vector<std::unique_ptr<juce::dsp::IIR::Filter<float>>> eqFilters;
    std::vector<std::unique_ptr<juce::dsp::IIR::Filter<float>>> toneFilters;
};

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
