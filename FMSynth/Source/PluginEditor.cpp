#include "PluginEditor.h"

namespace
{
    constexpr int designW = 1240;
    constexpr int designH = 830;
}

//==============================================================================
FMSynthAudioProcessorEditor::FMSynthAudioProcessorEditor (FMSynthAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);

    auto addKnob = [this] (const juce::String& paramId, const juce::String& text,
                           juce::OwnedArray<ParamKnob>& target)
    {
        auto* knob = new ParamKnob (processor.apvts, paramId, text);
        target.add (knob);
        addAndMakeVisible (knob);
    };

    auto addChoice = [this] (const juce::String& paramId, const juce::String& text,
                             juce::OwnedArray<ParamChoice>& target)
    {
        auto* choice = new ParamChoice (processor.apvts, paramId, text);
        target.add (choice);
        addAndMakeVisible (choice);
    };

    auto addToggle = [this] (const juce::String& paramId, const juce::String& text,
                             juce::OwnedArray<ParamToggle>& target)
    {
        auto* toggle = new ParamToggle (processor.apvts, paramId, text);
        target.add (toggle);
        addAndMakeVisible (toggle);
    };

    //== Groups ==============================================================
    const juce::StringArray oscTitles { "OSC 1", "OSC 2", "OSC 3" };

    for (int i = 0; i < 3; ++i)
    {
        oscGroup[i].setText (oscTitles[i]);
        addAndMakeVisible (oscGroup[i]);
    }

    fmGroup.setText ("FM MATRIX");
    filterGroup.setText ("FILTER");
    lfoGroup.setText ("LFO");
    ampGroup.setText ("AMP ENVELOPE");
    modGroup.setText ("MOD ENVELOPE");
    chorusGroup.setText ("CHORUS");
    delayGroup.setText ("DELAY");
    masterGroup.setText ("MASTER");

    for (auto* group : { &fmGroup, &filterGroup, &lfoGroup, &ampGroup, &modGroup,
                         &chorusGroup, &delayGroup, &masterGroup })
        addAndMakeVisible (*group);

    //== Oscillators =========================================================
    for (int i = 0; i < 3; ++i)
    {
        const auto suffix = juce::String (i + 1);

        addChoice ("osc" + suffix + "_wave", "WAVE", oscWave);
        addKnob   ("osc" + suffix + "_ratio", "RATIO", oscRatio);
        addKnob   ("osc" + suffix + "_fine", "FINE", oscFine);
        addKnob   ("osc" + suffix + "_level", "LEVEL", oscLevel);
    }

    addKnob ("fm_2to1", "2 > 1", fmKnobs);
    addKnob ("fm_3to2", "3 > 2", fmKnobs);
    addKnob ("fm_3to1", "3 > 1", fmKnobs);
    addKnob ("fm_env_depth", "MOD ENV", fmKnobs);

    //== Filter ==============================================================
    addChoice ("filter_type", "TYPE", filterType);
    addKnob   ("filter_cutoff", "CUTOFF", filterKnobs);
    addKnob   ("filter_res", "RES", filterKnobs);
    addKnob   ("filter_env_amt", "ENV AMT", filterKnobs);

    //== LFO =================================================================
    addChoice ("lfo_wave", "WAVE", lfoChoices);
    addChoice ("lfo_div", "DIV", lfoChoices);
    addToggle ("lfo_sync", "SYNC", lfoToggles);
    addToggle ("lfo_retrig", "RETRIG", lfoToggles);
    addKnob   ("lfo_rate", "RATE", lfoKnobs);
    addKnob   ("lfo_filter_amt", "> CUTOFF", lfoKnobs);
    addKnob   ("lfo_pitch_amt", "> PITCH", lfoKnobs);
    addKnob   ("lfo_fm_amt", "> FM", lfoKnobs);

    //== Envelopes ===========================================================
    addKnob ("amp_attack", "ATTACK", ampKnobs);
    addKnob ("amp_decay", "DECAY", ampKnobs);
    addKnob ("amp_sustain", "SUSTAIN", ampKnobs);
    addKnob ("amp_release", "RELEASE", ampKnobs);

    addKnob ("mod_attack", "ATTACK", modKnobs);
    addKnob ("mod_decay", "DECAY", modKnobs);
    addKnob ("mod_sustain", "SUSTAIN", modKnobs);
    addKnob ("mod_release", "RELEASE", modKnobs);

    //== FX ==================================================================
    addKnob ("chorus_rate", "RATE", chorusKnobs);
    addKnob ("chorus_depth", "DEPTH", chorusKnobs);
    addKnob ("chorus_mix", "MIX", chorusKnobs);

    addToggle ("delay_sync", "SYNC", delayToggles);
    addChoice ("delay_div", "DIV", delayChoices);
    addKnob   ("delay_time", "TIME", delayKnobs);
    addKnob   ("delay_feedback", "FEEDBACK", delayKnobs);
    addKnob   ("delay_damping", "DAMPING", delayKnobs);
    addKnob   ("delay_mix", "MIX", delayKnobs);

    //== Master ==============================================================
    addKnob   ("master_drive", "DRIVE", masterKnobs);
    addKnob   ("master_gain", "GAIN", masterKnobs);
    addToggle ("master_clip", "CLIP", masterToggles);

    //== Preset bar ==========================================================
    presetBox.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (presetBox);

    presetBox.onChange = [this]
    {
        if (! updatingPresetBox)
            processor.presetManager.loadPreset (presetBox.getSelectedId() - 1);
    };

    for (auto* button : { &prevPreset, &nextPreset, &savePreset, &deletePreset })
        addAndMakeVisible (*button);

    prevPreset.onClick = [this] { processor.presetManager.previousPreset(); refreshPresetBox(); };
    nextPreset.onClick = [this] { processor.presetManager.nextPreset(); refreshPresetBox(); };
    savePreset.onClick = [this] { showSavePresetDialog(); };
    deletePreset.onClick = [this] { showDeletePresetDialog(); };

    refreshPresetBox();

    //== Display / wheels / keyboard =========================================
    addAndMakeVisible (wavePreview);
    addAndMakeVisible (peakMeter);

    addAndMakeVisible (pitchWheel);
    pitchWheel.onValueChange = [this] { processor.setPitchWheelFromUi ((int) pitchWheel.getValue()); };

    modWheel.setSliderStyle (juce::Slider::LinearVertical);
    modWheel.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    modWheel.setRange (0.0, 127.0, 1.0);
    modWheel.setValue (0.0, juce::dontSendNotification);
    modWheel.onValueChange = [this] { processor.setModWheelFromUi ((int) modWheel.getValue()); };
    addAndMakeVisible (modWheel);

    for (auto* label : { &pitchLabel, &modLabel })
    {
        label->setJustificationType (juce::Justification::centred);
        label->setFont (juce::Font (juce::FontOptions (9.0f, juce::Font::bold)));
        label->setColour (juce::Label::textColourId, juce::Colour (0xff7f8ba3));
        label->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (*label);
    }

    pitchLabel.setText ("PITCH", juce::dontSendNotification);
    modLabel.setText ("MOD", juce::dontSendNotification);

    keyboard.setAvailableRange (24, 96);
    keyboard.setLowestVisibleKey (36);
    keyboard.setKeyPressBaseOctave (4);
    keyboard.setScrollButtonsVisible (false);
    addAndMakeVisible (keyboard);

    // Free resizing in both axes: the layout adapts per axis instead of being
    // locked to the design aspect ratio.
    setResizable (true, true);
    setResizeLimits (designW / 2, designH / 2, designW * 2, designH * 2);

    setSize (designW, designH);
}

