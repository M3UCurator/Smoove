#include "PluginEditor.h"

#include <cmath>

namespace
{
    constexpr int designW = 1240;
    constexpr int designH = 830;

    juce::PropertiesFile::Options sizeStoreOptions()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "Smoove";
        options.folderName      = "Smoove";
        options.filenameSuffix   = "settings";
        options.osxLibrarySubFolder = "Application Support";
        options.storageFormat    = juce::PropertiesFile::storeAsXML;
        return options;
    }
}

//==============================================================================
FMSynthAudioProcessorEditor::FMSynthAudioProcessorEditor (FMSynthAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);

    for (auto* card : { &browseCard, &oscCard, &fmCard, &lfoCard, &modEnvCard, &utilCard,
                         &ampEnvCard, &filterCard, &fxCard })
        addAndMakeVisible (*card);

    auto addKnob = [this] (const juce::String& id, const juce::String& text,
                           juce::OwnedArray<ParamKnob>& target, ModuleCard& card, bool compact = false)
    {
        auto* knob = new ParamKnob (processor.apvts, id, text, compact);
        target.add (knob);
        card.addAndMakeVisible (knob);
    };

    auto addChoice = [this] (const juce::String& id, const juce::String& text,
                             juce::OwnedArray<ParamChoice>& target, ModuleCard& card, bool compact = false)
    {
        auto* choice = new ParamChoice (processor.apvts, id, text, compact);
        target.add (choice);
        card.addAndMakeVisible (choice);
    };

    auto addToggle = [this] (const juce::String& id, const juce::String& text,
                             juce::OwnedArray<ParamToggle>& target, ModuleCard& card)
    {
        auto* toggle = new ParamToggle (processor.apvts, id, text);
        target.add (toggle);
        card.addAndMakeVisible (toggle);
    };

    //== Oscillators =========================================================
    for (int i = 0; i < 3; ++i)
    {
        const auto suffix = juce::String (i + 1);

        addChoice ("osc" + suffix + "_wave", "WAVE", oscWave, oscCard, true);
        addKnob   ("osc" + suffix + "_ratio", "RATIO", oscRatio, oscCard);
        addKnob   ("osc" + suffix + "_fine", "FINE", oscFine, oscCard);
        addKnob   ("osc" + suffix + "_level", "LEVEL", oscLevel, oscCard);
    }

    //== FM matrix ============================================================
    addKnob ("fm_2to1", "2 > 1", fmKnobs, fmCard);
    addKnob ("fm_3to2", "3 > 2", fmKnobs, fmCard);
    addKnob ("fm_3to1", "3 > 1", fmKnobs, fmCard);
    addKnob ("fm_env_depth", "MOD ENV", fmKnobs, fmCard);

    //== Filter ==============================================================
    addChoice ("filter_type", "TYPE", filterType, filterCard, true);
    addKnob   ("filter_cutoff", "CUTOFF", filterKnobs, filterCard);
    addKnob   ("filter_res", "RES", filterKnobs, filterCard);
    addKnob   ("filter_env_amt", "ENV AMT", filterKnobs, filterCard);

    //== LFO =================================================================
    addChoice ("lfo_wave", "WAVE", lfoChoices, lfoCard, true);
    addChoice ("lfo_div", "DIV", lfoChoices, lfoCard, true);
    addToggle ("lfo_sync", "SYNC", lfoToggles, lfoCard);
    addToggle ("lfo_retrig", "RETRIG", lfoToggles, lfoCard);
    addKnob   ("lfo_rate", "RATE", lfoKnobs, lfoCard);
    addKnob   ("lfo_filter_amt", "> CUTOFF", lfoKnobs, lfoCard);
    addKnob   ("lfo_pitch_amt", "> PITCH", lfoKnobs, lfoCard);
    addKnob   ("lfo_fm_amt", "> FM", lfoKnobs, lfoCard);

    //== Modulation matrix ==================================================
    addChoice ("mod_dest", "MOD ENV TO", modMatrixChoices, utilCard, true);
    addKnob   ("mod_dest_amt", "AMOUNT", modMatrixKnobs, utilCard);

    //== Envelopes ===========================================================
    addKnob ("amp_attack", "ATTACK", ampKnobs, ampEnvCard);
    addKnob ("amp_decay", "DECAY", ampKnobs, ampEnvCard);
    addKnob ("amp_sustain", "SUSTAIN", ampKnobs, ampEnvCard);
    addKnob ("amp_release", "RELEASE", ampKnobs, ampEnvCard);

    addKnob ("mod_attack", "ATTACK", modKnobs, modEnvCard);
    addKnob ("mod_decay", "DECAY", modKnobs, modEnvCard);
    addKnob ("mod_sustain", "SUSTAIN", modKnobs, modEnvCard);
    addKnob ("mod_release", "RELEASE", modKnobs, modEnvCard);

    //== FX ==================================================================
    addKnob   ("chorus_rate", "RATE", chorusKnobs, fxCard);
    addKnob   ("chorus_depth", "DEPTH", chorusKnobs, fxCard);
    addKnob   ("chorus_mix", "MIX", chorusKnobs, fxCard);

    addToggle ("delay_sync", "SYNC", delayToggles, fxCard);
    addChoice ("delay_div", "DIV", delayChoices, fxCard, true);
    addKnob   ("delay_time", "TIME", delayKnobs, fxCard);
    addKnob   ("delay_feedback", "FEEDBACK", delayKnobs, fxCard);
    addKnob   ("delay_damping", "DAMPING", delayKnobs, fxCard);
    addKnob   ("delay_mix", "MIX", delayKnobs, fxCard);

    addKnob   ("master_drive", "DRIVE", masterKnobs, fxCard);
    addKnob   ("master_gain", "GAIN", masterKnobs, fxCard);
    addToggle ("master_clip", "CLIP", masterToggles, fxCard);

    //== Performance macros ==================================================
    {
        auto addMacro = [this] (const juce::String& id, const juce::String& text)
        {
            auto* knob = new ParamKnob (processor.apvts, id, text, true);
            macroKnobs.add (knob);
            addAndMakeVisible (knob);
        };

        auto* choice = new ParamChoice (processor.apvts, "unison_voices", "UNISON", true);
        unisonChoice.add (choice);
        addAndMakeVisible (choice);

        addMacro ("unison_detune", "DETUNE");
        addMacro ("unison_spread", "SPREAD");
        addMacro ("glide_time", "GLIDE");
        addMacro ("vel_sens", "VELOCITY");
    }

    //== Graph cards =========================================================
    ampEnvCard.addAndMakeVisible (ampGraph);
    modEnvCard.addAndMakeVisible (modGraph);
    filterCard.addAndMakeVisible (filterGraph);
    lfoCard.addAndMakeVisible (lfoGraph);
    utilCard.addAndMakeVisible (routingGraph);

    //== Presets =============================================================
    presetBox.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (presetBox);

    presetBox.onChange = [this]
    {
        if (! updatingPresetBox)
            processor.presetManager.loadPreset (presetBox.getSelectedId() - 1);
    };

    for (auto* button : { &prevPreset, &nextPreset, &savePreset, &deletePreset })
        addAndMakeVisible (*button);

    presetBox.setTitle ("Preset");
    presetBox.setDescription ("Preset - choose from the list");

    presetList.setTitle ("Preset browser");
    prevPreset.setTitle ("Previous preset");
    nextPreset.setTitle ("Next preset");
    savePreset.setTitle ("Save preset");
    deletePreset.setTitle ("Delete preset");

    prevPreset.onClick = [this] { processor.presetManager.previousPreset(); refreshPresetBox(); };
    nextPreset.onClick = [this] { processor.presetManager.nextPreset(); refreshPresetBox(); };
    savePreset.onClick = [this] { showSavePresetDialog(); };
    deletePreset.onClick = [this] { showDeletePresetDialog(); };

    presetList.setRowHeight (22);
    presetList.setOutlineThickness (1);
    presetList.setColour (juce::ListBox::backgroundColourId, smoove::ui::Palette::panelBg);
    presetList.setColour (juce::ListBox::outlineColourId, smoove::ui::Palette::borderSubtle);
    browseCard.addAndMakeVisible (presetList);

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
        label->setColour (juce::Label::textColourId, smoove::ui::Palette::textMuted);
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

    setResizable (true, true);
    // Dense cards need room for both captions and value boxes.
    setResizeLimits (900, 620, designW * 2, designH * 2);

    sizeStore = std::make_unique<juce::PropertiesFile> (sizeStoreOptions());

    const int savedW = sizeStore->getIntValue ("editorWidth", designW);
    const int savedH = sizeStore->getIntValue ("editorHeight", designH);

    // A size saved on a large desktop must not open off-screen on a laptop.
    auto& desktop = juce::Desktop::getInstance();
    auto* display = desktop.getDisplays().getDisplayForPoint (
                        desktop.getMainMouseSource().getScreenPosition().roundToInt());

    if (display == nullptr)
        display = desktop.getDisplays().getPrimaryDisplay();

    int maxW = designW * 2;
    int maxH = designH * 2;

    if (display != nullptr)
    {
        maxW = juce::jmin (maxW, juce::jmax (900, display->userArea.getWidth()));
        maxH = juce::jmin (maxH, juce::jmax (620, display->userArea.getHeight()));
    }

    const int startW = juce::jlimit (900, maxW, savedW);
    const int startH = juce::jlimit (620, maxH, savedH);

    // Opening at the clamped size must not overwrite the larger preference.
    lastStoredWidth  = startW;
    lastStoredHeight = startH;

    setSize (startW, startH);
}

