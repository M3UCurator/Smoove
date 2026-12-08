#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace smoove::ui
{

/** Dark slate + teal palette, shared by every component. */
struct Palette
{
    static inline const juce::Colour windowBg      { 0xff0c1117 };
    static inline const juce::Colour panelBg       { 0xff111821 };
    static inline const juce::Colour cardBg        { 0xff151e29 };
    static inline const juce::Colour headerBg      { 0xff121a24 };
    static inline const juce::Colour controlBg     { 0xff1b2634 };
    static inline const juce::Colour controlHover  { 0xff22303f };
    static inline const juce::Colour borderSubtle  { 0xff263547 };
    static inline const juce::Colour borderStrong  { 0xff33465a };
    static inline const juce::Colour borderActive  { 0xff2dd4bf };
    static inline const juce::Colour accentTeal    { 0xff2dd4bf };
    static inline const juce::Colour accentTealDim { 0xff165e56 };
    static inline const juce::Colour textPrimary   { 0xffe6edf5 };
    static inline const juce::Colour textSecondary { 0xff93a4b8 };
    static inline const juce::Colour textMuted     { 0xff62748a };
    static inline const juce::Colour keyWhite      { 0xffeef3f8 };
    static inline const juce::Colour keyBlack      { 0xff10161e };

    // Legacy aliases used throughout the editor.
    static inline const juce::Colour bgDeep     { windowBg };
    static inline const juce::Colour accentDim  { accentTealDim };
};

class SmooveLookAndFeel : public juce::LookAndFeel_V4
{
public:
    /** Every dropdown matches the preset row, so cards keep their vertical space. */
    static constexpr int compactChoiceHeight = 24;

    /** Read-out / caption font size shared by slider text boxes and teal captions. */
    static constexpr float readoutFontSize = 8.0f;

    /** One caption rule for every parameter control and read-out. */
    static int captionLabelHeight (int areaHeight, bool compact = false)
    {
        return juce::jlimit (compact ? 7 : 8, 13,
                             juce::roundToInt ((float) areaHeight * (compact ? 0.28f : 0.2f)));
    }

    static juce::Font captionFont (int labelHeight, bool compact = false)
    {
        const float size = compact ? 10.0f
                                  : juce::jlimit (7.0f, 9.5f, (float) labelHeight * 0.82f);
        return juce::Font (juce::FontOptions (size, juce::Font::bold));
    }

    SmooveLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, Palette::windowBg);
        setColour (juce::Label::textColourId, Palette::textPrimary);
        setColour (juce::ComboBox::backgroundColourId, Palette::controlBg);
        setColour (juce::ComboBox::textColourId, Palette::textPrimary);
        setColour (juce::ComboBox::outlineColourId, Palette::borderSubtle);
        setColour (juce::ComboBox::arrowColourId, Palette::accentTeal);
        setColour (juce::PopupMenu::backgroundColourId, Palette::cardBg);
        setColour (juce::PopupMenu::textColourId, Palette::textPrimary);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Palette::accentTealDim);
        setColour (juce::PopupMenu::highlightedTextColourId, Palette::textPrimary);
        setColour (juce::TextButton::buttonColourId, Palette::controlBg);
        setColour (juce::TextButton::buttonOnColourId, Palette::accentTealDim);
        setColour (juce::TextButton::textColourOffId, Palette::textPrimary);
        setColour (juce::TextButton::textColourOnId, Palette::accentTeal);
        setColour (juce::ToggleButton::textColourId, Palette::textSecondary);
        setColour (juce::ToggleButton::tickColourId, Palette::accentTeal);
        setColour (juce::ToggleButton::tickDisabledColourId, Palette::borderSubtle);
        setColour (juce::Slider::textBoxTextColourId, Palette::accentTeal);
        setColour (juce::Slider::textBoxBackgroundColourId, Palette::bgDeep);
        setColour (juce::Slider::textBoxOutlineColourId, Palette::borderSubtle);
    }

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override
    {
        // JUCE already excludes the text box from the rotary bounds, so
        // reserving space here again would open a gap that grows with the
        // knob's height. Keep the dial centred in its full drawing area.
        auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();

        const float diameter = juce::jmin (bounds.getWidth(), bounds.getHeight()) - 4.0f;

        if (diameter <= 6.0f)
            return;

        const float radius   = diameter * 0.5f;
        const float cx       = bounds.getCentreX();
        const float cy       = bounds.getCentreY();
        const float arcR     = radius - 2.5f;
        const float thickness = juce::jlimit (2.0f, 3.0f, diameter * 0.09f);

        juce::Path track;
        track.addCentredArc (cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (Palette::borderSubtle);
        g.strokePath (track, juce::PathStrokeType (thickness,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        if (std::abs (angle - rotaryStartAngle) > 0.001f)
        {
            juce::Path value;
            value.addCentredArc (cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);
            g.setColour (slider.isEnabled() ? Palette::accentTeal : Palette::textMuted);
            g.strokePath (value, juce::PathStrokeType (thickness,
                                                       juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
        }

        const float capR = juce::jmax (3.0f, arcR - 4.5f);
        g.setColour (Palette::controlBg);
        g.fillEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
        g.setColour (Palette::borderSubtle);
        g.drawEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.0f);

        juce::Path pointer;
        pointer.startNewSubPath (cx, cy - capR + 2.0f);
        pointer.lineTo (cx, cy - 1.0f);
        pointer.applyTransform (juce::AffineTransform::rotation (angle, cx, cy));
        g.setColour (Palette::textPrimary);
        g.strokePath (pointer, juce::PathStrokeType (1.6f,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float, juce::Slider::SliderStyle,
                           juce::Slider&) override
    {
        const float cy    = (float) y + (float) height * 0.5f;
        const float left  = (float) x + 4.0f;
        const float right = (float) (x + width) - 4.0f;
        const float pos   = juce::jlimit (left, right, sliderPos);

        g.setColour (Palette::borderSubtle);
        g.fillRoundedRectangle (left, cy - 1.5f, right - left, 3.0f, 1.5f);

        g.setColour (Palette::accentTeal);
        g.fillRoundedRectangle (left, cy - 1.5f, juce::jmax (0.0f, pos - left), 3.0f, 1.5f);

        g.fillEllipse (pos - 4.5f, cy - 4.5f, 9.0f, 9.0f);
        g.setColour (Palette::windowBg);
        g.drawEllipse (pos - 4.5f, cy - 4.5f, 9.0f, 9.0f, 1.2f);
    }

    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        auto* label = juce::LookAndFeel_V4::createSliderTextBox (slider);
        label->setColour (juce::Label::textColourId, Palette::accentTeal);
        label->setColour (juce::TextEditor::textColourId, Palette::accentTeal);
        label->setColour (juce::TextEditor::backgroundColourId, Palette::bgDeep);
        label->setColour (juce::TextEditor::outlineColourId, Palette::borderSubtle);
        label->setFont (juce::Font (juce::FontOptions (readoutFontSize)));
        label->setJustificationType (juce::Justification::centred);
        return label;
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                       int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<int> (0, 0, width, height).toFloat();

        g.setColour (isButtonDown ? Palette::controlHover : Palette::controlBg);
        g.fillRoundedRectangle (r, 3.0f);

        g.setColour (box.hasKeyboardFocus (false) ? Palette::accentTeal : Palette::borderSubtle);
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);

        const float arrowW = 10.0f;
        const float cx = r.getRight() - arrowW - 4.0f;
        const float cy = r.getCentreY();

        juce::Path arrow;
        arrow.startNewSubPath (cx, cy - 2.0f);
        arrow.lineTo (cx + arrowW * 0.5f, cy + 2.5f);
        arrow.lineTo (cx + arrowW, cy - 2.0f);

        g.setColour (Palette::accentTeal);
        g.strokePath (arrow, juce::PathStrokeType (1.5f,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override
    {
        return juce::Font (juce::FontOptions (11.0f));
    }

    static juce::Font toggleFont()
    {
        return juce::Font (juce::FontOptions (9.5f, juce::Font::bold));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool isMouseOver, bool) override
    {
        const auto area = button.getLocalBounds().toFloat();
        const bool on = button.getToggleState();

        // Narrow FX cards can leave less room than the text needs. Measure
        // first: shrink the pill, and drop the caption to a centred icon-only
        // switch when there is no legible width left (the tooltip still names it).
        const float pillW = juce::jmin (28.0f, juce::jmax (14.0f, area.getWidth() - 4.0f));
        const float pillH = juce::jmin (14.0f, juce::jmax (10.0f, area.getHeight() - 4.0f));
        const float textX = 2.0f + pillW + 6.0f;
        const float textW = area.getRight() - textX - 1.0f;
        const bool showText = textW >= 22.0f;

        const float pillX = showText ? area.getX() + 2.0f
                                     : area.getX() + (area.getWidth() - pillW) * 0.5f;
        const float pillY = area.getCentreY() - pillH * 0.5f;

        g.setColour (on ? Palette::accentTealDim : Palette::controlBg);
        g.fillRoundedRectangle (pillX, pillY, pillW, pillH, pillH * 0.5f);

        g.setColour (on ? Palette::accentTeal
                        : (isMouseOver ? Palette::textSecondary : Palette::borderSubtle));
        g.drawRoundedRectangle (pillX, pillY, pillW, pillH, pillH * 0.5f, 1.0f);

        const float thumbR = juce::jmin (4.5f, pillH * 0.32f);
        const float thumbX = on ? (pillX + pillW - thumbR - 2.5f)
                                : (pillX + thumbR + 2.5f);
        g.setColour (on ? Palette::accentTeal : Palette::textSecondary);
        g.fillEllipse (thumbX - thumbR, pillY + pillH * 0.5f - thumbR, thumbR * 2.0f, thumbR * 2.0f);

        if (! showText)
            return;

        g.setColour (on ? Palette::textPrimary : Palette::textSecondary);
        g.setFont (toggleFont());
        g.drawFittedText (button.getButtonText(),
                          juce::Rectangle<float> (textX, area.getY(), textW, area.getHeight()).toNearestInt(),
                          juce::Justification::centredLeft, 1, 0.55f);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour&, bool isMouseOver, bool isButtonDown) override
    {
        auto r = button.getLocalBounds().toFloat();
        const bool active = button.getToggleState() || isButtonDown;

        juce::Colour fill = Palette::controlBg;
        if (active)
            fill = Palette::accentTealDim;
        else if (isMouseOver)
            fill = Palette::controlHover;

        g.setColour (fill);
        g.fillRoundedRectangle (r, 3.0f);

        g.setColour (button.getToggleState() ? Palette::accentTeal : Palette::borderSubtle);
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool, bool) override
    {
        g.setFont (juce::Font (juce::FontOptions (11.0f, button.getToggleState() ? juce::Font::bold
                                                                                 : juce::Font::plain)));
        g.setColour (button.getToggleState() ? Palette::accentTeal : Palette::textPrimary);
        g.drawFittedText (button.getButtonText(),
                          button.getLocalBounds().reduced (4, 1),
                          juce::Justification::centred, 1);
    }

    void drawLabel (juce::Graphics& g, juce::Label& label) override
    {
        g.fillAll (label.findColour (juce::Label::backgroundColourId));

        if (! label.isBeingEdited())
        {
            const auto alpha = label.isEnabled() ? 1.0f : 0.5f;
            g.setColour (label.findColour (juce::Label::textColourId).withMultipliedAlpha (alpha));
            g.setFont (label.getFont());
            g.drawFittedText (label.getText(),
                              label.getLocalBounds().reduced (2, 0),
                              label.getJustificationType(),
                              juce::jmax (1, static_cast<int> (label.getHeight() / label.getFont().getHeight())),
                              label.getMinimumHorizontalScale());
        }
    }
};

} // namespace smoove::ui
