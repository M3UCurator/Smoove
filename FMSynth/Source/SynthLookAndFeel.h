#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "SynthVoice.h"

//==============================================================================
/** Modern vector look-and-feel: Serum/Vital style knobs, pills, scope and meter. */
class SynthLookAndFeel : public juce::LookAndFeel_V4
{
public:
    //== Palette ==============================================================
    static juce::Colour bg()        { return juce::Colour (0xff0a0c11); }
    static juce::Colour panel()     { return juce::Colour (0xff12151d); }
    static juce::Colour panelTop()  { return juce::Colour (0xff181c26); }
    static juce::Colour outline()   { return juce::Colour (0xff262c3a); }
    static juce::Colour accent()    { return juce::Colour (0xff3fe6d6); }
    static juce::Colour accent2()   { return juce::Colour (0xff8b7dff); }
    static juce::Colour amber()     { return juce::Colour (0xffffb84d); }
    static juce::Colour text()      { return juce::Colour (0xffe8edf7); }
    static juce::Colour dimText()   { return juce::Colour (0xff8b95ab); }

    //== UI scale ==============================================================
    /** Group titles are drawn by this look-and-feel, so the editor tells it how
        much the window is scaled to keep titles clear of their controls. */
    void  setUiScale (float newScale) noexcept  { uiScale = juce::jlimit (0.5f, 2.0f, newScale); }
    float getUiScale() const noexcept          { return uiScale; }

    struct WavePreviewSettings
    {
        int   waves[3]  { 0, 0, 0 };
        float ratios[3] { 1.0f, 2.0f, 3.0f };
        float levels[3] { 1.0f, 0.0f, 0.0f };
        float fm21 { 0.0f }, fm32 { 0.0f }, fm31 { 0.0f }, fmEnv { 0.0f };
    };

    SynthLookAndFeel()
    {
        using namespace juce;

        setColour (Slider::rotarySliderFillColourId,    accent());
        setColour (Slider::rotarySliderOutlineColourId, Colour (0xff2a3040));
        setColour (Slider::thumbColourId,               text());
        setColour (Slider::textBoxTextColourId,         Colour (0xffc9d2e3));
        setColour (Slider::textBoxOutlineColourId,      Colours::transparentBlack);
        setColour (Slider::textBoxBackgroundColourId,   Colours::transparentBlack);
        setColour (Slider::trackColourId,               accent());
        setColour (Slider::backgroundColourId,          Colour (0xff10141c));

        setColour (ComboBox::backgroundColourId,        Colour (0xff1a1f2a));
        setColour (ComboBox::textColourId,              text());
        setColour (ComboBox::outlineColourId,           outline());
        setColour (ComboBox::arrowColourId,             accent());

        setColour (PopupMenu::backgroundColourId,              Colour (0xff11151d));
        setColour (PopupMenu::textColourId,                    text());
        setColour (PopupMenu::highlightedBackgroundColourId,   accent());
        setColour (PopupMenu::highlightedTextColourId,         Colour (0xff0a0c11));

        setColour (TextButton::buttonColourId,          Colour (0xff1a1f2a));
        setColour (TextButton::buttonOnColourId,        Colour (0xff223040));
        setColour (TextButton::textColourOffId,         Colour (0xffc9d2e3));
        setColour (TextButton::textColourOnId,          text());

        setColour (ToggleButton::textColourId,          dimText());
        setColour (ToggleButton::tickColourId,          accent());
        setColour (ToggleButton::tickDisabledColourId,  Colour (0xff303747));

        setColour (Label::textColourId,                 dimText());
        setColour (GroupComponent::outlineColourId,     outline());
        setColour (GroupComponent::textColourId,        dimText());

        setColour (MidiKeyboardComponent::whiteNoteColourId,          Colour (0xffdfe6f2));
        setColour (MidiKeyboardComponent::blackNoteColourId,          Colour (0xff151a23));
        setColour (MidiKeyboardComponent::keySeparatorLineColourId,   Colour (0xff3a4152));
        setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, Colour (0x553fe6d6));
        setColour (MidiKeyboardComponent::keyDownOverlayColourId,     Colour (0xcc3fe6d6));
        setColour (MidiKeyboardComponent::textLabelColourId,          Colour (0xff8b95ab));
        setColour (MidiKeyboardComponent::shadowColourId,             Colours::transparentBlack);

