#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace smoove::ui
{

struct Palette
{
    static inline const juce::Colour bgDeep       { 0xff0f1418 };
    static inline const juce::Colour panelBg      { 0xff141b20 };
    static inline const juce::Colour headerBg     { 0xff1a232a };
    static inline const juce::Colour controlBg    { 0xff1d272f };
    static inline const juce::Colour controlHover { 0xff24313b };
    static inline const juce::Colour borderSubtle { 0xff27353f };
    static inline const juce::Colour borderStrong { 0xff364956 };
    static inline const juce::Colour textPrimary  { 0xffe4eef4 };
    static inline const juce::Colour textMuted    { 0xff8fa3b0 };
    static inline const juce::Colour accentTeal   { 0xff25d6c8 };
    static inline const juce::Colour accentDim    { 0xff155e5a };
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
        setColour(juce::ResizableWindow::backgroundColourId, Palette::bgDeep);
        setColour(juce::Label::textColourId, Palette::textPrimary);
        setColour(juce::ComboBox::backgroundColourId, Palette::controlBg);
        setColour(juce::ComboBox::textColourId, Palette::textPrimary);
        setColour(juce::ComboBox::outlineColourId, Palette::borderSubtle);
        setColour(juce::ComboBox::arrowColourId, Palette::accentTeal);
        setColour(juce::PopupMenu::backgroundColourId, Palette::headerBg);
        setColour(juce::PopupMenu::textColourId, Palette::textPrimary);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, Palette::controlHover);
        setColour(juce::PopupMenu::highlightedTextColourId, Palette::accentTeal);
        setColour(juce::TextButton::buttonColourId, Palette::controlBg);
        setColour(juce::TextButton::buttonOnColourId, Palette::accentDim);
        setColour(juce::TextButton::textColourOffId, Palette::textPrimary);
        setColour(juce::TextButton::textColourOnId, Palette::accentTeal);
        setColour(juce::Slider::textBoxTextColourId, Palette::accentTeal);
        setColour(juce::Slider::textBoxBackgroundColourId, Palette::bgDeep);
        setColour(juce::Slider::textBoxOutlineColourId, Palette::borderSubtle);
    }

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat();
        if (slider.getTextBoxPosition() == juce::Slider::TextBoxBelow)
            bounds.removeFromBottom(juce::jmin(16.0f, bounds.getHeight() * 0.28f));

        bounds = bounds.reduced(2.0f);
        const float diameter = juce::jmin(bounds.getWidth(), bounds.getHeight());
        if (diameter <= 4.0f)
            return;

        const float radius = diameter * 0.5f;
        const auto centre = bounds.getCentre();
        const float arcThickness = juce::jlimit(2.0f, 4.0f, diameter * 0.085f);
        const float arcRadius = radius - arcThickness * 0.5f - 1.0f;

        juce::Path trackArc;
        trackArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius,
                               0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(Palette::borderSubtle);
        g.strokePath(trackArc, juce::PathStrokeType(arcThickness,
                                                    juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));

        const float toAngle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
        if (std::abs(toAngle - rotaryStartAngle) > 0.001f)
        {
            juce::Path valueArc;
            valueArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius,
                                   0.0f, rotaryStartAngle, toAngle, true);
            g.setColour(slider.isEnabled() ? Palette::accentTeal : Palette::textMuted);
            g.strokePath(valueArc, juce::PathStrokeType(arcThickness,
                                                        juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
        }

        const float capRadius = juce::jmax(3.0f, arcRadius - arcThickness - 2.0f);
        juce::Rectangle<float> capRect(centre.x - capRadius, centre.y - capRadius,
                                       capRadius * 2.0f, capRadius * 2.0f);

        g.setColour(Palette::controlBg);
        g.fillEllipse(capRect);

        g.setColour(Palette::borderStrong);
        g.drawEllipse(capRect.reduced(0.5f), 1.0f);

        const float tickOuter = capRadius - 1.5f;
        const float tickInner = juce::jmax(1.5f, capRadius * 0.35f);
        const float sinA = std::sin(toAngle);
        const float cosA = std::cos(toAngle);

        g.setColour(Palette::textPrimary);
        g.drawLine(centre.x + sinA * tickInner,
                   centre.y - cosA * tickInner,
                   centre.x + sinA * tickOuter,
                   centre.y - cosA * tickOuter,
                   juce::jlimit(1.5f, 2.5f, diameter * 0.05f));
    }

    juce::Label* createSliderTextBox(juce::Slider& slider) override
    {
        auto* label = juce::LookAndFeel_V4::createSliderTextBox(slider);
        // Compact read-out so longer values (e.g. "8.00 kHz") fit the narrowest box.
        // Colour is set explicitly here (not only via findColour at creation time)
        // so the teal read-out survives in production builds where the slider's
        // look-and-feel chain is not yet resolved when the box is first created.
        label->setColour(juce::Label::textColourId, Palette::accentTeal);
        label->setColour(juce::TextEditor::textColourId, Palette::accentTeal);
        label->setColour(juce::TextEditor::backgroundColourId, Palette::bgDeep);
        label->setColour(juce::TextEditor::outlineColourId, Palette::borderSubtle);
        label->setFont(juce::Font(juce::FontOptions(readoutFontSize)));
        label->setJustificationType(juce::Justification::centred);
        return label;
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                      int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<int>(0, 0, width, height).toFloat();

        g.setColour(isButtonDown ? Palette::controlHover : Palette::controlBg);
        g.fillRoundedRectangle(r, 3.0f);

        g.setColour(box.hasKeyboardFocus(false) ? Palette::accentTeal : Palette::borderSubtle);
        g.drawRoundedRectangle(r.reduced(0.5f), 3.0f, 1.0f);

        const float arrowW = 10.0f;
        const float cx = r.getRight() - arrowW - 4.0f;
        const float cy = r.getCentreY();

        juce::Path arrow;
        arrow.startNewSubPath(cx, cy - 2.0f);
        arrow.lineTo(cx + arrowW * 0.5f, cy + 2.5f);
        arrow.lineTo(cx + arrowW, cy - 2.0f);

        g.setColour(Palette::accentTeal);
        g.strokePath(arrow, juce::PathStrokeType(1.5f,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }

    juce::Font getComboBoxFont(juce::ComboBox&) override
    {
        return juce::Font(juce::FontOptions(11.0f));
    }

    // "BYPASS" / "SYNC" / "CLIP" have to fit a 24 px row next to the tick.
    static juce::Font toggleFont()
    {
        return juce::Font (juce::FontOptions (10.5f, juce::Font::bold));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool isMouseOver, bool isButtonDown) override
    {
        auto bounds = button.getLocalBounds().toFloat();
        const bool on = button.getToggleState();

        g.setColour (on ? Palette::accentDim
                        : (isMouseOver || isButtonDown ? Palette::controlHover : Palette::controlBg));
        g.fillRoundedRectangle (bounds, 3.0f);

        g.setColour (on ? Palette::accentTeal : Palette::borderSubtle);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.0f);

        auto textArea = bounds.reduced (4.0f, 1.0f);
        const float tickSize = juce::jlimit (8.0f, 11.0f, textArea.getHeight() - 2.0f);
        juce::Rectangle<float> tick (textArea.getX(),
                                     textArea.getCentreY() - tickSize * 0.5f,
                                     tickSize, tickSize);

        g.setColour (on ? Palette::accentTeal : Palette::textMuted);
        g.drawRoundedRectangle (tick.reduced (0.5f), 2.0f, 1.0f);

        if (on)
        {
            juce::Path check;
            check.startNewSubPath (tick.getX() + tickSize * 0.22f, tick.getCentreY());
            check.lineTo (tick.getCentreX() - 0.5f, tick.getBottom() - tickSize * 0.28f);
            check.lineTo (tick.getRight() - tickSize * 0.22f, tick.getY() + tickSize * 0.28f);
            g.strokePath (check, juce::PathStrokeType (1.6f,
                                                       juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
        }

        g.setColour (on ? Palette::textPrimary : Palette::textMuted);
        g.setFont (toggleFont());
        g.drawFittedText (button.getButtonText(),
                          textArea.withTrimmedLeft (tickSize + 4.0f).toNearestInt(),
                          juce::Justification::centredLeft, 1);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour&, bool isMouseOver, bool isButtonDown) override
    {
        auto r = button.getLocalBounds().toFloat();
        const bool active = button.getToggleState() || isButtonDown;

        juce::Colour fill = Palette::controlBg;
        if (active)
            fill = Palette::accentDim;
        else if (isMouseOver)
            fill = Palette::controlHover;

        g.setColour(fill);
        g.fillRoundedRectangle(r, 3.0f);

        g.setColour(button.getToggleState() ? Palette::accentTeal : Palette::borderSubtle);
        g.drawRoundedRectangle(r.reduced(0.5f), 3.0f, 1.0f);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& button,
                        bool isMouseOver, bool isButtonDown) override
    {
        juce::ignoreUnused(isMouseOver, isButtonDown);
        g.setFont(juce::Font(juce::FontOptions(11.0f, button.getToggleState() ? juce::Font::bold
                                                                              : juce::Font::plain)));
        g.setColour(button.getToggleState() ? Palette::accentTeal : Palette::textPrimary);
        g.drawFittedText(button.getButtonText(),
                         button.getLocalBounds().reduced(4, 1),
                         juce::Justification::centred, 1);
    }

    void drawLabel(juce::Graphics& g, juce::Label& label) override
    {
        g.fillAll(label.findColour(juce::Label::backgroundColourId));

        if (! label.isBeingEdited())
        {
            const auto alpha = label.isEnabled() ? 1.0f : 0.5f;
            g.setColour(label.findColour(juce::Label::textColourId).withMultipliedAlpha(alpha));
            g.setFont(label.getFont());
            g.drawFittedText(label.getText(),
                             label.getLocalBounds().reduced(2, 0),
                             label.getJustificationType(),
                             juce::jmax(1, static_cast<int>(label.getHeight() / label.getFont().getHeight())),
                             label.getMinimumHorizontalScale());
        }
    }
};

} // namespace smoove::ui
