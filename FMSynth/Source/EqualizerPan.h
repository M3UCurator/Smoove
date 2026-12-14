#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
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

namespace smoove::ui
{

class EqualizerPanCard : public juce::Component
{
public:
    using SliderAttach = juce::AudioProcessorValueTreeState::SliderAttachment;

    explicit EqualizerPanCard(juce::AudioProcessorValueTreeState& apvts)
    {
        static constexpr const char* paramIds[6] {
            "eqPanFreq", "eqPanLevel", "eqPanQ", "eqPanTone", "eqPanLR", "eqPanWidth"
        };
        static constexpr const char* labels[6] {
            "freq", "level", "Q", "tone", "L-R", "width"
        };

        for (int i = 0; i < 6; ++i)
        {
            auto& slot = knobs[static_cast<size_t>(i)];

            slot.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            slot.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 14);
            slot.slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffe6edf5));
            slot.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            slot.slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            addAndMakeVisible(slot.slider);

            slot.label.setText(labels[i], juce::dontSendNotification);
            slot.label.setJustificationType(juce::Justification::centred);
            slot.label.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
            slot.label.setColour(juce::Label::textColourId, juce::Colour(0xff93a4b8));
            addAndMakeVisible(slot.label);

            slot.attachment = std::make_unique<SliderAttach>(apvts, paramIds[i], slot.slider);
        }

        knobs[4].slider.textFromValueFunction = [](double v)
        {
            const int pct = juce::roundToInt(v * 100.0);
            if (pct == 0) return juce::String("C");
            if (pct < 0)  return juce::String(-pct) + "% L";
            return juce::String(pct) + "% R";
        };
        knobs[4].slider.updateText();

        knobs[5].slider.textFromValueFunction = [](double v)
        {
            return juce::String(juce::roundToInt(v * 200.0)) + "%";
        };
        knobs[5].slider.updateText();
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff151e29));
        g.fillRoundedRectangle(b, 5.0f);

        g.setColour(juce::Colour(0xff263547));
        g.drawRoundedRectangle(b.reduced(0.5f), 5.0f, 1.0f);

        auto header = b.removeFromTop(24.0f);
        g.setColour(juce::Colour(0xff121a24));
        g.fillRoundedRectangle(header.getX(), header.getY(), header.getWidth(), header.getHeight(), 5.0f);
        g.fillRect(header.getX(), header.getBottom() - 5.0f, header.getWidth(), 5.0f);

        g.setColour(juce::Colour(0xff263547));
        g.drawLine(header.getX(), header.getBottom(), header.getRight(), header.getBottom(), 1.0f);

        g.setColour(juce::Colour(0xff2dd4bf));
        g.fillEllipse(header.getX() + 10.0f, header.getY() + 9.5f, 5.0f, 5.0f);

        g.setColour(juce::Colour(0xffe6edf5));
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.drawText("Equalizer / Pan",
                   juce::Rectangle<int>(juce::roundToInt(header.getX() + 21.0f),
                                        juce::roundToInt(header.getY() + 4.0f),
                                        juce::roundToInt(header.getWidth() - 32.0f), 16),
                   juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(8, 6);
        area.removeFromTop(24);

        static constexpr int numCols = 3;
        static constexpr int numRows = 2;
        const int colW = area.getWidth() / numCols;
        const int rowH = area.getHeight() / numRows;

        for (int i = 0; i < 6; ++i)
        {
            const int r = i / numCols;
            const int c = i % numCols;
            auto cell = juce::Rectangle<int>(area.getX() + c * colW,
                                             area.getY() + r * rowH,
                                             colW,
                                             rowH);
            auto& slot = knobs[static_cast<size_t>(i)];
            slot.label.setBounds(cell.removeFromTop(14));
            slot.slider.setBounds(cell);
        }
    }

private:
    struct KnobSlot
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<SliderAttach> attachment;
    };

    std::array<KnobSlot, 6> knobs;
};

} // namespace smoove::ui