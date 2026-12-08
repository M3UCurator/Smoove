#pragma once

#include "SmooveLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <cmath>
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
 * Fixed editor geometry, matching the two mockup pages:
 *
 *   ┌───────────────────────── top bar ─────────────────────────┐
 *   │ presets │  col 1 (34%)  │ col 2 (24%) │  col 3 (rest)    │
 *   │ sidebar │  OSC / LFO    │ FM / ENV    │ AMP / FLT / MAT  │
 *   ├───────────────── macro strip (52) ───────────────────────┤
 *   └──────────────── keyboard (80) ───────────────────────────┘
 */
struct WorkstationBounds
{
    juce::Rectangle<int> topBar;
    juce::Rectangle<int> browserPanel;
    juce::Rectangle<int> workspace;
    juce::Rectangle<int> macroStrip;
    juce::Rectangle<int> keyboardBar;

    // Three symmetric workspace columns.
    juce::Rectangle<int> column1;
    juce::Rectangle<int> column2;
    juce::Rectangle<int> column3;

    // SYNTH page cards.
    juce::Rectangle<int> oscStackArea;
    juce::Rectangle<int> fmMatrixArea;
    juce::Rectangle<int> ampEnvArea;
    juce::Rectangle<int> lfoArea;
    juce::Rectangle<int> modEnvArea;
    juce::Rectangle<int> utilityArea;
    juce::Rectangle<int> filterArea;
    juce::Rectangle<int> modMatrixArea;

    // FX page spans the whole workspace.
    juce::Rectangle<int> rightColumn;   // kept for compatibility (= column3)
    juce::Rectangle<int> centerTop;     // kept for compatibility (= column1)
    juce::Rectangle<int> centerBottom;  // kept for compatibility (= column2)

    static WorkstationBounds compute (juce::Rectangle<int> area, int pad = 6, int gap = 6)
    {
        WorkstationBounds out;
        auto bounds = area.reduced (pad);

        out.topBar = bounds.removeFromTop (50);
        bounds.removeFromTop (gap);

        out.keyboardBar = bounds.removeFromBottom (80);
        bounds.removeFromBottom (gap);

        // Height for the macro knobs plus their read-outs.
        out.macroStrip = bounds.removeFromBottom (52);
        bounds.removeFromBottom (gap);

        const int totalW = bounds.getWidth();

        int browserW = juce::jlimit (170, 250, juce::roundToInt (totalW * 0.17f));
        browserW = juce::jmin (browserW, juce::jmax (120, totalW - 300 - gap));

        out.browserPanel = bounds.removeFromLeft (browserW);
        bounds.removeFromLeft (gap);

        out.workspace = bounds;

        // Symmetric module columns: oscillators, FM/mod-env, amp/filter/matrix.
        const int col1W = juce::roundToInt (bounds.getWidth() * 0.34f);
        const int col2W = juce::roundToInt (bounds.getWidth() * 0.24f);
        const int col3W = juce::jmax (40, bounds.getWidth() - col1W - col2W - gap * 2);

        out.column1 = bounds.removeFromLeft (col1W);
        bounds.removeFromLeft (gap);
        out.column2 = bounds.removeFromLeft (col2W);
        bounds.removeFromLeft (gap);
        out.column3 = bounds.withWidth (col3W);

        out.centerTop    = out.column1;
        out.centerBottom = out.column2;
        out.rightColumn  = out.column3;

        // Column 1: OSC (56%) + LFO.
        {
            auto c = out.column1;
            const int oscH = juce::roundToInt (c.getHeight() * 0.56f);
            out.oscStackArea = c.removeFromTop (oscH);
            c.removeFromTop (gap);
            out.lfoArea = c;
        }

        // Column 2: FM (42%) + MOD ENV (30%) + ROUTING.
        {
            auto c = out.column2;
            const int fmH = juce::roundToInt (c.getHeight() * 0.42f);
            const int envH = juce::roundToInt (c.getHeight() * 0.30f);

            out.fmMatrixArea = c.removeFromTop (fmH);
            c.removeFromTop (gap);
            out.modEnvArea = c.removeFromTop (envH);
            c.removeFromTop (gap);
            out.utilityArea = c;
        }

        // Column 3: AMP ENV (28%) + FILTER (34%) + MOD MATRIX.
        {
            auto c = out.column3;
            const int ampH = juce::roundToInt (c.getHeight() * 0.28f);
            const int fltH = juce::roundToInt (c.getHeight() * 0.34f);

            out.ampEnvArea = c.removeFromTop (ampH);
            c.removeFromTop (gap);
            out.filterArea = c.removeFromTop (fltH);
            c.removeFromTop (gap);
            out.modMatrixArea = c;
        }

        return out;
    }
};

