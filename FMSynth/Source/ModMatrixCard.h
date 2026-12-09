#pragma once

#include "SmooveLookAndFeel.h"
#include "SmooveModMatrix.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>

namespace smoove::ui
{
    /**
     * Renders 4 modulation rows:
     *   [Source Combo] -> [Dest Combo] [Value readout] [Bipolar depth slider]
     *
     * Binds directly to modSrc1..4, modDest1..4 and modDepth1..4. The item
     * order comes from SmooveModMatrix.h so it matches the APVTS choices.
     */
    class ModMatrixCard : public juce::Component
    {
    public:
        static constexpr int numRows = 4;

        explicit ModMatrixCard (juce::AudioProcessorValueTreeState& apvts)
        {
            const auto& sources = smoove::dsp::modSourceNames();
            const auto& dests   = smoove::dsp::modDestinationNames();

            for (int i = 0; i < numRows; ++i)
            {
                auto& r = rows[(size_t) i];
                const auto idx = juce::String (i + 1);

                r.sourceBox.addItemList (sources, 1);
                r.sourceBox.setTooltip ("Modulation Source " + idx);
                addAndMakeVisible (r.sourceBox);

                r.destBox.addItemList (dests, 1);
                r.destBox.setTooltip ("Modulation Destination " + idx);
                addAndMakeVisible (r.destBox);

                r.depthSlider.setSliderStyle (juce::Slider::LinearHorizontal);
                r.depthSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                r.depthSlider.setColour (juce::Slider::trackColourId, Palette::borderSubtle);
                r.depthSlider.setColour (juce::Slider::thumbColourId, Palette::accentTeal);
                r.depthSlider.setTooltip ("Modulation Depth " + idx);
                addAndMakeVisible (r.depthSlider);

                r.valueLabel.setJustificationType (juce::Justification::centredLeft);
                r.valueLabel.setColour (juce::Label::textColourId, Palette::accentTeal);
                r.valueLabel.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
                addAndMakeVisible (r.valueLabel);

                r.srcAttach = std::make_unique<ComboAttach> (apvts, "modSrc" + idx, r.sourceBox);
                r.dstAttach = std::make_unique<ComboAttach> (apvts, "modDest" + idx, r.destBox);
                r.depthAttach = std::make_unique<SliderAttach> (apvts, "modDepth" + idx, r.depthSlider);

                r.depthSlider.onValueChange = [this, i] { updateRowReadout (i); };
                updateRowReadout (i);
            }
        }

        void resized() override
        {
            // At the 900x620 minimum the MOD MATRIX card content is 271x107,
            // so this leaves four 22px rows plus gaps with slack.
            auto area = getLocalBounds().reduced (2, 1);

            const int gap = 3;
            const int rowH = juce::jmax (18, (area.getHeight() - gap * (numRows - 1)) / numRows);

            for (int i = 0; i < numRows; ++i)
            {
                auto row = area.removeFromTop (rowH);

                if (i + 1 < numRows)
                    area.removeFromTop (gap);

                auto& r = rows[(size_t) i];

                // Keep the read-out a standard gap after the destination box,
                // then let the depth slider use the rest of the row.
                constexpr int readoutGap = 6;

                const int totalW = row.getWidth();
                const int srcW = juce::jlimit (56, 84, juce::roundToInt (totalW * 0.24f));
                const int dstW = juce::jlimit (74, 118, juce::roundToInt (totalW * 0.32f));
                const int valW = 38;
                const int sliderW = juce::jmax (26, totalW - (srcW + dstW + valW
                                                              + 4 + readoutGap * 2));

                r.sourceBox.setBounds (row.removeFromLeft (srcW).reduced (0, 1));
                row.removeFromLeft (4);
                r.destBox.setBounds (row.removeFromLeft (dstW).reduced (0, 1));
                row.removeFromLeft (readoutGap);
                r.valueLabel.setBounds (row.removeFromLeft (valW));
                row.removeFromLeft (readoutGap);
                r.depthSlider.setBounds (row.removeFromLeft (sliderW).reduced (0, 3));
            }
        }

    private:
        using ComboAttach  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
        using SliderAttach = juce::AudioProcessorValueTreeState::SliderAttachment;

        struct RowWidgets
        {
            juce::ComboBox sourceBox;
            juce::ComboBox destBox;
            juce::Slider depthSlider;
            juce::Label valueLabel;

            std::unique_ptr<ComboAttach> srcAttach;
            std::unique_ptr<ComboAttach> dstAttach;
            std::unique_ptr<SliderAttach> depthAttach;
        };

        void updateRowReadout (int rowIndex)
        {
            if (! juce::isPositiveAndBelow (rowIndex, numRows))
                return;

            auto& r = rows[(size_t) rowIndex];
            const int pct = juce::roundToInt (r.depthSlider.getValue() * 100.0);

            const juce::String text = pct > 0 ? "+" + juce::String (pct) + "%"
                                              : juce::String (pct) + "%";

            r.valueLabel.setText (text, juce::dontSendNotification);
        }

        std::array<RowWidgets, numRows> rows;
    };
} // namespace smoove::ui