FMSynthAudioProcessorEditor::~FMSynthAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

//==============================================================================
void FMSynthAudioProcessorEditor::refreshPresetBox()
{
    updatingPresetBox = true;

    presetBox.clear (juce::dontSendNotification);
    presetBox.addItemList (processor.presetManager.getPresetNames(), 1);
    presetBox.setSelectedId (processor.presetManager.getCurrentPresetIndex() + 1,
                             juce::dontSendNotification);

    updatingPresetBox = false;
}

void FMSynthAudioProcessorEditor::showSavePresetDialog()
{
    auto* window = new juce::AlertWindow ("Save Preset", "Preset name:",
                                          juce::MessageBoxIconType::NoIcon, this);

    window->addTextEditor ("name", processor.presetManager.getCurrentPresetName());
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        if (result == 1)
        {
            const auto name = window->getTextEditorContents ("name").trim();

            if (name.isNotEmpty())
            {
                processor.presetManager.saveUserPreset (name);
                refreshPresetBox();
            }
        }
    }), true);
}

void FMSynthAudioProcessorEditor::showDeletePresetDialog()
{
    if (! processor.presetManager.isCurrentPresetUser())
        return;

    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Delete Preset",
        "Delete \"" + processor.presetManager.getCurrentPresetName() + "\" from the preset folder?",
        "Delete", "Cancel", this,
        juce::ModalCallbackFunction::create ([this] (int result)
        {
            if (result != 0)
            {
                processor.presetManager.deleteCurrentUserPreset();
                refreshPresetBox();
            }
        }));
}