FMSynthAudioProcessorEditor::~FMSynthAudioProcessorEditor()
{
    stopTimer();

    if (sizeStore != nullptr)
    {
        const int storedW = sizeStore->getIntValue ("editorWidth", -1);
        const int storedH = sizeStore->getIntValue ("editorHeight", -1);

        if (getWidth() > 0 && getHeight() > 0
             && (getWidth() != storedW || getHeight() != storedH))
        {
            sizeStore->setValue ("editorWidth", getWidth());
            sizeStore->setValue ("editorHeight", getHeight());
        }

        sizeStore->saveIfNeeded();
    }

    setLookAndFeel (nullptr);
}

void FMSynthAudioProcessorEditor::rememberEditorSize()
{
    if (sizeStore == nullptr)
        return;

    const int w = getWidth();
    const int h = getHeight();

    if (w <= 0 || h <= 0 || (w == lastStoredWidth && h == lastStoredHeight))
        return;

    lastStoredWidth  = w;
    lastStoredHeight = h;

    sizeStore->setValue ("editorWidth", w);
    sizeStore->setValue ("editorHeight", h);

    // A drag resizes continuously; write once the size settles.
    startTimer (400);
}

void FMSynthAudioProcessorEditor::timerCallback()
{
    stopTimer();

    if (sizeStore != nullptr)
        sizeStore->saveIfNeeded();
}

