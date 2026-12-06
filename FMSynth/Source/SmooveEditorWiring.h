#pragma once

#include "SmooveLayout.h"
#include "SmooveLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace smoove::ui
{

/**
 * Helper that lays out a strip of (label, slider) pairs evenly inside a rectangle.
 * Keeps existing SliderAttachment objects untouched.
 */
struct KnobSlot
{
    juce::Label* label = nullptr;
    juce::Slider* slider = nullptr;
};

inline void layoutKnobRow(juce::Rectangle<int> area,
                          const std::vector<KnobSlot>& slots,
                          int labelHeight = 13,
                          int gap = 4)
{
    if (area.isEmpty() || slots.empty())
        return;

    const int n = static_cast<int>(slots.size());
    const int totalGap = gap * juce::jmax(0, n - 1);
    const int slotW = juce::jmax(24, (area.getWidth() - totalGap) / n);
    int rem = juce::jmax(0, (area.getWidth() - totalGap) % n);

    for (int i = 0; i < n; ++i)
    {
        const int w = slotW + (rem > 0 ? 1 : 0);
        if (rem > 0)
            --rem;

        auto cell = area.removeFromLeft(w);
        if (i + 1 < n)
            area.removeFromLeft(gap);

        if (slots[static_cast<size_t>(i)].label != nullptr)
        {
            auto lblArea = cell.removeFromTop(juce::jmin(labelHeight, cell.getHeight() / 3));
            slots[static_cast<size_t>(i)].label->setBounds(lblArea);
        }

        if (slots[static_cast<size_t>(i)].slider != nullptr)
            slots[static_cast<size_t>(i)].slider->setBounds(cell);
    }
}

/**
 * Re-parents existing child components into a target parent component
 * without touching their APVTS attachments or callbacks.
 */
template <typename... Components>
void reparentInto(juce::Component& parent, Components*... children)
{
    (parent.addAndMakeVisible(children), ...);
}

/**
 * Computes sub-rectangles for the reconfigured memory-lean center zones:
 * - centerTop    -> OSC 1-3 stack + FM Matrix
 * - centerBottom -> LFO + Mod Envelope + compact routing/utility
 */
struct CenterZones
{
    juce::Rectangle<int> oscStackArea;
    juce::Rectangle<int> oscRows[3];
    juce::Rectangle<int> fmMatrixArea;

    juce::Rectangle<int> lfoArea;
    juce::Rectangle<int> modEnvArea;
    juce::Rectangle<int> utilityArea;

    static CenterZones compute(const WorkstationBounds& wb, int gap = 6)
    {
        CenterZones cz;

        // Upper center: ~66% OSC 1-3, ~34% FM Matrix
        auto topRow = wb.centerTop;
        int fmW = juce::jlimit(120, 260, juce::roundToInt(topRow.getWidth() * 0.34f));

        // The FM card never squeezes the oscillator stack past a usable width.
        fmW = juce::jmin(fmW, juce::jmax(48, topRow.getWidth() - 120));

        cz.fmMatrixArea = topRow.removeFromRight(fmW);
        topRow.removeFromRight(gap);
        cz.oscStackArea = topRow;

        auto rows = splitVertical<3>(cz.oscStackArea, 4);
        cz.oscRows[0] = rows[0];
        cz.oscRows[1] = rows[1];
        cz.oscRows[2] = rows[2];

        // Lower center: LFO + Mod Envelope + compact routing/utility
        auto botCols = splitHorizontal<3>(wb.centerBottom, gap);
        cz.lfoArea     = botCols[0];
        cz.modEnvArea  = botCols[1];
        cz.utilityArea = botCols[2];

        return cz;
    }
};

} // namespace smoove::ui