//==============================================================================
void FMSynthAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    juce::ColourGradient background (SynthLookAndFeel::panelTop(), 0.0f, 0.0f,
                                      SynthLookAndFeel::bg(), 0.0f, bounds.getBottom(), false);
    g.setGradientFill (background);
    g.fillRoundedRectangle (bounds, 10.0f);

    if (! headerArea.isEmpty())
    {
        g.setColour (juce::Colour (0xff0b0e14));
        g.fillRoundedRectangle (headerArea.toFloat(), 8.0f);
        g.setColour (SynthLookAndFeel::outline());
        g.drawRoundedRectangle (headerArea.toFloat().reduced (0.5f), 8.0f, 1.0f);

        // Header type follows the header height so free window resizing stays legible.
        const float headerH   = (float) headerArea.getHeight();
        const float titleSize = juce::jlimit (12.0f, 26.0f, headerH * 0.30f);
        const float barWidth  = juce::jlimit (2.5f, 5.0f, headerH * 0.055f);
        const float textInset = barWidth + juce::jmax (5.0f, barWidth * 1.8f);

        const auto titleRect = titleArea.withTrimmedLeft (juce::roundToInt (textInset));

        g.setColour (SynthLookAndFeel::accent());
        g.fillRoundedRectangle ((float) titleArea.getX(), (float) titleArea.getY() + 2.0f,
                                barWidth, (float) titleArea.getHeight() - 4.0f, barWidth * 0.5f);

        g.setColour (SynthLookAndFeel::text());
        g.setFont (juce::Font (juce::FontOptions (titleSize, juce::Font::bold)));
        g.drawText ("SMOOVE", titleRect, juce::Justification::centredLeft, false);

        g.setColour (SynthLookAndFeel::dimText());
        g.setFont (juce::Font (juce::FontOptions (juce::jlimit (7.5f, 11.5f, titleSize * 0.47f),
                                                    juce::Font::bold)));
        g.drawText ("FM / SUBTRACTIVE  •  3 OSC  •  16 VOICES  •  VST3",
                    titleRect.translated (0, juce::roundToInt (titleSize * 0.95f)),
                    juce::Justification::centredLeft, false);
    }
}

