#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>
#include <utility>

namespace smoove::ui
{

template <size_t N>
std::array<juce::Rectangle<int>, N> splitHorizontal (juce::Rectangle<int> row, int gap = 6)
{
    std::array<juce::Rectangle<int>, N> slots {};
    if (N == 0 || row.isEmpty())
        return slots;

    const int totalGap = gap * static_cast<int> (N - 1);
    const int usableW = juce::jmax (0, row.getWidth() - totalGap);
    const int baseW = usableW / static_cast<int> (N);
    int remainder = usableW % static_cast<int> (N);

    for (size_t i = 0; i < N; ++i)
    {
        const int w = baseW + (remainder > 0 ? 1 : 0);
        if (remainder > 0)
            --remainder;

        slots[i] = row.removeFromLeft (w);
        if (i + 1 < N)
            row.removeFromLeft (gap);
    }
    return slots;
}

template <size_t N>
std::array<juce::Rectangle<int>, N> splitVertical (juce::Rectangle<int> col, int gap = 6)
{
    std::array<juce::Rectangle<int>, N> slots {};
    if (N == 0 || col.isEmpty())
        return slots;

    const int totalGap = gap * static_cast<int> (N - 1);
    const int usableH = juce::jmax (0, col.getHeight() - totalGap);
    const int baseH = usableH / static_cast<int> (N);
    int remainder = usableH % static_cast<int> (N);

    for (size_t i = 0; i < N; ++i)
    {
        const int h = baseH + (remainder > 0 ? 1 : 0);
        if (remainder > 0)
            --remainder;

        slots[i] = col.removeFromTop (h);
        if (i + 1 < N)
            col.removeFromTop (gap);
    }
    return slots;
}

/**
 * Memory-lean workstation layout for Smoove:
 * Omits large full-width waveform stages and multi-lane sample stackers,
 * giving OSC 1-3 + FM Matrix upper center space and LFO + Mod Envelope +
 * routing/utility lower center space alongside the left browser, right
 * stacked modules, macro strip, and keyboard bar.
 *
 * One pass owns every card zone, including the center sub-zones, so the
 * editor never has to recompute proportions on its own.
 */
struct WorkstationBounds
{
    juce::Rectangle<int> topBar;
    juce::Rectangle<int> browserPanel;
    juce::Rectangle<int> centerTop;    // OSC 1-3 + FM Matrix
    juce::Rectangle<int> centerBottom; // LFO + Mod Envelope + compact routing/utility
    juce::Rectangle<int> rightColumn;  // Stacked Amp / Filter / FX / Matrix cards
    juce::Rectangle<int> macroStrip;   // Quick-mod / macro row above keyboard
    juce::Rectangle<int> keyboardBar;  // Bottom MIDI/piano strip

    // Center sub-zones, carved here so a single pass decides every card.
    juce::Rectangle<int> oscStackArea;
    juce::Rectangle<int> fmMatrixArea;
    juce::Rectangle<int> lfoArea;
    juce::Rectangle<int> modEnvArea;
    juce::Rectangle<int> utilityArea;

    static WorkstationBounds compute(juce::Rectangle<int> area, int pad = 6, int gap = 6)
    {
        WorkstationBounds out;
        auto bounds = area.reduced(pad);

        out.topBar = bounds.removeFromTop(42);
        bounds.removeFromTop(gap);

        out.keyboardBar = bounds.removeFromBottom(64);
        bounds.removeFromBottom(gap);

        // Tall enough for the macro knobs to keep their text-box read-outs
        // without squeezing the rotary down to a sliver.
        out.macroStrip = bounds.removeFromBottom(52);
        bounds.removeFromBottom(gap);

        const int totalW = bounds.getWidth();
        int browserW = juce::jlimit(190, 280, juce::roundToInt(totalW * 0.19f));
        int rightW   = juce::jlimit(270, 390, juce::roundToInt(totalW * 0.27f));

        // Keep a usable center column; shrink the side panels on tiny hosts.
        constexpr int minCenterW = 260;

        if (browserW + rightW + minCenterW + 2 * gap > totalW)
        {
            int over = browserW + rightW + minCenterW + 2 * gap - totalW;

            if (rightW - over >= 180)
            {
                rightW -= over;
            }
            else
            {
                over -= (rightW - 180);
                rightW = 180;
                browserW = juce::jmax(120, browserW - over);
            }
        }

        out.browserPanel = bounds.removeFromLeft(browserW);
        bounds.removeFromLeft(gap);

        out.rightColumn = bounds.removeFromRight(rightW);
        bounds.removeFromRight(gap);

        const int topH = juce::jlimit(150, 270, juce::roundToInt(bounds.getHeight() * 0.56f));
        out.centerTop = bounds.removeFromTop(topH);
        bounds.removeFromTop(gap);
        out.centerBottom = bounds;

        // Upper center: ~66% OSC 1-3, ~34% FM Matrix, never squeezing the
        // oscillator stack past a usable width.
        {
            auto top = out.centerTop;
            int fmW = juce::jlimit(120, 260, juce::roundToInt(top.getWidth() * 0.34f));
            fmW = juce::jmin(fmW, juce::jmax(48, top.getWidth() - 120));

            out.fmMatrixArea = top.removeFromRight(fmW);
            top.removeFromRight(gap);
            out.oscStackArea = top;
        }

        // Lower center: LFO + Mod Envelope + compact routing/utility.
        {
            auto bottom = splitHorizontal<3>(out.centerBottom, gap);
            out.lfoArea     = bottom[0];
            out.modEnvArea  = bottom[1];
            out.utilityArea = bottom[2];
        }

        return out;
    }
};

/**
 * Lightweight container card for grouping existing Smoove modules
 * without touching APVTS parameters or existing DSP code.
 */
class ModuleCard : public juce::Component
{
public:
    explicit ModuleCard(juce::String titleText = {})
        : title(std::move(titleText))
    {
        setInterceptsMouseClicks(false, true);
    }

    void setTitle(juce::String newTitle)
    {
        title = std::move(newTitle);
        repaint();
    }

    juce::Rectangle<int> getContentBounds() const
    {
        auto r = getLocalBounds().reduced(6);
        if (title.isNotEmpty())
            r.removeFromTop(20);
        return r;
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();

        g.setColour(juce::Colour(0xff141b20));
        g.fillRoundedRectangle(bounds, 4.0f);

        g.setColour(juce::Colour(0xff27353f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);

        if (title.isNotEmpty())
        {
            auto header = getLocalBounds().removeFromTop(20).toFloat();
            g.setColour(juce::Colour(0xff1a232a));
            g.fillRoundedRectangle(header, 4.0f);

            g.setColour(juce::Colour(0xff25d6c8));
            g.fillRoundedRectangle(header.getX() + 6.0f, header.getCentreY() - 3.0f, 3.0f, 6.0f, 1.0f);

            g.setColour(juce::Colour(0xffdce7ee));
            g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
            g.drawText(title, header.reduced(14.0f, 0.0f), juce::Justification::centredLeft);
        }
    }

private:
    juce::String title;
};

} // namespace smoove::ui