        setColour (AlertWindow::backgroundColourId,     panel());
        setColour (AlertWindow::textColourId,           text());
        setColour (AlertWindow::outlineColourId,        outline());
        setColour (TextEditor::backgroundColourId,      Colour (0xff10141c));
        setColour (TextEditor::textColourId,            text());
        setColour (TextEditor::highlightColourId,       accent().withAlpha (0.35f));
        setColour (TextEditor::outlineColourId,         outline());
        setColour (TextEditor::focusedOutlineColourId,  accent());
    }

    //==============================================================================
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider& slider) override
    {
        const auto area = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;

        if (radius < 4.0f)
            return;

        const auto  centre = area.getCentre();
        const float angle  = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        const float ringR  = radius - 1.5f;

        // outer tick ring
        const int ticks = 21;

        for (int i = 0; i < ticks; ++i)
        {
            const float t  = (float) i / (float) (ticks - 1);
            const float a  = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
            const float ln = (i % 5 == 0) ? 3.5f : 1.8f;
            const float sn = std::sin (a), cs = std::cos (a);

            g.setColour (outline().brighter (i % 5 == 0 ? 0.25f : 0.0f)
                             .withAlpha (i % 5 == 0 ? 0.95f : 0.55f));
            g.drawLine (centre.x + sn * (ringR - ln), centre.y - cs * (ringR - ln),
                        centre.x + sn * ringR,       centre.y - cs * ringR, 1.0f);
        }

        const float arcR = ringR - 7.0f;

        if (arcR < 4.0f)
            return;

        const float lineW = juce::jmax (2.0f, arcR * 0.17f);
        const auto  fill  = slider.findColour (juce::Slider::rotarySliderFillColourId);

        // track
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (slider.findColour (juce::Slider::rotarySliderOutlineColourId));
        g.strokePath (track, juce::PathStrokeType (lineW, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));

        if (std::abs (angle - rotaryStartAngle) > 0.002f)
        {
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);

            // neon glow
            g.setColour (fill.withAlpha (0.16f));
            g.strokePath (value, juce::PathStrokeType (lineW * 3.0f, juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));

            g.setColour (fill);
            g.strokePath (value, juce::PathStrokeType (lineW, juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
        }

        // knob body
        const float bodyR = arcR - lineW * 1.9f;

        if (bodyR > 2.5f)
        {
            const juce::ColourGradient body (juce::Colour (0xff2b3242), centre.x, centre.y - bodyR,
                                              juce::Colour (0xff12161f), centre.x, centre.y + bodyR, false);
            g.setGradientFill (body);
            g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);

            g.setColour (juce::Colour (0x66ffffff).withAlpha (0.10f));
            g.drawEllipse (centre.x - bodyR * 0.86f, centre.y - bodyR * 0.86f,
                           bodyR * 1.72f, bodyR * 1.72f, 1.0f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.0f);

            juce::Path pointer;
            const float pointerLength = bodyR * 0.82f;
            pointer.addRoundedRectangle (-lineW * 0.22f, -pointerLength,
                                         lineW * 0.44f, pointerLength * 0.55f, lineW * 0.22f);
            pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (centre));
            g.setColour (fill.brighter (0.55f));
            g.fillPath (pointer);
        }
    }

    //==============================================================================
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float,
                           juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (style != juce::Slider::LinearVertical)
        {
            juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0.0f, 0.0f, style, slider);
            return;
        }

        const auto r = juce::Rectangle<int> (x, y, width, height).toFloat();

        g.setColour (juce::Colour (0xff0e1218));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (outline());
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);

        const auto track = r.withSizeKeepingCentre (5.0f, r.getHeight() - 10.0f);
        g.setColour (juce::Colour (0xff1a1f2a));
        g.fillRoundedRectangle (track, 2.5f);

        auto filled = track.withTop (juce::jlimit (track.getY(), track.getBottom(), sliderPos));
        g.setColour (slider.findColour (juce::Slider::trackColourId).withAlpha (0.9f));
        g.fillRoundedRectangle (filled, 2.5f);

        g.setColour (text());
        g.fillRoundedRectangle (juce::Rectangle<float> (r.getX() + 3.0f, sliderPos - 3.0f,
                                                        r.getWidth() - 6.0f, 6.0f), 3.0f);
    }

    //==============================================================================
    void drawComboBox (juce::Graphics& g, int width, int height, bool,
                        int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<float> (0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f);

        g.setColour (juce::Colour (0xff1a1f2a));
        g.fillRoundedRectangle (r, 4.0f);

        g.setColour (box.isMouseOver() ? accent().withAlpha (0.55f) : outline());
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        const float cx = (float) width - 11.0f;
        const float cy = (float) height * 0.5f;

        juce::Path chevron;
        chevron.startNewSubPath (cx - 3.4f, cy - 1.4f);
        chevron.lineTo (cx, cy + 2.0f);
        chevron.lineTo (cx + 3.4f, cy - 1.4f);

        g.setColour (accent());
        g.strokePath (chevron, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour&, bool isMouseOver, bool isButtonDown) override
    {
        const auto r = button.getLocalBounds().toFloat().reduced (0.5f);

        auto top = juce::Colour (0xff1d2330);
        auto bottom = juce::Colour (0xff141922);

        if (isButtonDown)      { top = juce::Colour (0xff26303f); bottom = juce::Colour (0xff1a2029); }
        else if (isMouseOver)  { top = juce::Colour (0xff242c3b); bottom = juce::Colour (0xff191f29); }

        juce::ColourGradient fill (top, 0.0f, 0.0f, bottom, 0.0f, r.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (r, 4.0f);

        g.setColour (isMouseOver ? accent().withAlpha (0.55f) : outline());
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                            bool isMouseOver, bool) override
    {
        const auto r = button.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = button.getToggleState();

        auto fill = on ? accent().withAlpha (0.16f) : juce::Colour (0xff141922);

        if (isMouseOver)
            fill = fill.brighter (0.12f);

        g.setColour (fill);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? accent().withAlpha (0.75f) : outline());
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        constexpr float dot = 4.5f;
        g.setColour (on ? accent() : juce::Colour (0xff3a4152));
        g.fillEllipse (r.getX() + 7.0f, r.getCentreY() - dot * 0.5f, dot, dot);

        g.setColour (on ? text() : dimText());
        g.setFont (juce::Font (juce::FontOptions (9.5f, juce::Font::bold)));
        g.drawText (button.getButtonText(), r.withTrimmedLeft (16.0f),
                    juce::Justification::centredLeft, false);
    }

    //==============================================================================
    void drawGroupComponentOutline (juce::Graphics& g, int width, int height,
                                     const juce::String& text, const juce::Justification&,
                                     juce::GroupComponent&) override
    {
        const auto bounds = juce::Rectangle<float> (0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f);

        juce::ColourGradient fill (panelTop(), 0.0f, 0.0f, juce::Colour (0xff0f1219), 0.0f, bounds.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (bounds, 7.0f);

        g.setColour (outline());
        g.drawRoundedRectangle (bounds.reduced (0.5f), 7.0f, 1.0f);

        if (text.isNotEmpty())
        {
            // Title strip and type scale with the UI, staying inside the top
            // margin the editor reserves for it (22 * scale) at any window size.
            const float s = uiScale;

            const float barW = juce::jlimit (1.5f, 5.0f, 3.0f * s);
            const float barX = 10.0f * s;
            const float barY = 6.0f * s;
            const float barH = 11.0f * s;

            g.setColour (accent());
            g.fillRoundedRectangle (barX, barY, barW, barH, barW * 0.5f);

            const float titleSize = juce::jlimit (7.0f, 10.0f, 10.0f * s);
            const float titleX    = 18.0f * s;
            const float titleY    = 4.0f * s;
            const float titleH    = juce::jmax (titleSize, 16.0f * s);
            const float titleW    = juce::jmax (0.0f, (float) width - titleX - 8.0f * s);

            const auto titleRect = juce::Rectangle<int> (juce::roundToInt (titleX),
                                                          juce::roundToInt (titleY),
                                                          juce::roundToInt (titleW),
                                                          juce::roundToInt (titleH));

            g.setColour (dimText());
            g.setFont (juce::Font (juce::FontOptions (titleSize, juce::Font::bold)));
            g.drawText (text.toUpperCase(), titleRect, juce::Justification::centredLeft, true);
        }
    }

    //==============================================================================
    void drawFMWavePreview (juce::Graphics& g, juce::Rectangle<float> area,
                             const WavePreviewSettings& s) const
    {
        if (area.getWidth() < 8.0f || area.getHeight() < 8.0f)
            return;

        g.setColour (juce::Colour (0xff0b0e14));
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (outline());
        g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);

        const auto inner = area.reduced (10.0f, 7.0f);
        const float midY = inner.getCentreY();
        const float halfH = inner.getHeight() * 0.44f;

        // grid
        g.setColour (juce::Colour (0x10ffffff));

        for (int i = 1; i < 4; ++i)
            g.drawVerticalLine ((int) (inner.getX() + inner.getWidth() * (float) i / 4.0f),
                                inner.getY(), inner.getBottom());

        g.setColour (juce::Colour (0x1affffff));
        g.drawLine (inner.getX(), midY, inner.getRight(), midY, 1.0f);

        const int steps = juce::jmax (96, (int) inner.getWidth());
        const float cycles = 2.0f;

        const float ratio[3] { juce::jmax (0.001f, s.ratios[0]),
                               juce::jmax (0.001f, s.ratios[1]),
                               juce::jmax (0.001f, s.ratios[2]) };

        const float idx21 = s.fm21 * 2.0f;
        const float idx32 = s.fm32 * 2.0f;
        const float idx31 = s.fm31 * 2.0f;

        juce::Path curve;
        double p1 = 0.0, p2 = 0.0, p3 = 0.0;

        for (int i = 0; i < steps; ++i)
        {
            const float inc1 = ratio[0] * cycles / (float) steps;
            const float inc2 = ratio[1] * cycles / (float) steps;
            const float inc3 = ratio[2] * cycles / (float) steps;

            const float s3 = fm3::oscillatorSample (s.waves[2], (float) p3, inc3);
            const float s2 = fm3::oscillatorSample (s.waves[1], (float) p2 + s3 * idx32, inc2);
            const float s1 = fm3::oscillatorSample (s.waves[0], (float) p1 + s2 * idx21 + s3 * idx31, inc1);

            const float value = juce::jlimit (-1.15f, 1.15f,
                s1 * s.levels[0] + s2 * s.levels[1] + s3 * s.levels[2]);

            const float px = inner.getX() + inner.getWidth() * (float) i / (float) (steps - 1);
            const float py = midY - value * halfH * 0.82f;

            if (i == 0) curve.startNewSubPath (px, py);
            else        curve.lineTo (px, py);

            p1 = fm3::wrapPhase ((float) (p1 + inc1));
            p2 = fm3::wrapPhase ((float) (p2 + inc2));
            p3 = fm3::wrapPhase ((float) (p3 + inc3));
        }

        // filled body
        juce::Path filled (curve);
        filled.lineTo (inner.getRight(), midY);
        filled.lineTo (inner.getX(), midY);
        filled.closeSubPath();

        juce::ColourGradient fillGrad (accent().withAlpha (0.22f), 0.0f, inner.getY(),
                                        accent2().withAlpha (0.02f), 0.0f, inner.getBottom(), false);
        g.setGradientFill (fillGrad);
        g.fillPath (filled);

        // neon stroke
        g.setColour (accent().withAlpha (0.20f));
        g.strokePath (curve, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));
        g.setColour (accent());
        g.strokePath (curve, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));
    }

    //==============================================================================
    void drawPeakMeter (juce::Graphics& g, juce::Rectangle<float> area, float leftGain, float rightGain) const
    {
        g.setColour (juce::Colour (0xff0b0e14));
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (outline());
        g.drawRoundedRectangle (area.reduced (0.5f), 5.0f, 1.0f);

        auto inner = area.reduced (6.0f, 8.0f);
        const float barW = (inner.getWidth() - 6.0f) * 0.5f;

        auto channelL = inner.removeFromLeft (barW);
        inner.removeFromLeft (6.0f);

        drawMeterBar (g, channelL, leftGain);
        drawMeterBar (g, inner, rightGain);
    }