//==============================================================================
void FMSynthAudioProcessorEditor::resized()
{
    // Fluid layout: horizontal and vertical scales are independent, so the design
    // fills the window in both axes instead of being letterboxed or clipped.
    const float sx = (float) getWidth()  / (float) designW;
    const float sy = (float) getHeight() / (float) designH;

    // Group titles are painted by the look-and-feel, so keep their type and
    // title strip in step with the window; the smaller axis keeps text intact.
    lnf.setUiScale (juce::jmin (sx, sy));

    auto px = [sx] (int v) { return juce::roundToInt ((float) v * sx); };
    auto py = [sy] (int v) { return juce::roundToInt ((float) v * sy); };

    auto area = [sx, sy] (int x, int y, int w, int h)
    {
        const int x1 = juce::roundToInt ((float) x * sx);
        const int y1 = juce::roundToInt ((float) y * sy);
        const int x2 = juce::roundToInt ((float) (x + w) * sx);
        const int y2 = juce::roundToInt ((float) (y + h) * sy);

        return juce::Rectangle<int> (x1, y1, x2 - x1, y2 - y1);
    };

    auto content = [px, py] (juce::Rectangle<int> groupBounds)
    {
        return groupBounds.reduced (px (8), py (8)).withTrimmedTop (py (14));
    };

    //== Header ==============================================================
    headerArea = area (8, 8, 1224, 64);
    titleArea  = area (16, 12, 460, 32);

    presetBox.setBounds      (area (16, 38, 250, 26));
    prevPreset.setBounds     (area (272, 38, 30, 26));
    nextPreset.setBounds     (area (306, 38, 30, 26));
    savePreset.setBounds     (area (342, 38, 64, 26));
    deletePreset.setBounds   (area (412, 38, 52, 26));
    wavePreview.setBounds    (area (492, 14, 728, 46));

    //== Groups ==============================================================
    const juce::Rectangle<int> oscAreas[3] { area (8, 80, 240, 266),
                                             area (252, 80, 240, 266),
                                             area (496, 80, 240, 266) };

    for (int i = 0; i < 3; ++i)
        oscGroup[i].setBounds (oscAreas[i]);

    fmGroup.setBounds      (area (740, 80, 244, 266));
    filterGroup.setBounds  (area (988, 80, 244, 266));
    lfoGroup.setBounds     (area (8, 354, 384, 212));
    ampGroup.setBounds     (area (396, 354, 414, 212));
    modGroup.setBounds     (area (814, 354, 418, 212));
    chorusGroup.setBounds  (area (8, 574, 340, 130));
    delayGroup.setBounds   (area (352, 574, 468, 130));
    masterGroup.setBounds  (area (824, 574, 408, 130));

    //== Oscillators =========================================================
    for (int i = 0; i < 3; ++i)
    {
        auto inner = content (oscGroup[i].getBounds());

        oscWave[i]->setBounds (inner.removeFromTop (py (34)));
        inner.removeFromTop (py (8));

        const int knobW = inner.getWidth() / 3;
        oscRatio[i]->setBounds (inner.removeFromLeft (knobW).reduced (2, 0));
        oscFine[i]->setBounds  (inner.removeFromLeft (knobW).reduced (2, 0));
        oscLevel[i]->setBounds (inner.reduced (2, 0));
    }

    //== FM matrix (2 x 2) ===================================================
    {
        auto inner = content (fmGroup.getBounds());
        const int halfW = inner.getWidth() / 2;
        const int halfH = inner.getHeight() / 2;

        fmKnobs[0]->setBounds (inner.getX(), inner.getY(), halfW, halfH);
        fmKnobs[1]->setBounds (inner.getX() + halfW, inner.getY(), halfW, halfH);
        fmKnobs[2]->setBounds (inner.getX(), inner.getY() + halfH, halfW, halfH);
        fmKnobs[3]->setBounds (inner.getX() + halfW, inner.getY() + halfH, halfW, halfH);
    }

    //== Filter ==============================================================
    {
        auto inner = content (filterGroup.getBounds());

        filterType[0]->setBounds (inner.removeFromTop (py (36)));
        inner.removeFromTop (py (6));

        const int knobW = inner.getWidth() / 3;
        filterKnobs[0]->setBounds (inner.removeFromLeft (knobW).reduced (2, 0));
        filterKnobs[1]->setBounds (inner.removeFromLeft (knobW).reduced (2, 0));
        filterKnobs[2]->setBounds (inner.reduced (2, 0));
    }

    //== LFO =================================================================
    {
        auto inner = content (lfoGroup.getBounds());
        const int half = inner.getWidth() / 2;

        auto topRow = inner.removeFromTop (py (36));
        lfoChoices[0]->setBounds (topRow.getX(), topRow.getY(), half - 4, topRow.getHeight());
        lfoChoices[1]->setBounds (topRow.getX() + half + 4, topRow.getY(), half - 4, topRow.getHeight());

        inner.removeFromTop (py (4));
        auto toggleRow = inner.removeFromTop (py (24));
        lfoToggles[0]->setBounds (toggleRow.getX(), toggleRow.getY(), half - 4, toggleRow.getHeight());
        lfoToggles[1]->setBounds (toggleRow.getX() + half + 4, toggleRow.getY(), half - 4, toggleRow.getHeight());

        inner.removeFromTop (py (6));
        const int knobW = inner.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            lfoKnobs[i]->setBounds (inner.removeFromLeft (knobW).reduced (1, 0));
    }

    //== Envelopes ===========================================================
    {
        auto ampInner = content (ampGroup.getBounds());
        const int ampW = ampInner.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            ampKnobs[i]->setBounds (ampInner.removeFromLeft (ampW).reduced (2, 0));

        auto modInner = content (modGroup.getBounds());
        const int modW = modInner.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            modKnobs[i]->setBounds (modInner.removeFromLeft (modW).reduced (2, 0));
    }

    //== Chorus ==============================================================
    {
        auto inner = content (chorusGroup.getBounds());
        const int knobW = inner.getWidth() / 3;

        for (int i = 0; i < 3; ++i)
            chorusKnobs[i]->setBounds (inner.removeFromLeft (knobW).reduced (2, 0));
    }

    //== Delay ===============================================================
    {
        auto inner = content (delayGroup.getBounds());

        auto leftColumn = inner.removeFromLeft (px (112));
        delayToggles[0]->setBounds (leftColumn.removeFromTop (py (24)));
        leftColumn.removeFromTop (py (6));
        delayChoices[0]->setBounds (leftColumn.removeFromTop (py (42)));

        inner.removeFromLeft (px (8));
        const int knobW = inner.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            delayKnobs[i]->setBounds (inner.removeFromLeft (knobW).reduced (1, 0));
    }

    //== Master ==============================================================
    {
        auto inner = content (masterGroup.getBounds());

        peakMeter.setBounds (inner.removeFromRight (px (96)).reduced (4, 0));
        inner.removeFromRight (px (8));

        auto knobRow = inner.removeFromTop (inner.getHeight() - py (22));
        masterKnobs[0]->setBounds (knobRow.removeFromLeft (knobRow.getWidth() / 2).reduced (2, 0));
        masterKnobs[1]->setBounds (knobRow.reduced (2, 0));

        masterToggles[0]->setBounds (inner.removeFromTop (py (22)));
    }

    //== Wheels + keyboard ===================================================
    {
        auto wheelArea = area (8, 712, 120, 110);
        const int halfW = wheelArea.getWidth() / 2;

        auto labelRow = wheelArea.removeFromBottom (py (14));
        pitchLabel.setBounds (labelRow.removeFromLeft (halfW));
        modLabel.setBounds (labelRow);

        pitchWheel.setBounds (wheelArea.removeFromLeft (halfW).reduced (2, 0));
        modWheel.setBounds (wheelArea.reduced (2, 0));
    }

    keyboard.setBounds (area (132, 712, 1100, 110));
    keyboard.setKeyWidth (juce::jmax (8.0f, (float) keyboard.getWidth() / 42.0f));
}