/** Zero-allocation decorative plot used by the FX rack cards. */
class CurvePlot : public juce::Component
{
public:
    enum class Mode { Scope, Adsr, FilterResp, LfoWave, RoutingGraph, EqCurve, DelayImpulse, SatCurve, MeterBars };

    explicit CurvePlot (Mode plotMode) : mode (plotMode) {}

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        g.setColour (Palette::panelBg);
        g.fillRoundedRectangle (area, 4.0f);
        g.setColour (Palette::borderSubtle);
        g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);

        auto plot = area.reduced (8.0f, 6.0f);
        if (plot.getWidth() < 12.0f || plot.getHeight() < 12.0f)
            return;

        g.setColour (Palette::borderSubtle.withAlpha (0.45f));
        g.drawHorizontalLine (juce::roundToInt (plot.getCentreY()), plot.getX(), plot.getRight());

        juce::Path curve;
        const int steps = 64;

        switch (mode)
        {
            case Mode::Scope:
            case Mode::LfoWave:
            case Mode::FilterResp:
            case Mode::EqCurve:
            {
                for (int i = 0; i <= steps; ++i)
                {
                    const float t = (float) i / (float) steps;
                    const float x = plot.getX() + t * plot.getWidth();
                    float v = std::sin (t * juce::MathConstants<float>::twoPi);

                    if (mode == Mode::FilterResp || mode == Mode::EqCurve)
                        v = std::exp (-std::pow ((t - 0.55f) / 0.14f, 2.0f)) * 0.9f - 0.15f;

                    const float y = plot.getCentreY() - v * (plot.getHeight() * 0.36f);
                    if (i == 0) curve.startNewSubPath (x, y);
                    else curve.lineTo (x, y);
                }
                g.setColour (Palette::accentTeal);
                g.strokePath (curve, juce::PathStrokeType (1.6f));
                break;
            }
            case Mode::Adsr:
            case Mode::RoutingGraph:
            {
                const float x0 = plot.getX();
                const float yBot = plot.getBottom();
                const float yTop = plot.getY() + plot.getHeight() * 0.14f;
                const float ySus = plot.getY() + plot.getHeight() * 0.55f;
                const float w = plot.getWidth();

                curve.startNewSubPath (x0, yBot);
                curve.lineTo (x0 + w * 0.12f, yTop);
                curve.lineTo (x0 + w * 0.36f, ySus);
                curve.lineTo (x0 + w * 0.72f, ySus);
                curve.lineTo (plot.getRight(), yBot);
                g.setColour (Palette::accentTeal);
                g.strokePath (curve, juce::PathStrokeType (1.6f));
                break;
            }
            case Mode::SatCurve:
            {
                for (int i = 0; i <= steps; ++i)
                {
                    const float t = (float) i / (float) steps;
                    const float x = plot.getX() + t * plot.getWidth();
                    const float s = std::tanh ((t * 2.0f - 1.0f) * 2.2f);
                    const float y = plot.getCentreY() - s * (plot.getHeight() * 0.38f);
                    if (i == 0) curve.startNewSubPath (x, y);
                    else curve.lineTo (x, y);
                }
                g.setColour (Palette::accentTeal);
                g.strokePath (curve, juce::PathStrokeType (1.6f));
                break;
            }
            case Mode::DelayImpulse:
            {
                const int taps = 16;
                for (int i = 0; i < taps; ++i)
                {
                    const float t = (float) i / (float) (taps - 1);
                    const float x = plot.getX() + t * plot.getWidth();
                    const float amp = std::exp (-t * 3.0f) * (plot.getHeight() * 0.42f);
                    g.setColour (Palette::accentTeal.withAlpha (0.9f));
                    g.drawVerticalLine (juce::roundToInt (x), plot.getCentreY() - amp, plot.getCentreY() + amp);
                }
                break;
            }
            case Mode::MeterBars:
            {
                const float barH = 10.0f;
                const float lY = plot.getCentreY() - barH - 4.0f;
                const float rY = plot.getCentreY() + 4.0f;
                g.setColour (Palette::controlBg);
                g.fillRoundedRectangle (plot.getX(), lY, plot.getWidth(), barH, 2.0f);
                g.fillRoundedRectangle (plot.getX(), rY, plot.getWidth(), barH, 2.0f);

                g.setColour (Palette::accentTeal);
                g.fillRoundedRectangle (plot.getX(), lY, plot.getWidth() * 0.68f, barH, 2.0f);
                g.fillRoundedRectangle (plot.getX(), rY, plot.getWidth() * 0.64f, barH, 2.0f);
                break;
            }
        }
    }

