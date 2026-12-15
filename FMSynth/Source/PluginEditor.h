#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_data_structures/juce_data_structures.h>

#include <functional>
#include <memory>
#include <vector>

#include "PluginProcessor.h"
#include "SmooveFormat.h"
#include "SmooveLayout.h"
#include "EqualizerPanCard.h"
#include "SmooveLookAndFeel.h"
#include "ModMatrixCard.h"

#if defined(SMOOVE_HAS_LOGO) && SMOOVE_HAS_LOGO
 #include "BinaryData.h"
#endif

//==============================================================================
class FMSynthAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::Timer,
                                    private juce::ChangeListener,
                                    private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit FMSynthAudioProcessorEditor (FMSynthAudioProcessor&);
    ~FMSynthAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using ModuleCard = smoove::ui::ModuleCard;

    //== Small reusable controls =============================================
    struct ParamKnob : public juce::Component
    {
        ParamKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                   const juce::String& displayName, bool compact = false, bool tealCaption = false,
                   bool compactReadout = false)
            : attachment (state, paramId, slider), isCompact (compact), isTealCaption (tealCaption),
              isCompactReadout (compactReadout)
        {
            // One shared formatter keeps every read-out short and consistent.
            const auto kind = smoove::ui::ValueFormat::kindForParameter (paramId);

            slider.textFromValueFunction = [kind] (double v)
            {
                return smoove::ui::ValueFormat::text (kind, v);
            };

            slider.valueFromTextFunction = [kind] (const juce::String& t)
            {
                return smoove::ui::ValueFormat::value (kind, t);
            };

            slider.updateText();

            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            // Pin the read-out colour on the slider itself so it resolves to teal
            // even before the editor's look-and-feel chain is reachable (e.g. in
            // production builds where the box is first created at construction).
            slider.setColour (juce::Slider::textBoxTextColourId, smoove::ui::Palette::accentTeal);
            slider.setColour (juce::Slider::textBoxBackgroundColourId, smoove::ui::Palette::bgDeep);
            slider.setColour (juce::Slider::textBoxOutlineColourId, smoove::ui::Palette::borderSubtle);
            slider.setTextBoxStyle ((compact && ! compactReadout) ? juce::Slider::NoTextBox
                                                                   : juce::Slider::TextBoxBelow,
                                    false, 64, 13);
            applyReadoutStyle();
            addAndMakeVisible (slider);

            name.setText (displayName, juce::dontSendNotification);
            name.setJustificationType (juce::Justification::centred);
            name.setColour (juce::Label::textColourId,
                            tealCaption ? smoove::ui::Palette::accentTeal
                                        : smoove::ui::Palette::textMuted);
            addAndMakeVisible (name);

            // Screen readers announce the parameter, not just the knob.
            slider.setTitle (displayName);
            slider.setDescription (displayName + " - drag up or down to adjust");
        }

        void resized() override
        {
            auto r = getLocalBounds();
            const int labelH = smoove::ui::SmooveLookAndFeel::captionLabelHeight (r.getHeight(), isCompact);

            if (isTealCaption)
                name.setFont (juce::Font (juce::FontOptions (smoove::ui::SmooveLookAndFeel::readoutFontSize)));
            else
                name.setFont (smoove::ui::SmooveLookAndFeel::captionFont (labelH, isCompact));

            name.setBounds (r.removeFromTop (labelH));

            if (! isCompact || isCompactReadout)
                slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false,
                                        juce::jlimit (30, 64, r.getWidth()),
                                        isCompactReadout ? 11 : juce::jlimit (11, 14, labelH + 3));

            // setTextBoxStyle can recreate the label with the current
            // LookAndFeel's colours, so re-apply teal to whatever label exists.
            applyReadoutStyle();
            slider.setBounds (r);
        }

        // Colour the slider's actual text-box label directly, so the read-out
        // cannot fall back to the LookAndFeel's default text colour.
        void applyReadoutStyle()
        {
            for (int i = 0; i < slider.getNumChildComponents(); ++i)
            {
                if (auto* label = dynamic_cast<juce::Label*> (slider.getChildComponent (i)))
                {
                    label->setColour (juce::Label::textColourId, smoove::ui::Palette::accentTeal);
                    label->setColour (juce::Label::backgroundColourId, smoove::ui::Palette::bgDeep);
                    label->setColour (juce::Label::outlineColourId, smoove::ui::Palette::borderSubtle);
                    label->setColour (juce::TextEditor::textColourId, smoove::ui::Palette::accentTeal);
                    label->setColour (juce::TextEditor::backgroundColourId, smoove::ui::Palette::bgDeep);
                    label->setColour (juce::TextEditor::outlineColourId, smoove::ui::Palette::borderSubtle);
                    label->setFont (juce::Font (juce::FontOptions (smoove::ui::SmooveLookAndFeel::readoutFontSize)));
                }
            }
        }

        juce::Slider slider;
        juce::Label name;
        juce::AudioProcessorValueTreeState::SliderAttachment attachment;
        bool isCompact = false;
        bool isTealCaption = false;
        bool isCompactReadout = false;
    };

    struct ParamChoice : public juce::Component
    {
        ParamChoice (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                     const juce::String& displayName, bool compact = false)
            : isCompact (compact)
        {
            if (auto* pc = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramId)))
                box.addItemList (pc->choices, 1);
            else if (auto* p = state.getParameter (paramId))
                box.addItemList (p->getAllValueStrings(), 1);

            // Fill the list first: the attachment picks the item by counting
            // the list, so an empty list leaves the box blank or on the wrong
            // wave until the parameter changes again.
            attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
                state, paramId, box);

            box.setJustificationType (juce::Justification::centred);
            // The parameter id gives tests and automation a stable handle.
            box.setComponentID (paramId);
            box.setTitle (displayName.isNotEmpty() ? displayName : paramId);
            box.setDescription ((displayName.isNotEmpty() ? displayName : paramId) + " - choose from the list");
            addAndMakeVisible (box);

            if (displayName.isNotEmpty())
            {
                name.setText (displayName, juce::dontSendNotification);
                name.setJustificationType (compact ? juce::Justification::centred
                                                   : juce::Justification::centredLeft);
                name.setColour (juce::Label::textColourId, smoove::ui::Palette::textMuted);
                addAndMakeVisible (name);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds();

            const int choiceH = juce::jmin (r.getHeight(),
                                            smoove::ui::SmooveLookAndFeel::compactChoiceHeight);

            const bool hasName = name.getText().isNotEmpty();
            const int labelH = hasName
                                 ? smoove::ui::SmooveLookAndFeel::captionLabelHeight (r.getHeight(), isCompact)
                                 : 0;

            // Keep the caption and the compact dropdown centred as one group.
            auto cell = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), labelH + choiceH));

            if (hasName)
            {
                name.setFont (smoove::ui::SmooveLookAndFeel::captionFont (labelH, isCompact));
                name.setBounds (cell.removeFromTop (juce::jmin (cell.getHeight(), labelH)));
            }

            box.setBounds (cell.removeFromTop (juce::jmin (cell.getHeight(), choiceH)));
        }

        juce::Label name;
        juce::ComboBox box;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
        bool isCompact = false;
    };

    struct ParamToggle : public juce::Component
    {
        ParamToggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                     const juce::String& displayName)
            : attachment (state, paramId, button)
        {
            button.setButtonText (displayName);
            button.setTitle (displayName);
            button.setDescription (displayName + " - toggle on or off");
            addAndMakeVisible (button);
        }

        void resized() override  { button.setBounds (getLocalBounds()); }

        juce::ToggleButton button;
        juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
    };

    //== Logo lock-up, kept at its own aspect ratio ===========================
    struct LogoComponent : public juce::Component
    {
        LogoComponent()
        {
            setInterceptsMouseClicks (false, false);
            logoImage.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (logoImage);

           #if defined(SMOOVE_HAS_LOGO) && SMOOVE_HAS_LOGO
            image = juce::ImageFileFormat::loadFrom (BinaryData::smoovelogo_png,
                                                     (size_t) BinaryData::smoovelogo_pngSize);

            if (image.isValid())
                logoImage.setImage (image, juce::RectanglePlacement::stretchToFit);
           #endif
        }

        void resized() override
        {
            if (! image.isValid())
                return;

            // A flex container with one centred item whose size follows the
            // image aspect ratio. The item is fitted inside the available
            // space, so the logo never stretches when the window is resized.
            const float aspect = (float) image.getWidth() / (float) image.getHeight();
            const auto area = getLocalBounds().toFloat();

            float itemW = area.getWidth();
            float itemH = aspect > 0.0f ? itemW / aspect : area.getHeight();

            if (itemH > area.getHeight())
            {
                itemH = area.getHeight();
                itemW = itemH * aspect;
            }

            juce::FlexBox flex;
            flex.flexDirection = juce::FlexBox::Direction::row;
            flex.justifyContent = juce::FlexBox::JustifyContent::center;
            flex.alignItems = juce::FlexBox::AlignItems::center;
            flex.items.add (juce::FlexItem (logoImage)
                                .withWidth (juce::jmax (1.0f, itemW))
                                .withHeight (juce::jmax (1.0f, itemH)));
            flex.performLayout (area);
        }

        void paint (juce::Graphics& g) override
        {
            if (image.isValid())
                return;

            // Fallback wordmark when the logo file is not part of the build.
            auto r = getLocalBounds();

            if (r.isEmpty())
                return;

            const float h = (float) r.getHeight();
            const float titleSize = juce::jlimit (11.0f, 22.0f, h * 0.42f);
            const float barWidth = juce::jlimit (2.5f, 4.0f, h * 0.08f);
            const auto textRect = r.withTrimmedLeft (juce::roundToInt (barWidth + 7.0f));

            g.setColour (smoove::ui::Palette::accentTeal);
            g.fillRoundedRectangle ((float) r.getX() + 6.0f, (float) r.getY() + 4.0f,
                                    barWidth, h - 8.0f, barWidth * 0.5f);

            g.setColour (smoove::ui::Palette::textPrimary);
            g.setFont (juce::Font (juce::FontOptions (titleSize, juce::Font::bold)));
            g.drawText ("SMOOVE", textRect, juce::Justification::centredLeft, false);

            g.setColour (smoove::ui::Palette::textMuted);
            g.setFont (juce::Font (juce::FontOptions (juce::jlimit (7.0f, 10.5f, titleSize * 0.44f),
                                                        juce::Font::bold)));
            g.drawText ("FM / SUBTRACTIVE · 3 OSC · 16 V",
                        textRect.translated (0, juce::roundToInt (titleSize * 0.85f)),
                        juce::Justification::centredLeft, false);
        }

        juce::Image image;
        juce::ImageComponent logoImage;
    };

    struct PitchWheel : public juce::Slider
    {
        PitchWheel() : juce::Slider (juce::Slider::LinearVertical, juce::Slider::NoTextBox)
        {
            setRange (0.0, 16383.0, 1.0);
            setValue (8192.0, juce::dontSendNotification);
            setDoubleClickReturnValue (true, 8192.0);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            juce::Slider::mouseUp (e);
            setValue (8192.0, juce::sendNotificationSync);
        }
    };

    struct PeakMeter : public juce::Component, private juce::Timer
    {
        explicit PeakMeter (FMSynthAudioProcessor& p) : proc (p) { startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();

            g.setColour (smoove::ui::Palette::bgDeep);
            g.fillRoundedRectangle (b, 3.0f);
            g.setColour (smoove::ui::Palette::borderSubtle);
            g.drawRoundedRectangle (b.reduced (0.5f), 3.0f, 1.0f);

            auto inner = b.reduced (5.0f, 4.0f);
            const float barW = (inner.getWidth() - 4.0f) * 0.5f;

            for (int ch = 0; ch < 2; ++ch)
            {
                auto bar = juce::Rectangle<float> (inner.getX() + (float) ch * (barW + 4.0f),
                                                   inner.getY(), barW, inner.getHeight());

                g.setColour (smoove::ui::Palette::controlBg);
                g.fillRect (bar);

                const float level = juce::jlimit (0.0f, 1.0f, proc.getPeakLevel (ch));
                const float filledH = bar.getHeight() * level;

                g.setColour (level > 0.88f ? juce::Colour (0xffe0674d) : smoove::ui::Palette::accentTeal);
                g.fillRect (bar.withHeight (filledH).translated (0.0f, bar.getHeight() - filledH));

                g.setColour (smoove::ui::Palette::borderSubtle);
                g.drawRect (bar, 1.0f);
            }
        }

    private:
        void timerCallback() override  { repaint(); }

        FMSynthAudioProcessor& proc;
    };

    struct ModRowWatcher : public juce::Timer
    {
        std::function<void()> callback;
        void timerCallback() override { if (callback != nullptr) callback(); }
    };

    struct TempoReadout : public juce::Component, private juce::Timer
    {
        explicit TempoReadout (FMSynthAudioProcessor& p) : proc (p) { startTimerHz (6); }

        void paint (juce::Graphics& g) override
        {
            g.setColour (smoove::ui::Palette::textPrimary);
            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
            g.drawText ("BPM " + juce::String (proc.getCurrentBpm(), 1),
                        getLocalBounds(), juce::Justification::centred, false);
        }

    private:
        void timerCallback() override
        {
            const auto bpm = proc.getCurrentBpm();

            if (isShowing() && bpm != lastBpm)
            {
                lastBpm = bpm;
                repaint();
            }
        }

        FMSynthAudioProcessor& proc;
        double lastBpm = -1.0;
    };

    struct WavePreview : public juce::Component, private juce::Timer
    {
        explicit WavePreview (FMSynthAudioProcessor& p) : proc (p) { startTimerHz (20); }

        /** Deterministic white noise for the scope, so repaints stay stable. */
        static float noise (float seed)
        {
            const auto x = std::sin (seed * 12.9898f + 78.233f) * 43758.5453f;
            return 2.0f * (x - std::floor (x)) - 1.0f;
        }

        static float wave (int type, float phase, float pulseWidth = 0.5f,
                           const smoove::dsp::Wavetable::Table* wavetable = nullptr)
        {
            phase -= std::floor (phase);

            switch (type)
            {
                case 0:  return std::sin (juce::MathConstants<float>::twoPi * phase);
                case 1:  return 4.0f * std::abs (phase - 0.5f) - 1.0f;
                case 2:  return 2.0f * phase - 1.0f;
                case 3:  return phase < pulseWidth ? 1.0f : -1.0f;
                case 4:  return noise (phase);
                case 5:  return wavetable != nullptr ? wavetable->sample (phase) : 0.0f;
                default: return phase < pulseWidth ? 1.0f : -1.0f;
            }
        }

        /** LFO shapes: 4 is sample & hold rather than oscillator noise. */
        static float lfoWave (int type, float phase)
        {
            phase -= std::floor (phase);

            if (type == 4)
                return noise (std::floor (phase));

            return wave (type, phase);
        }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();

            g.setColour (smoove::ui::Palette::bgDeep);
            g.fillRoundedRectangle (b, 4.0f);
            g.setColour (smoove::ui::Palette::borderSubtle);
            g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 1.0f);

            auto inner = b.reduced (8.0f, 5.0f);

            g.setColour (smoove::ui::Palette::borderSubtle.withAlpha (0.45f));
            g.drawHorizontalLine (juce::roundToInt (inner.getCentreY()), inner.getX(), inner.getRight());

            int   waves[3] {};
            float ratios[3] {};
            float levels[3] {};

            for (int i = 0; i < 3; ++i)
            {
                const auto suffix = juce::String (i + 1);

                if (auto* w = proc.apvts.getRawParameterValue ("osc" + suffix + "_wave"))
                    waves[i] = (int) w->load();

                if (auto* r = proc.apvts.getRawParameterValue ("osc" + suffix + "_ratio"))
                    ratios[i] = r->load();

                if (auto* l = proc.apvts.getRawParameterValue ("osc" + suffix + "_level"))
                    levels[i] = l->load();
            }

            const float fm21 = proc.apvts.getRawParameterValue ("fm_2to1")->load();
            const float fm32 = proc.apvts.getRawParameterValue ("fm_3to2")->load();
            const float fm31 = proc.apvts.getRawParameterValue ("fm_3to1")->load();
            const float fmEnv = proc.apvts.getRawParameterValue ("fm_env_depth")->load();

            float pulseWidth = 0.5f;
            if (auto* pw = proc.apvts.getRawParameterValue ("pulse_width"))
                pulseWidth = juce::jlimit (0.05f, 0.95f, pw->load());

            auto wavetableSnapshot = proc.wavetable.snapshot();
            const auto* wavetableTable = wavetableSnapshot.get();

            // Each oscillator gets its own trace, and the sum is drawn on top
            // in full strength. That shows what every source adds to the mix.
            juce::Path sumPath;
            juce::Path oscPath[3];
            bool oscUsed[3] = { levels[0] > 0.005f, levels[1] > 0.005f, levels[2] > 0.005f };
            const int steps = 180;

            for (int s = 0; s < steps; ++s)
            {
                const float phase = (float) s / (float) (steps - 1) * 4.0f;
                const float p3 = phase * ratios[2];
                const float s3 = wave (waves[2], p3, pulseWidth, wavetableTable);
                const float s2 = wave (waves[1], phase * ratios[1] + s3 * fm32 * 0.5f, pulseWidth, wavetableTable);
                const float s1 = wave (waves[0], phase * ratios[0]
                                                      + s2 * fm21 * 0.5f
                                                      + s3 * fm31 * 0.5f, pulseWidth, wavetableTable);

                const float x = inner.getX() + inner.getWidth() * (float) s / (float) (steps - 1);
                const float oscSamples[3] = { s1, s2, s3 };

                for (int i = 0; i < 3; ++i)
                {
                    if (! oscUsed[i])
                        continue;

                    const float v = juce::jlimit (-1.0f, 1.0f, oscSamples[i] * levels[i]);
                    const float y = inner.getCentreY() - v * inner.getHeight() * 0.45f;

                    if (s == 0)
                        oscPath[i].startNewSubPath (x, y);
                    else
                        oscPath[i].lineTo (x, y);
                }

                float v = s1 * levels[0] + s2 * levels[1] + s3 * levels[2];
                v = juce::jlimit (-1.0f, 1.0f, v * (1.0f + fmEnv * 0.4f));

                const float y = inner.getCentreY() - v * inner.getHeight() * 0.45f;

                if (s == 0)
                    sumPath.startNewSubPath (x, y);
                else
                    sumPath.lineTo (x, y);
            }

            g.setColour (smoove::ui::Palette::textSecondary.withAlpha (0.45f));

            for (int i = 0; i < 3; ++i)
                if (oscUsed[i])
                    g.strokePath (oscPath[i], juce::PathStrokeType (1.0f));

            g.setColour (smoove::ui::Palette::accentTeal);
            g.strokePath (sumPath, juce::PathStrokeType (1.6f));
        }

    private:
        void timerCallback() override
        {
            // A hidden page must not keep repainting its graphs.
            if (isShowing())
                repaint();
        }

        FMSynthAudioProcessor& proc;
    };

    //== Thin parameter read-outs painted as scope/diagram cards ===============
    struct ParamGraph : public juce::Component, private juce::Timer
    {
        enum Kind { ampEnv, modEnv, filterCurve, lfoWave, routing };

        ParamGraph (FMSynthAudioProcessor& p, Kind k) : proc (p), kind (k) { startTimerHz (12); }

        float param (const char* id, float fallback) const
        {
            if (auto* p = proc.apvts.getRawParameterValue (id))
                return p->load();

            return fallback;
        }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();

            g.setColour (smoove::ui::Palette::bgDeep);
            g.fillRoundedRectangle (b, 3.0f);
            g.setColour (smoove::ui::Palette::borderSubtle);
            g.drawRoundedRectangle (b.reduced (0.5f), 3.0f, 1.0f);

            if (b.getWidth() < 12.0f || b.getHeight() < 12.0f)
                return;

            auto inner = b.reduced (7.0f, 6.0f);

            switch (kind)
            {
                case ampEnv:
                case modEnv:    paintEnvelope (g, inner, kind == modEnv); break;
                case filterCurve: paintFilter (g, inner); break;
                case lfoWave:   paintLfo (g, inner); break;
                case routing:   paintRouting (g, inner); break;
            }
        }

    private:
        void timerCallback() override
        {
            // A hidden page must not keep repainting its graphs.
            if (isShowing())
                repaint();
        }

        void paintEnvelope (juce::Graphics& g, juce::Rectangle<float> inner, bool mod)
        {
            // The amp controls store ms and percent; the mod envelope stores
            // seconds and 0..1. The drawing below works in seconds.
            const auto scale = [mod] (float v) { return mod ? v : v * 0.001f; };
            const float a = scale (param (mod ? "mod_attack"  : "amp_attack",  mod ? 0.005f : 2.0f));
            const float d = scale (param (mod ? "mod_decay"   : "amp_decay",   mod ? 0.3f   : 225.0f));
            const float r = scale (param (mod ? "mod_release" : "amp_release", mod ? 0.3f   : 400.0f));
            const float s = mod ? param ("mod_sustain", 0.0f)
                                : param ("amp_sustain", 26.0f) * 0.01f;

            const float w = inner.getWidth();
            const float h = inner.getHeight();

            const float attackX = inner.getX() + w * juce::jmin (0.28f, 0.04f + a * 0.45f);
            const float decayX  = attackX + w * juce::jmin (0.4f, 0.08f + d * 0.45f);
            const float releaseX = inner.getRight() - w * juce::jlimit (0.06f, 0.3f, 0.04f + r * 0.35f);
            const float sustainY = inner.getY() + h * (1.0f - juce::jlimit (0.0f, 1.0f, s));

            juce::Path path;
            path.startNewSubPath (inner.getX(), inner.getBottom());
            path.lineTo (attackX, inner.getY());
            path.lineTo (decayX, sustainY);
            path.lineTo (juce::jmax (decayX, releaseX), sustainY);
            path.lineTo (inner.getRight(), inner.getBottom());

            g.setColour (smoove::ui::Palette::accentTeal.withAlpha (0.25f));
            g.strokePath (path, juce::PathStrokeType (3.0f));

            g.setColour (smoove::ui::Palette::accentTeal);
            g.strokePath (path, juce::PathStrokeType (1.5f));
        }

        void paintFilter (juce::Graphics& g, juce::Rectangle<float> inner)
        {
            const float cutoff = juce::jmax (20.0f, param ("filter_cutoff", 8000.0f));
            const float res = param ("filter_res", 0.15f);
            const float norm = juce::jlimit (0.0f, 1.0f,
                std::log (cutoff / 20.0f) / std::log (1000.0f));

            const float w = inner.getWidth();
            const float h = inner.getHeight();
            const float x = inner.getX() + w * norm;
            const float topY = inner.getY() + h * 0.16f;
            const float bottomY = inner.getBottom() - h * 0.08f;

            juce::Path path;
            path.startNewSubPath (inner.getX(), topY);
            path.lineTo (x - w * 0.03f, topY);
            path.quadraticTo (x, topY, x + w * 0.02f, topY + (bottomY - topY) * (0.35f + res * 0.2f));
            path.lineTo (x + w * 0.05f, bottomY);
            path.lineTo (inner.getRight(), bottomY);

            g.setColour (smoove::ui::Palette::accentTeal);
            g.strokePath (path, juce::PathStrokeType (1.6f));
        }

        void paintLfo (juce::Graphics& g, juce::Rectangle<float> inner)
        {
            const int   waveType = (int) param ("lfo_wave", 0.0f);
            const float rate = param ("lfo_rate", 5.0f);
            const float cycles = juce::jlimit (1.0f, 4.0f, rate * 0.25f);

            juce::Path path;
            const int steps = 140;

            for (int s = 0; s < steps; ++s)
            {
                const float phase = (float) s / (float) (steps - 1) * cycles;
                const float v = WavePreview::lfoWave (waveType, phase);
                const float x = inner.getX() + inner.getWidth() * (float) s / (float) (steps - 1);
                const float y = inner.getCentreY() - v * inner.getHeight() * 0.42f;

                if (s == 0)
                    path.startNewSubPath (x, y);
                else
                    path.lineTo (x, y);
            }

            g.setColour (smoove::ui::Palette::accentTeal);
            g.strokePath (path, juce::PathStrokeType (1.4f));
        }

        void paintRouting (juce::Graphics& g, juce::Rectangle<float> inner)
        {
            const float w = inner.getWidth();
            const float h = inner.getHeight();

            const juce::Point<float> osc1 (inner.getX() + 10.0f, inner.getY() + h * 0.2f);
            const juce::Point<float> osc2 (inner.getX() + 10.0f, inner.getY() + h * 0.5f);
            const juce::Point<float> osc3 (inner.getX() + 10.0f, inner.getY() + h * 0.8f);
            const juce::Point<float> fm   (inner.getX() + w * 0.52f, inner.getY() + h * 0.5f);
            const juce::Point<float> filt (inner.getRight() - 12.0f, inner.getY() + h * 0.5f);

            const float fm21 = param ("fm_2to1", 0.0f);
            const float fm32 = param ("fm_3to2", 0.0f);
            const float fm31 = param ("fm_3to1", 0.0f);

            auto line = [&g] (juce::Point<float> a, juce::Point<float> b)
            {
                g.setColour (smoove::ui::Palette::borderStrong);
                g.drawLine (juce::Line<float> (a, b), 1.2f);
            };

            auto node = [&g] (juce::Point<float> p, bool active)
            {
                const auto rect = juce::Rectangle<float> (9.0f, 9.0f).withCentre (p);

                g.setColour (active ? smoove::ui::Palette::accentTeal
                                    : smoove::ui::Palette::controlBg);
                g.fillEllipse (rect);

                g.setColour (smoove::ui::Palette::borderStrong);
                g.drawEllipse (rect, 1.0f);
            };

            line (osc3, fm);
            line (osc2, fm);
            line (fm, filt);

            node (osc1, true);
            node (osc2, fm21 > 0.01f);
            node (osc3, fm32 + fm31 > 0.01f);
            node (fm, fm21 + fm32 + fm31 > 0.01f);
            node (filt, true);
        }

        FMSynthAudioProcessor& proc;
        Kind kind;
    };

    //== Helpers =============================================================
    void refreshPresetBox();
    void addModulationRow (int destIndex, int srcIndex, float depth01);
    void updateAddModButtonState();
    void showSavePresetDialog();
    void showSaveAllPresetsDialog();
    void showImportPresetsDialog();
    void showDeletePresetDialog();

    void rememberEditorSize();
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void parameterChanged (const juce::String& parameterID, float newValue) override;

    /** Time only applies in free mode, and the beat division only in sync
        mode. Greying out the control that has no effect keeps the card honest. */
    void updateDelayModeUi();

    void setPage (bool synthPage);
    void applyUiScale (int percent);
    void paintHeaderArea (juce::Graphics&);
    void chooseWavetableFile();

    /** Everything that scales with the UI-scale selector lives in here. */
    class ScaleRoot : public juce::Component
    {
    public:
        explicit ScaleRoot (FMSynthAudioProcessorEditor& e) noexcept : editor (e) {}

        void paint (juce::Graphics& g) override  { editor.paintHeaderArea (g); }

    private:
        FMSynthAudioProcessorEditor& editor;
    };

    FMSynthAudioProcessor& processor;
    smoove::ui::SmooveLookAndFeel lnf;

    ScaleRoot content { *this };

    int  uiScalePercent = 100;

    ModuleCard oscCard      { "OSCILLATORS" };
    ModuleCard fmCard       { "FM MATRIX" };
    ModuleCard lfoCard      { "LFO" };
    ModuleCard modEnvCard   { "MOD ENVELOPE" };
    ModuleCard utilCard     { "ROUTING" };
    ModuleCard ampEnvCard   { "AMP ENVELOPE" };
    ModuleCard filterCard   { "FILTER" };
    ModuleCard modCard      { "MOD MATRIX" };

    ModuleCard fxBanner     { "FX CHAIN & SIGNAL PATH",
                              "EQ / PAN  ->  CHORUS  ->  DELAY  ->  MASTER POLISH" };
    smoove::ui::EqualizerPanCard eqPanCard { processor.apvts };
    ModuleCard chorusCard   { "CHORUS", "Stereo Modulation" };
    ModuleCard delayCard    { "DELAY", "Rhythm & Ambience" };
    ModuleCard masterCard   { "MASTER POLISH", "Level & Clip Protection" };

    juce::OwnedArray<ParamChoice> oscWave;
    juce::TextButton loadWavButton { "Load WAV" };
    juce::Label wavNameLabel;
    std::unique_ptr<juce::FileChooser> wavChooser;
    std::unique_ptr<juce::FileChooser> presetFolderChooser;
    juce::OwnedArray<ParamKnob>   oscRatio, oscFine, oscLevel, oscSub, oscNoise;
    juce::OwnedArray<ParamToggle> oscToggles;
    juce::OwnedArray<ParamKnob>   oscGlobalKnobs;
    juce::OwnedArray<ParamKnob>   fmKnobs;
    juce::OwnedArray<ParamChoice> filterType;
    juce::OwnedArray<ParamKnob>   filterKnobs;
    juce::OwnedArray<ParamChoice> lfoChoices;
    juce::OwnedArray<ParamToggle> lfoToggles;
    juce::OwnedArray<ParamKnob>   lfoKnobs;
    smoove::ui::ModMatrixCard modMatrix { processor.apvts };
    juce::OwnedArray<ParamKnob>   ampKnobs, modKnobs;
    juce::OwnedArray<ParamChoice> unisonChoice;
    juce::OwnedArray<ParamKnob>   macroKnobs;
    juce::OwnedArray<ParamToggle> chorusToggles;
    juce::OwnedArray<ParamKnob>   chorusKnobs;
    juce::OwnedArray<ParamToggle> delayToggles;
    juce::OwnedArray<ParamChoice> delayChoices;
    juce::OwnedArray<ParamKnob>   delayKnobs;
    juce::OwnedArray<ParamChoice> masterChoices;
    juce::OwnedArray<ParamKnob>   masterKnobs;

    juce::ComboBox presetBox;
    juce::TextButton prevPreset { "<" }, nextPreset { ">" },
                     savePreset { "Save" }, saveAllPreset { "All" },
                     importPreset { "Imp" },
                     deletePreset { "Del" },
                     groupPreset { "CAT" },
                     initPreset { "Init" }, randomPreset { "Rnd" },
                     similarPreset { "Sim" };

    juce::TextButton synthTab { "SYNTH" }, fxTab { "FX" };
    juce::TextButton addModButton { "+" };
    juce::ComboBox uiScaleBox;

    LogoComponent logo;
    WavePreview wavePreview { processor };
    PeakMeter   peakMeter   { processor };
    TempoReadout tempoReadout { processor };
    ParamKnob masterVolume { processor.apvts, "master_gain", "MASTER", true, false, false };
    ModRowWatcher modRowWatcher;

    ParamGraph ampGraph    { processor, ParamGraph::ampEnv };
    ParamGraph modGraph    { processor, ParamGraph::modEnv };
    ParamGraph filterGraph { processor, ParamGraph::filterCurve };
    ParamGraph lfoGraph    { processor, ParamGraph::lfoWave };
    ParamGraph routingGraph{ processor, ParamGraph::routing };


    PitchWheel pitchWheel;
    juce::Slider modWheel;
    juce::MidiKeyboardComponent keyboard;

    juce::Label pitchLabel, modLabel;

    juce::Rectangle<int> headerArea, titleArea, bpmArea;

    bool updatingPresetBox = false;

    // Remembers the window size the user last chose, across sessions.
    std::unique_ptr<juce::PropertiesFile> sizeStore;
    int lastStoredWidth  = -1;
    int lastStoredHeight = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FMSynthAudioProcessorEditor)
};