//==============================================================================
int FMSynthAudioProcessorEditor::getNumRows()
{
    return processor.presetManager.getNumPresets();
}

void FMSynthAudioProcessorEditor::paintListBoxItem (int row, juce::Graphics& g,
                                                     int width, int height, bool selected)
{
    if (row < 0 || row >= getNumRows())
        return;

    if (selected)
        g.fillAll (smoove::ui::Palette::accentDim);
    else
        g.fillAll (row % 2 == 0 ? smoove::ui::Palette::panelBg
                               : smoove::ui::Palette::bgDeep);

    g.setColour (selected ? smoove::ui::Palette::accentTeal
                          : smoove::ui::Palette::textPrimary);
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    g.drawText (processor.presetManager.getPresetName (row), 10, 0, width - 16, height,
                juce::Justification::centredLeft, true);
}

void FMSynthAudioProcessorEditor::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (row < 0 || row >= getNumRows())
        return;

    processor.presetManager.loadPreset (row);
    refreshPresetBox();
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

    presetList.updateContent();
    presetList.selectRow (processor.presetManager.getCurrentPresetIndex());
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

    juce::ColourGradient background (smoove::ui::Palette::panelBg, 0.0f, 0.0f,
                                      smoove::ui::Palette::bgDeep, 0.0f, bounds.getBottom(), false);
    g.setGradientFill (background);
    g.fillRoundedRectangle (bounds, 8.0f);

    if (! headerArea.isEmpty())
    {
        g.setColour (smoove::ui::Palette::headerBg);
        g.fillRoundedRectangle (headerArea.toFloat(), 6.0f);
        g.setColour (smoove::ui::Palette::borderSubtle);
        g.drawRoundedRectangle (headerArea.toFloat().reduced (0.5f), 6.0f, 1.0f);

        // Header type follows the header height so free window resizing stays legible.
        const float headerH   = (float) headerArea.getHeight();
        const float titleSize = juce::jlimit (11.0f, 22.0f, headerH * 0.42f);
        const float barWidth  = juce::jlimit (2.5f, 4.0f, headerH * 0.08f);
        const float textInset = barWidth + 7.0f;

        const auto titleRect = titleArea.withTrimmedLeft (juce::roundToInt (textInset));

        g.setColour (smoove::ui::Palette::accentTeal);
        g.fillRoundedRectangle ((float) titleArea.getX() + 6.0f, (float) titleArea.getY() + 4.0f,
                                barWidth, (float) titleArea.getHeight() - 8.0f, barWidth * 0.5f);

        g.setColour (smoove::ui::Palette::textPrimary);
        g.setFont (juce::Font (juce::FontOptions (titleSize, juce::Font::bold)));
        g.drawText ("SMOOVE", titleRect, juce::Justification::centredLeft, false);

        g.setColour (smoove::ui::Palette::textMuted);
        g.setFont (juce::Font (juce::FontOptions (juce::jlimit (7.0f, 10.5f, titleSize * 0.44f),
                                                    juce::Font::bold)));
        g.drawText ("FM / SUBTRACTIVE  •  3 OSC  •  16 VOICES  •  VST3",
                    titleRect.translated (0, juce::roundToInt (titleSize * 0.85f)),
                    juce::Justification::centredLeft, false);
    }
}

