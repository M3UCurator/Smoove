#pragma once

#include "SmooveLookAndFeel.h"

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
    using ButtonAttach = juce::AudioProcessorValueTreeState::ButtonAttachment;

    explicit EqualizerPanCard(juce::AudioProcessorValueTreeState& apvts)
    {
        onButton.setButtonText("ON");
        onButton.setTitle("Equalizer / Pan On");
        addAndMakeVisible(onButton);
        onAttachment = std::make_unique<ButtonAttach>(apvts, "eqPanEnabled", onButton);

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
            slot.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 14);
            slot.slider.setColour(juce::Slider::textBoxTextColourId, Palette::accentTeal);
            slot.slider.setColour(juce::Slider::textBoxOutlineColourId, Palette::borderSubtle);
            slot.slider.setColour(juce::Slider::textBoxBackgroundColourId, Palette::bgDeep);
            addAndMakeVisible(slot.slider);

            applyReadoutStyle(slot.slider);

            slot.label.setText(labels[i], juce::dontSendNotification);
            slot.label.setJustificationType(juce::Justification::centred);
            slot.label.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
            slot.label.setColour(juce::Label::textColourId, Palette::textMuted);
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
        g.setColour(Palette::cardBg);
        g.fillRoundedRectangle(b, 5.0f);

        g.setColour(Palette::borderSubtle);
        g.drawRoundedRectangle(b.reduced(0.5f), 5.0f, 1.0f);

        auto header = b.removeFromTop(24.0f);
        g.setColour(Palette::headerBg);
        g.fillRoundedRectangle(header.getX(), header.getY(), header.getWidth(), header.getHeight(), 5.0f);
        g.fillRect(header.getX(), header.getBottom() - 5.0f, header.getWidth(), 5.0f);

        g.setColour(Palette::borderSubtle);
        g.drawLine(header.getX(), header.getBottom(), header.getRight(), header.getBottom(), 1.0f);

        g.setColour(Palette::accentTeal);
        g.fillEllipse(header.getX() + 10.0f, header.getY() + 9.5f, 5.0f, 5.0f);

        g.setColour(Palette::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.drawText("EQUALIZER / PAN",
                   juce::Rectangle<int>(juce::roundToInt(header.getX() + 21.0f),
                                        juce::roundToInt(header.getY() + 4.0f),
                                        juce::roundToInt(header.getWidth() - 32.0f), 14),
                   juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        // Header region matches ModuleCard geometry (24 px at full bounds).
        // Content area; the header is painted only, no button in it now.
        auto area = getLocalBounds().reduced(8, 6);
        area.removeFromTop(22);

        constexpr int colGap = 6;
        constexpr int rowGap = 8;
        constexpr int choiceH = 24;
        constexpr int maxDialPx = 52;
        constexpr int knobH = maxDialPx + 3 * 9 + 8;

        // ON toggle row at the top of the body, like the other FX cards.
        {
            auto toggleRow = area.removeFromTop(juce::jmin(choiceH, juce::jmax(0, area.getHeight())));
            onButton.setBounds(toggleRow.reduced(1, 0));
            if (area.getHeight() > 0)
                area.removeFromTop(rowGap);
        }

        static constexpr int numCols = 3;
        const int colW = (area.getWidth() - (numCols - 1) * colGap) / numCols;

        for (int row = 0; row < 2; ++row)
        {
            auto rowArea = area.removeFromTop(juce::jmin(knobH, juce::jmax(0, area.getHeight())));

            for (int c = 0; c < numCols; ++c)
            {
                auto cell = juce::Rectangle<int>(rowArea.getX() + c * (colW + colGap),
                                                 rowArea.getY(),
                                                 colW,
                                                 rowArea.getHeight()).reduced(1, 0);
                auto& slot = knobs[static_cast<size_t>(row * numCols + c)];
                const int labelH = SmooveLookAndFeel::captionLabelHeight(cell.getHeight(), false);
                slot.label.setFont(SmooveLookAndFeel::captionFont(labelH, false));
                slot.label.setBounds(cell.removeFromTop(labelH));
                slot.slider.setBounds(cell);
            }

            if (row == 0)
                area.removeFromTop(rowGap);
        }

        // Re-apply the read-out font/colour after layout; setTextBoxStyle can
        // recreate the label with look-and-feel defaults.
        for (auto& slot : knobs)
            applyReadoutStyle(slot.slider);
    }

private:
    static void applyReadoutStyle(juce::Slider& slider)
    {
        for (int i = 0; i < slider.getNumChildComponents(); ++i)
        {
            if (auto* label = dynamic_cast<juce::Label*>(slider.getChildComponent(i)))
            {
                label->setColour(juce::Label::textColourId, Palette::accentTeal);
                label->setColour(juce::Label::backgroundColourId, Palette::bgDeep);
                label->setColour(juce::Label::outlineColourId, Palette::borderSubtle);
                label->setColour(juce::TextEditor::textColourId, Palette::accentTeal);
                label->setColour(juce::TextEditor::backgroundColourId, Palette::bgDeep);
                label->setColour(juce::TextEditor::outlineColourId, Palette::borderSubtle);
                label->setFont(juce::Font(juce::FontOptions(8.0f)));
            }
        }
    }

    struct KnobSlot
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<SliderAttach> attachment;
    };

    juce::ToggleButton onButton;
    std::unique_ptr<ButtonAttach> onAttachment;

    std::array<KnobSlot, 6> knobs;
};

} // namespace smoove::ui