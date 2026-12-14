#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>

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