//==============================================================================
void FMSynthAudioProcessorEditor::resized()
{
    const auto wb = smoove::ui::WorkstationBounds::compute (getLocalBounds());

    oscCard.setBounds (wb.oscStackArea);
    fmCard.setBounds (wb.fmMatrixArea);
    lfoCard.setBounds (wb.lfoArea);
    modEnvCard.setBounds (wb.modEnvArea);
    utilCard.setBounds (wb.utilityArea);

    browseCard.setBounds (wb.browserPanel);

    const auto rightCards = smoove::ui::splitVertical<3> (wb.rightColumn, 6);
    ampEnvCard.setBounds (rightCards[0]);
    filterCard.setBounds (rightCards[1]);
    fxCard.setBounds (rightCards[2]);

    //== Top bar =============================================================
    headerArea = wb.topBar;
    {
        auto top = wb.topBar;

        titleArea = top.removeFromLeft (juce::jmax (170, juce::roundToInt (top.getWidth() * 0.16f)));
        top.removeFromLeft (6);

        const int presetW = juce::jlimit (110, 220, juce::roundToInt (top.getWidth() * 0.18f));
        auto presetSlot = top.removeFromLeft (presetW);
        presetBox.setBounds (presetSlot.withSizeKeepingCentre (
            presetW, juce::jmin (presetSlot.getHeight(),
                                 smoove::ui::SmooveLookAndFeel::compactChoiceHeight)));
        top.removeFromLeft (4);
        prevPreset.setBounds (top.removeFromLeft (24));
        top.removeFromLeft (2);
        nextPreset.setBounds (top.removeFromLeft (24));
        top.removeFromLeft (2);
        savePreset.setBounds (top.removeFromLeft (42));
        top.removeFromLeft (2);
        deletePreset.setBounds (top.removeFromLeft (38));
        top.removeFromLeft (6);

        const int meterW = juce::jlimit (44, 70, juce::roundToInt (top.getWidth() * 0.1f));
        peakMeter.setBounds (top.removeFromRight (meterW));
        top.removeFromRight (6);

        wavePreview.setBounds (top.reduced (0, 2));
    }

    //== Browser =============================================================
    presetList.setBounds (browseCard.getContentBounds());

    //== Oscillators =========================================================
    {
        const auto rows = smoove::ui::splitVertical<3> (oscCard.getContentBounds(), 4);

        for (int i = 0; i < 3; ++i)
        {
            auto r = rows[(size_t) i];

            const int waveW = juce::jmax (78, juce::roundToInt (r.getWidth() * 0.26f));
            oscWave[i]->setBounds (r.removeFromLeft (waveW).reduced (0, 2));
            r.removeFromLeft (4);

            const int knobW = r.getWidth() / 3;
            oscRatio[i]->setBounds (r.removeFromLeft (knobW).reduced (1, 0));
            oscFine[i]->setBounds  (r.removeFromLeft (knobW).reduced (1, 0));
            oscLevel[i]->setBounds (r.reduced (1, 0));
        }
    }

    //== FM matrix ===========================================================
    {
        auto inner = fmCard.getContentBounds();
        const int halfW = inner.getWidth() / 2;
        const int halfH = inner.getHeight() / 2;

        fmKnobs[0]->setBounds (inner.getX(), inner.getY(), halfW, halfH);
        fmKnobs[1]->setBounds (inner.getX() + halfW, inner.getY(), halfW, halfH);
        fmKnobs[2]->setBounds (inner.getX(), inner.getY() + halfH, halfW, halfH);
        fmKnobs[3]->setBounds (inner.getX() + halfW, inner.getY() + halfH, halfW, halfH);
    }

    //== LFO =================================================================
    {
        auto inner = lfoCard.getContentBounds();
        const int half = inner.getWidth() / 2;

        auto topRow = inner.removeFromTop (juce::jlimit (30, 40, inner.getHeight() / 6));
        lfoChoices[0]->setBounds (topRow.getX(), topRow.getY(), half - 3, topRow.getHeight());
        lfoChoices[1]->setBounds (topRow.getX() + half + 3, topRow.getY(), half - 3, topRow.getHeight());

        inner.removeFromTop (4);
        auto toggleRow = inner.removeFromTop (juce::jlimit (24, 30, inner.getHeight() / 7));
        lfoToggles[0]->setBounds (toggleRow.getX(), toggleRow.getY(), half - 3, toggleRow.getHeight());
        lfoToggles[1]->setBounds (toggleRow.getX() + half + 3, toggleRow.getY(), half - 3, toggleRow.getHeight());

        inner.removeFromTop (6);
        auto knobRow = inner.removeFromTop (juce::jlimit (64, 120, juce::roundToInt (inner.getHeight() * 0.55f)));
        const int knobW = knobRow.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            lfoKnobs[i]->setBounds (knobRow.removeFromLeft (knobW).reduced (1, 0));

        lfoGraph.setBounds (inner.reduced (2, 4));
    }

    //== Mod envelope ========================================================
    {
        auto inner = modEnvCard.getContentBounds();
        auto knobRow = inner.removeFromTop (juce::jlimit (64, 140, juce::roundToInt (inner.getHeight() * 0.45f)));
        const int knobW = knobRow.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            modKnobs[i]->setBounds (knobRow.removeFromLeft (knobW).reduced (1, 0));

        modGraph.setBounds (inner.reduced (2, 4));
    }

    //== Routing & matrix ====================================================
    {
        auto inner = utilCard.getContentBounds();
        auto row = inner.removeFromTop (juce::jlimit (52, 72,
                                                      juce::roundToInt (inner.getHeight() * 0.38f)));

        modMatrixChoices[0]->setBounds (row.removeFromLeft (
            juce::jmax (92, juce::roundToInt (row.getWidth() * 0.58f))));
        row.removeFromLeft (4);
        modMatrixKnobs[0]->setBounds (row.reduced (1, 0));

        routingGraph.setBounds (inner.reduced (2, 4));
    }

    //== Amp envelope ========================================================
    {
        auto inner = ampEnvCard.getContentBounds();
        auto knobRow = inner.removeFromTop (juce::jlimit (64, 150, juce::roundToInt (inner.getHeight() * 0.42f)));
        const int knobW = knobRow.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            ampKnobs[i]->setBounds (knobRow.removeFromLeft (knobW).reduced (1, 0));

        ampGraph.setBounds (inner.reduced (2, 4));
    }

    //== Filter ==============================================================
    {
        auto inner = filterCard.getContentBounds();

        filterType[0]->setBounds (inner.removeFromTop (juce::jlimit (22, 40, inner.getHeight() / 7)));
        inner.removeFromTop (4);

        auto knobRow = inner.removeFromTop (juce::jlimit (52, 110, juce::roundToInt (inner.getHeight() * 0.45f)));
        const int knobW = knobRow.getWidth() / 3;

        for (int i = 0; i < 3; ++i)
            filterKnobs[i]->setBounds (knobRow.removeFromLeft (knobW).reduced (1, 0));

        filterGraph.setBounds (inner.reduced (2, 4));
    }

    //== FX ==================================================================
    {
        auto inner = fxCard.getContentBounds();

        // Three stacked rows in a short card leave ~17 px rotaries, so below
        // ~150 px use two columns: chorus + master left, delay full height right.
        if (inner.getHeight() < 150 && inner.getWidth() >= 236)
        {
            const int leftW = juce::jlimit (96, juce::jmax (96, inner.getWidth() - 100),
                                            juce::roundToInt (inner.getWidth() * 0.4f));

            auto left = inner.removeFromLeft (leftW);
            inner.removeFromLeft (4);

            auto leftRows = smoove::ui::splitVertical<2> (left, 4);

            {   // chorus
                auto r = leftRows[0];
                const int knobW = r.getWidth() / 3;

                for (int i = 0; i < 3; ++i)
                    chorusKnobs[i]->setBounds (r.removeFromLeft (knobW).reduced (1, 0));
            }

            {   // master
                auto r = leftRows[1];

                auto toggleArea = r.removeFromRight (juce::jmax (38, juce::roundToInt (r.getWidth() * 0.3f)));
                masterToggles[0]->setBounds (toggleArea.reduced (0, 2));

                r.removeFromRight (4);
                masterKnobs[0]->setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (1, 0));
                masterKnobs[1]->setBounds (r.reduced (1, 0));
            }

            {   // delay: switches left, then 4 across or 2x2 depending on room
                auto r = inner;

                auto switches = r.removeFromLeft (juce::jmax (54, juce::roundToInt (r.getWidth() * 0.3f)));
                delayToggles[0]->setBounds (switches.removeFromTop (switches.getHeight() / 2).reduced (0, 1));
                delayChoices[0]->setBounds (switches.reduced (0, 1));

                r.removeFromLeft (4);

                // A 23 px knob cannot hold a value box without clipping it,
                // so use two rows when four across would be too narrow.
                if (r.getWidth() / 4 < 34)
                {
                    auto delayRows = smoove::ui::splitVertical<2> (r, 4);

                    for (int row = 0; row < 2; ++row)
                    {
                        auto slots = smoove::ui::splitHorizontal<2> (delayRows[row], 4);

                        for (int col = 0; col < 2; ++col)
                            delayKnobs[row * 2 + col]->setBounds (slots[(size_t) col].reduced (1, 0));
                    }
                }
                else
                {
                    const int knobW = r.getWidth() / 4;

                    for (int i = 0; i < 4; ++i)
                        delayKnobs[i]->setBounds (r.removeFromLeft (knobW).reduced (1, 0));
                }
            }
        }
        else
        {
            const auto rows = smoove::ui::splitVertical<3> (inner, 4);

            {   // chorus
                auto r = rows[0];
                const int knobW = r.getWidth() / 3;

                for (int i = 0; i < 3; ++i)
                    chorusKnobs[i]->setBounds (r.removeFromLeft (knobW).reduced (1, 0));
            }

            {   // delay
                auto r = rows[1];

                auto switches = r.removeFromLeft (juce::jmax (62, juce::roundToInt (r.getWidth() * 0.28f)));
                delayToggles[0]->setBounds (switches.removeFromTop (switches.getHeight() / 2).reduced (0, 1));
                delayChoices[0]->setBounds (switches.reduced (0, 1));

                r.removeFromLeft (4);
                const int knobW = r.getWidth() / 4;

                for (int i = 0; i < 4; ++i)
                    delayKnobs[i]->setBounds (r.removeFromLeft (knobW).reduced (1, 0));
            }

            {   // master
                auto r = rows[2];

                auto toggleArea = r.removeFromRight (juce::jmax (56, juce::roundToInt (r.getWidth() * 0.3f)));
                masterToggles[0]->setBounds (toggleArea.reduced (0, 2));

                r.removeFromRight (4);
                masterKnobs[0]->setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (1, 0));
                masterKnobs[1]->setBounds (r.reduced (1, 0));
            }
        }
    }

    //== Macro strip =========================================================
    {
        auto strip = wb.macroStrip;

        pitchLabel.setBounds (strip.getX(), strip.getY(), 36, 10);
        modLabel.setBounds (strip.getX() + 40, strip.getY(), 36, 10);

        pitchWheel.setBounds (strip.getX(), strip.getY() + 10, 36, strip.getHeight() - 10);
        modWheel.setBounds (strip.getX() + 40, strip.getY() + 10, 36, strip.getHeight() - 10);

        auto macros = strip.withTrimmedLeft (86).reduced (4, 2);
        const int slots = 5;
        const int slotW = juce::jmax (24, macros.getWidth() / slots);

        unisonChoice[0]->setBounds (macros.removeFromLeft (slotW).reduced (2, 0));

        for (int i = 0; i < 4; ++i)
            macroKnobs[i]->setBounds (macros.removeFromLeft (slotW).reduced (2, 0));
    }

    //== Keyboard ============================================================
    keyboard.setBounds (wb.keyboardBar);
    keyboard.setKeyWidth (juce::jmax (10.0f, (float) keyboard.getWidth() / 42.0f));

    rememberEditorSize();
}