private:
    float uiScale = 1.0f;

    static float gainToNormalised (float gain) noexcept
    {
        const float db = juce::Decibels::gainToDecibels (juce::jmax (1.0e-6f, gain), -60.0f);
        return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    }

    static void drawMeterBar (juce::Graphics& g, juce::Rectangle<float> bar, float gain)
    {
        const int segments = juce::jmax (10, (int) (bar.getHeight() / 4.0f));
        const float segH = bar.getHeight() / (float) segments;
        const float level = gainToNormalised (gain) * (float) segments;

        for (int i = 0; i < segments; ++i)
        {
            const float t = (float) i / (float) (segments - 1);
            const auto colour = SynthLookAndFeel::accent()
                                    .interpolatedWith (SynthLookAndFeel::amber(),
                                                       juce::jlimit (0.0f, 1.0f, t * 1.5f - 0.5f))
                                    .interpolatedWith (juce::Colour (0xffff5a5a),
                                                       juce::jlimit (0.0f, 1.0f, t * 2.6f - 1.7f));

            const auto segRect = juce::Rectangle<float> (bar.getX(),
                                                          bar.getBottom() - (float) (i + 1) * segH + 0.6f,
                                                          bar.getWidth(), segH - 1.2f);

            g.setColour (i < level ? colour : colour.withAlpha (0.10f));
            g.fillRect (segRect);
        }
    }
};
