#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginProcessor.h"
#include "SynthLookAndFeel.h"

//==============================================================================
class FMSynthAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit FMSynthAudioProcessorEditor (FMSynthAudioProcessor&);
    ~FMSynthAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    //== Small reusable controls =============================================
    // The tiny caption above a knob or choice follows the control's height, with
    // legibility floors, so it keeps its share of a freely resized window.
    static int paramLabelHeight (int controlHeight, bool compact)
    {
        const float ratio = compact ? 0.33f : 0.062f;
        const int   h     = juce::roundToInt ((float) controlHeight * ratio);

        return compact ? juce::jlimit (7, 12, h) : juce::jlimit (9, 13, h);
    }

    static juce::Font paramLabelFont (int labelHeight)
    {
        return juce::Font (juce::FontOptions (juce::jlimit (7.0f, 9.5f, (float) labelHeight * 0.79f),
                                             juce::Font::bold));
    }

    struct ParamKnob : public juce::Component
    {
        ParamKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                   const juce::String& displayName)
            : attachment (state, paramId, slider)
        {
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 66, 13);
            addAndMakeVisible (slider);

            name.setText (displayName, juce::dontSendNotification);
            name.setJustificationType (juce::Justification::centred);
            name.setFont (juce::Font (juce::FontOptions (9.5f, juce::Font::bold)));
            name.setColour (juce::Label::textColourId, juce::Colour (0xff8c93a8));
            addAndMakeVisible (name);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            const int labelH = paramLabelHeight (r.getHeight(), false);

            name.setFont (paramLabelFont (labelH));
            name.setBounds (r.removeFromTop (labelH));
            slider.setBounds (r);
        }

        juce::Slider slider;
        juce::Label name;
        juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    };

    struct ParamChoice : public juce::Component
    {
        ParamChoice (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                     const juce::String& displayName)
            : attachment (state, paramId, box)
        {
            if (auto* p = state.getParameter (paramId))
                box.addItemList (p->getAllValueStrings(), 1);

            box.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (box);

            if (displayName.isNotEmpty())
            {
                name.setText (displayName, juce::dontSendNotification);
                name.setJustificationType (juce::Justification::centredLeft);
                name.setFont (juce::Font (juce::FontOptions (9.5f, juce::Font::bold)));
                name.setColour (juce::Label::textColourId, juce::Colour (0xff8c93a8));
                addAndMakeVisible (name);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds();

            if (name.getText().isNotEmpty())
            {
                const int labelH = paramLabelHeight (r.getHeight(), true);

                name.setFont (paramLabelFont (labelH));
                name.setBounds (r.removeFromTop (labelH));
            }

            box.setBounds (r);
        }

        juce::Label name;
        juce::ComboBox box;
        juce::AudioProcessorValueTreeState::ComboBoxAttachment attachment;
    };

    struct ParamToggle : public juce::Component
    {
        ParamToggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                     const juce::String& displayName)
            : attachment (state, paramId, button)
        {
            button.setButtonText (displayName);
            addAndMakeVisible (button);
        }

        void resized() override  { button.setBounds (getLocalBounds()); }

        juce::ToggleButton button;
        juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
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
        PeakMeter (FMSynthAudioProcessor& p, SynthLookAndFeel& l) : proc (p), lnf (l) { startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            lnf.drawPeakMeter (g, getLocalBounds().toFloat(), proc.getPeakLevel (0), proc.getPeakLevel (1));
        }

    private:
        void timerCallback() override  { repaint(); }

        FMSynthAudioProcessor& proc;
        SynthLookAndFeel& lnf;
    };

    struct WavePreview : public juce::Component, private juce::Timer
    {
        WavePreview (FMSynthAudioProcessor& p, SynthLookAndFeel& l) : proc (p), lnf (l) { startTimerHz (15); }

        void paint (juce::Graphics& g) override
        {
            SynthLookAndFeel::WavePreviewSettings settings;

            for (int i = 0; i < 3; ++i)
            {
                const auto suffix = juce::String (i + 1);

                if (auto* w = proc.apvts.getRawParameterValue ("osc" + suffix + "_wave"))
                    settings.waves[i] = (int) w->load();

                if (auto* r = proc.apvts.getRawParameterValue ("osc" + suffix + "_ratio"))
                    settings.ratios[i] = r->load();

                if (auto* l = proc.apvts.getRawParameterValue ("osc" + suffix + "_level"))
                    settings.levels[i] = l->load();
            }

            settings.fm21 = proc.apvts.getRawParameterValue ("fm_2to1")->load();
            settings.fm32 = proc.apvts.getRawParameterValue ("fm_3to2")->load();
            settings.fm31 = proc.apvts.getRawParameterValue ("fm_3to1")->load();
            settings.fmEnv = proc.apvts.getRawParameterValue ("fm_env_depth")->load();

            lnf.drawFMWavePreview (g, getLocalBounds().toFloat(), settings);
        }

    private:
        void timerCallback() override  { repaint(); }

        FMSynthAudioProcessor& proc;
        SynthLookAndFeel& lnf;
    };

    //== Helpers =============================================================
    void refreshPresetBox();
    void showSavePresetDialog();
    void showDeletePresetDialog();

    FMSynthAudioProcessor& processor;
    SynthLookAndFeel lnf;

    juce::GroupComponent oscGroup[3], fmGroup, filterGroup, lfoGroup, ampGroup, modGroup,
                         chorusGroup, delayGroup, masterGroup;

    juce::OwnedArray<ParamChoice> oscWave;
    juce::OwnedArray<ParamKnob>   oscRatio, oscFine, oscLevel;
    juce::OwnedArray<ParamKnob>   fmKnobs;
    juce::OwnedArray<ParamChoice> filterType;
    juce::OwnedArray<ParamKnob>   filterKnobs;
    juce::OwnedArray<ParamChoice> lfoChoices;
    juce::OwnedArray<ParamToggle> lfoToggles;
    juce::OwnedArray<ParamKnob>   lfoKnobs;
    juce::OwnedArray<ParamKnob>   ampKnobs, modKnobs;
    juce::OwnedArray<ParamKnob>   chorusKnobs;
    juce::OwnedArray<ParamToggle> delayToggles, masterToggles;
    juce::OwnedArray<ParamChoice> delayChoices;
    juce::OwnedArray<ParamKnob>   delayKnobs;
    juce::OwnedArray<ParamKnob>   masterKnobs;

    juce::ComboBox presetBox;
    juce::TextButton prevPreset { "<" }, nextPreset { ">" }, savePreset { "Save" }, deletePreset { "Del" };

    WavePreview wavePreview { processor, lnf };
    PeakMeter   peakMeter   { processor, lnf };

    PitchWheel pitchWheel;
    juce::Slider modWheel;
    juce::MidiKeyboardComponent keyboard;

    juce::Label pitchLabel, modLabel;

    juce::Rectangle<int> headerArea, titleArea;

    bool updatingPresetBox = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FMSynthAudioProcessorEditor)
};