private:
    Mode mode;
};

/** Card frame with the mockup's teal-dot header and optional subtitle. */
class ModuleCard : public juce::Component
{
public:
    explicit ModuleCard (juce::String cardTitle = {}, juce::String cardSubtitle = {})
        : title (std::move (cardTitle)), subtitle (std::move (cardSubtitle))
    {
        setInterceptsMouseClicks (false, true);
    }

    void setTitle (juce::String newTitle)
    {
        title = std::move (newTitle);
        repaint();
    }

    juce::Rectangle<int> getContentBounds() const
    {
        auto r = getLocalBounds().reduced (8, 6);
        r.removeFromTop (subtitle.isEmpty() ? 22 : 30);
        return r;
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();

        g.setColour (Palette::cardBg);
        g.fillRoundedRectangle (b, 5.0f);

        g.setColour (Palette::borderSubtle);
        g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.0f);

        auto header = b.removeFromTop (subtitle.isEmpty() ? 24.0f : 32.0f);

        g.setColour (Palette::headerBg);
        g.fillRoundedRectangle (header.getX(), header.getY(), header.getWidth(), header.getHeight(), 5.0f);
        g.fillRect (header.getX(), header.getBottom() - 5.0f, header.getWidth(), 5.0f);

        g.setColour (Palette::borderSubtle);
        g.drawLine (header.getX(), header.getBottom(), header.getRight(), header.getBottom(), 1.0f);

        g.setColour (Palette::accentTeal);
        g.fillEllipse (header.getX() + 10.0f, header.getCentreY() - 2.5f, 5.0f, 5.0f);

        g.setColour (Palette::textPrimary);
        g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
        g.drawText (title,
                    juce::Rectangle<int> (juce::roundToInt (header.getX() + 21.0f),
                                          juce::roundToInt (header.getY() + 4.0f),
                                          juce::roundToInt (header.getWidth() - 32.0f), 14),
                    juce::Justification::centredLeft, false);

        if (subtitle.isNotEmpty())
        {
            g.setColour (Palette::textMuted);
            g.setFont (juce::Font (juce::FontOptions (9.0f)));
            g.drawText (subtitle,
                        juce::Rectangle<int> (juce::roundToInt (header.getX() + 21.0f),
                                              juce::roundToInt (header.getY() + 17.0f),
                                              juce::roundToInt (header.getWidth() - 32.0f), 12),
                        juce::Justification::centredLeft, false);
        }
    }

private:
    juce::String title;
    juce::String subtitle;
};

} // namespace smoove::ui
