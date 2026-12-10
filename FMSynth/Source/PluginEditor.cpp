#include "PluginEditor.h"

#include "SmooveModMatrix.h"

#include <algorithm>
#include <cmath>

namespace
{
    int indexIn (const std::vector<int>& values, int value)
    {
        const auto it = std::find (values.begin(), values.end(), value);
        return it == values.end() ? -1 : (int) std::distance (values.begin(), it);
    }

    constexpr int designW = 1280;
    constexpr int designH = 720;

    int scaleIdForPercent (int percent)
    {
        switch (percent)
        {
            case 90: return 2;
            case 75: return 3;
            case 50: return 4;
            default: return 1;
        }
    }

    int percentForScaleId (int id)
    {
        switch (id)
        {
            case 2: return 90;
            case 3: return 75;
            case 4: return 50;
            default: return 100;
        }
    }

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

    /** Popup content for the MOD MATRIX "+" button. */
    class AddModRowPanel : public juce::Component
    {
    public:
        AddModRowPanel (juce::LookAndFeel* look,
                        std::function<void (int, int, float)> addCallback)
            : onAdd (std::move (addCallback))
        {
            setLookAndFeel (look);

            title.setText ("ADD MODULATION", juce::dontSendNotification);
            title.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
            title.setColour (juce::Label::textColourId, smoove::ui::Palette::accentTeal);
            addAndMakeVisible (title);

            for (auto* label : { &destLabel, &srcLabel, &depthLabel })
            {
                label->setFont (juce::Font (juce::FontOptions (9.0f, juce::Font::bold)));
                label->setColour (juce::Label::textColourId, smoove::ui::Palette::textSecondary);
                label->setJustificationType (juce::Justification::centredLeft);
                addAndMakeVisible (*label);
            }

            destLabel.setText ("DEST", juce::dontSendNotification);
            srcLabel.setText ("SOURCE", juce::dontSendNotification);
            depthLabel.setText ("DEPTH", juce::dontSendNotification);

            const auto& dests = smoove::dsp::modDestinationNames();

            for (int i = 1; i < dests.size(); ++i)
                destBox.addItem (dests[i], i);

            destBox.setSelectedId (1, juce::dontSendNotification);
            addAndMakeVisible (destBox);

            srcBox.addItemList (smoove::dsp::modSourceNames(), 1);
            srcBox.setSelectedId (1, juce::dontSendNotification);
            addAndMakeVisible (srcBox);

            depth.setSliderStyle (juce::Slider::LinearHorizontal);
            depth.setRange (-100.0, 100.0, 1.0);
            depth.setValue (50.0, juce::dontSendNotification);
            depth.setTextBoxStyle (juce::Slider::TextBoxRight, false, 54, 18);
            depth.textFromValueFunction = [] (double v)
            {
                const int pct = juce::roundToInt (v);
                return (pct > 0 ? "+" : "") + juce::String (pct) + "%";
            };
            addAndMakeVisible (depth);

            addBtn.onClick = [this]
            {
                if (onAdd != nullptr)
                    onAdd (destBox.getSelectedId(), srcBox.getSelectedId() - 1,
                           (float) (depth.getValue() / 100.0));

                dismiss();
            };

            cancelBtn.onClick = [this] { dismiss(); };
            addAndMakeVisible (addBtn);
            addAndMakeVisible (cancelBtn);

            setSize (266, 178);
        }

        ~AddModRowPanel() override { setLookAndFeel (nullptr); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (smoove::ui::Palette::cardBg);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);

            title.setBounds (r.removeFromTop (16));
            r.removeFromTop (8);

            auto row = [&r] (juce::Label& label, juce::Component& control)
            {
                auto line = r.removeFromTop (26);
                label.setBounds (line.removeFromLeft (56));
                control.setBounds (line.reduced (0, 2));
                r.removeFromTop (6);
            };

            row (destLabel, destBox);
            row (srcLabel, srcBox);
            row (depthLabel, depth);

            r.removeFromTop (8);
            auto buttons = r.removeFromTop (24);
            addBtn.setBounds (buttons.removeFromRight (76));
            buttons.removeFromRight (8);
            cancelBtn.setBounds (buttons.removeFromRight (76));
        }

    private:
        void dismiss()
        {
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
        }

        std::function<void (int, int, float)> onAdd;

        juce::Label title, destLabel, srcLabel, depthLabel;
        juce::ComboBox destBox, srcBox;
        juce::Slider depth;
        juce::TextButton addBtn { "Add" }, cancelBtn { "Cancel" };
    };
}

//==============================================================================
FMSynthAudioProcessorEditor::FMSynthAudioProcessorEditor (FMSynthAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);
    processor.presetChangeBroadcaster.addChangeListener (this);
    addAndMakeVisible (content);

    for (auto* card : { &browseCard, &oscCard, &fmCard, &lfoCard, &modEnvCard, &utilCard,
                         &ampEnvCard, &filterCard, &modCard, &fxBanner,
                         &chorusCard, &delayCard, &driveCard, &eqCard, &masterCard })
        content.addAndMakeVisible (*card);

    auto addKnob = [this] (const juce::String& id, const juce::String& text,
                           juce::OwnedArray<ParamKnob>& target, ModuleCard& card,
                           bool compact = false, bool tealCaption = false)
    {
        auto* knob = new ParamKnob (processor.apvts, id, text, compact, tealCaption);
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

        addKnob   ("osc" + suffix + "_ratio", "RATIO", oscRatio, oscCard, false, true);
        addKnob   ("osc" + suffix + "_fine", "FINE", oscFine, oscCard, false, true);
        addKnob   ("osc" + suffix + "_level", "LEVEL", oscLevel, oscCard, false, true);
        addKnob   ("osc" + suffix + "_sub", "SUB", oscSub, oscCard);
        addKnob   ("osc" + suffix + "_noise", "NOISE", oscNoise, oscCard);
    }

    addToggle ("osc_sync", "SYNC", oscToggles, oscCard);
    addKnob   ("pulse_width", "PULSE WIDTH", oscGlobalKnobs, oscCard);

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
    addKnob   ("filter_key_track", "TRK", filterKnobs, filterCard);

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
    modCard.addAndMakeVisible (modMatrix);

    addModButton.setTitle ("Add modulation");
    addModButton.setDescription ("Add modulation - assign a destination to the next free row");
    addModButton.setTooltip ("Add modulation");
    addModButton.onClick = [this]
    {
        juce::Component::SafePointer<FMSynthAudioProcessorEditor> safe (this);

        auto panel = std::make_unique<AddModRowPanel> (
            &lnf,
            [safe] (int dest, int src, float depth)
            {
                if (safe != nullptr)
                    safe->addModulationRow (dest, src, depth);
            });

        juce::CallOutBox::launchAsynchronously (
            std::move (panel),
            getLocalArea (&addModButton, addModButton.getLocalBounds()),
            this);
    };
    modCard.addAndMakeVisible (addModButton);

    modRowWatcher.callback = [this] { updateAddModButtonState(); };
    modRowWatcher.startTimerHz (4);
    updateAddModButtonState();

    //== Envelopes ===========================================================
    addKnob ("amp_attack", "ATTACK", ampKnobs, ampEnvCard);
    addKnob ("amp_decay", "DECAY", ampKnobs, ampEnvCard);
    addKnob ("amp_sustain", "SUSTAIN", ampKnobs, ampEnvCard);
    addKnob ("amp_release", "RELEASE", ampKnobs, ampEnvCard);

    addKnob ("mod_attack", "ATTACK", modKnobs, modEnvCard);
    addKnob ("mod_decay", "DECAY", modKnobs, modEnvCard);
    addKnob ("mod_sustain", "SUSTAIN", modKnobs, modEnvCard);
    addKnob ("mod_release", "RELEASE", modKnobs, modEnvCard);

    //== FX page =============================================================
    addChoice ("chorusVoices",   "VOICES",  chorusChoices, chorusCard, true);
    addKnob   ("chorusRate",     "RATE",    chorusKnobs, chorusCard);
    addKnob   ("chorusDepth",    "DEPTH",   chorusKnobs, chorusCard);
    addKnob   ("chorusMix",      "MIX",     chorusKnobs, chorusCard);
    addKnob   ("chorusSpread",   "SPREAD",  chorusKnobs, chorusCard);
    addKnob   ("chorusFeedback", "FDBK",    chorusKnobs, chorusCard);
    addKnob   ("chorusLowCut",   "LOW CUT", chorusKnobs, chorusCard);

    addToggle ("delaySync",      "SYNC",     delayToggles, delayCard);
    addToggle ("delayPingPong",  "PINGPONG", delayToggles, delayCard);
    addToggle ("delayBypass",    "BYPASS",   delayToggles, delayCard);
    addChoice ("delayDiv",       "DIV",      delayChoices, delayCard, true);
    addKnob   ("delayTime",      "TIME",     delayKnobs, delayCard);
    addKnob   ("delayFeedback",  "FDBK",     delayKnobs, delayCard);
    addKnob   ("delayDamping",   "DAMP",     delayKnobs, delayCard);
    addKnob   ("delayWidth",     "WIDTH",    delayKnobs, delayCard);
    addKnob   ("delayMix",       "MIX",      delayKnobs, delayCard);

    addChoice ("satType",        "TYPE",     satChoices, driveCard, true);
    addChoice ("satPostFilter",  "POST",     satChoices, driveCard, true);
    addKnob   ("satDrive",       "DRIVE",    satKnobs, driveCard);
    addKnob   ("satTone",        "TONE",     satKnobs, driveCard);
    addKnob   ("satMix",         "MIX",      satKnobs, driveCard);
    addKnob   ("satBias",        "BIAS",     satKnobs, driveCard);

    addToggle ("masterClip",     "CLIP",     masterToggles, masterCard);
    addKnob   ("masterGain",     "GAIN",     masterKnobs, masterCard);
    addKnob   ("masterCeiling",  "CEILING",  masterKnobs, masterCard);
    addKnob   ("masterRelease",  "RELEASE",  masterKnobs, masterCard);
    addKnob   ("masterMix",      "MIX",      masterKnobs, masterCard);
    addKnob   ("master_tone",    "TONE",     masterKnobs, masterCard);
    addKnob   ("master_width",   "WIDTH",    masterKnobs, masterCard);

    addToggle ("eqBypass",       "BYPASS",   eqToggles, eqCard);
    addKnob   ("eqLowFreq",      "LOW F",    eqKnobs, eqCard);
    addKnob   ("eqLowGain",      "LOW G",    eqKnobs, eqCard);
    addKnob   ("eqMidFreq",      "MID F",    eqKnobs, eqCard);
    addKnob   ("eqMidGain",      "MID G",    eqKnobs, eqCard);
    addKnob   ("eqMidQ",         "MID Q",    eqKnobs, eqCard);
    addKnob   ("eqHighFreq",     "HIGH F",   eqKnobs, eqCard);
    addKnob   ("eqHighGain",     "HIGH G",   eqKnobs, eqCard);
    addKnob   ("eqMix",          "MIX",      eqKnobs, eqCard);

    eqCard.addAndMakeVisible (eqCurve);


    //== Performance macros ==================================================
    {
        auto addMacro = [this] (const juce::String& id, const juce::String& text)
        {
            // Compact macro slot, but with its real text-box read-out.
            auto* knob = new ParamKnob (processor.apvts, id, text, true, false, true);
            macroKnobs.add (knob);
            content.addAndMakeVisible (knob);
        };

        auto* choice = new ParamChoice (processor.apvts, "unison_voices", "UNISON", true);
        unisonChoice.add (choice);
        content.addAndMakeVisible (choice);

        addMacro ("unison_detune", "DETUNE");
        addMacro ("unison_spread", "SPREAD");
        addMacro ("glide_time", "GLIDE");
        addMacro ("vel_sens", "VELOCITY");
        addMacro ("a4_tuning", "A4");
    }

    //== Graph cards =========================================================
    ampEnvCard.addAndMakeVisible (ampGraph);
    modEnvCard.addAndMakeVisible (modGraph);
    filterCard.addAndMakeVisible (filterGraph);
    lfoCard.addAndMakeVisible (lfoGraph);
    utilCard.addAndMakeVisible (routingGraph);

    //== Presets =============================================================
    presetBox.setJustificationType (juce::Justification::centredLeft);
    content.addAndMakeVisible (presetBox);

    presetBox.onChange = [this]
    {
        if (updatingPresetBox)
            return;

        const auto order = processor.presetManager.getDisplayOrder();
        const int position = presetBox.getSelectedId() - 1;

        if (juce::isPositiveAndBelow (position, order.size()))
            processor.setCurrentProgram (order[position]);
    };

    for (auto* button : { &prevPreset, &nextPreset, &savePreset, &deletePreset, &groupPreset,
                          &initPreset, &randomPreset, &similarPreset })
        content.addAndMakeVisible (*button);

    groupPreset.setClickingTogglesState (true);
    groupPreset.setTitle ("Group presets by category");
    groupPreset.setDescription ("Group presets by their standard category prefix");
    groupPreset.onClick = [this]
    {
        processor.presetManager.setGroupByCategory (groupPreset.getToggleState());

        if (sizeStore != nullptr)
        {
            sizeStore->setValue ("groupPresetsByCategory", groupPreset.getToggleState());
            sizeStore->saveIfNeeded();
        }

        refreshPresetBox();
    };

    presetBox.setTitle ("Preset");
    presetBox.setDescription ("Preset - choose from the list");

    presetList.setTitle ("Preset browser");
    prevPreset.setTitle ("Previous preset");
    nextPreset.setTitle ("Next preset");
    savePreset.setTitle ("Save preset");
    deletePreset.setTitle ("Delete preset");
    initPreset.setTitle ("Initialize patch");
    randomPreset.setTitle ("Randomize patch");
    similarPreset.setTitle ("Find similar patches");

    auto stepPreset = [this] (int delta)
    {
        const auto order = processor.presetManager.getDisplayOrder();

        if (order.isEmpty())
            return;

        int position = order.indexOf (processor.presetManager.getCurrentPresetIndex());
        position = (juce::jmax (0, position) + delta + order.size()) % order.size();
        processor.setCurrentProgram (order[position]);
        refreshPresetBox();
    };

    prevPreset.onClick = [stepPreset] { stepPreset (-1); };
    nextPreset.onClick = [stepPreset] { stepPreset (1); };
    savePreset.onClick = [this] { showSavePresetDialog(); };
    deletePreset.onClick = [this] { showDeletePresetDialog(); };
    initPreset.onClick = [this]
    {
        processor.presetManager.initialize();
        processor.notifyPresetChanged();
        refreshPresetBox();
    };
    randomPreset.onClick = [this]
    {
        processor.presetManager.randomize();
        processor.notifyPresetChanged();
        refreshPresetBox();
    };
    similarPreset.onClick = [this]
    {
        const auto neighbours = processor.presetManager.findSimilarPatches (6);

        if (neighbours.isEmpty())
            return;

        juce::PopupMenu menu;

        for (int idx : neighbours)
            menu.addItem (processor.presetManager.getPresetName (idx), [this, idx]
            {
                processor.setCurrentProgram (idx);
                refreshPresetBox();
            });

        menu.showMenuAsync (juce::PopupMenu::Options());
    };

    presetSearch.setTextToShowWhenEmpty ("Search presets...", smoove::ui::Palette::textMuted);
    presetSearch.setFont (juce::Font (juce::FontOptions (11.0f)));
    presetSearch.setIndents (8, 0);
    presetSearch.setTitle ("Search presets");
    presetSearch.setColour (juce::TextEditor::backgroundColourId, smoove::ui::Palette::controlBg);
    presetSearch.setColour (juce::TextEditor::textColourId, smoove::ui::Palette::textPrimary);
    presetSearch.setColour (juce::TextEditor::outlineColourId, smoove::ui::Palette::borderSubtle);
    presetSearch.setColour (juce::TextEditor::focusedOutlineColourId, smoove::ui::Palette::accentTeal);
    presetSearch.setColour (juce::TextEditor::highlightColourId, smoove::ui::Palette::accentTealDim);
    presetSearch.onTextChange = [this]
    {
        refreshPresetFilter();
        presetList.updateContent();
        presetList.deselectAllRows();
    };
    browseCard.addAndMakeVisible (presetSearch);

    presetList.setRowHeight (22);
    presetList.setOutlineThickness (1);
    presetList.setColour (juce::ListBox::backgroundColourId, smoove::ui::Palette::panelBg);
    presetList.setColour (juce::ListBox::outlineColourId, smoove::ui::Palette::borderSubtle);
    browseCard.addAndMakeVisible (presetList);

    //== Display / wheels / keyboard =========================================
    content.addAndMakeVisible (wavePreview);
    content.addAndMakeVisible (peakMeter);
    content.addAndMakeVisible (tempoReadout);

    content.addAndMakeVisible (pitchWheel);
    pitchWheel.onValueChange = [this] { processor.setPitchWheelFromUi ((int) pitchWheel.getValue()); };

    modWheel.setSliderStyle (juce::Slider::LinearVertical);
    modWheel.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    modWheel.setRange (0.0, 127.0, 1.0);
    modWheel.setValue (0.0, juce::dontSendNotification);
    modWheel.onValueChange = [this] { processor.setModWheelFromUi ((int) modWheel.getValue()); };
    content.addAndMakeVisible (modWheel);

    for (auto* label : { &pitchLabel, &modLabel })
    {
        label->setJustificationType (juce::Justification::centred);
        label->setFont (juce::Font (juce::FontOptions (9.0f, juce::Font::bold)));
        label->setColour (juce::Label::textColourId, smoove::ui::Palette::textMuted);
        label->setInterceptsMouseClicks (false, false);
        content.addAndMakeVisible (*label);
    }

    pitchLabel.setText ("PITCH", juce::dontSendNotification);
    modLabel.setText ("MOD", juce::dontSendNotification);

    keyboard.setAvailableRange (24, 96);
    keyboard.setLowestVisibleKey (36);
    keyboard.setKeyPressBaseOctave (4);
    keyboard.setScrollButtonsVisible (false);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId,
                        smoove::ui::Palette::accentTeal.withAlpha (0.55f));
    content.addAndMakeVisible (keyboard);

    //== Page switcher / UI scale ============================================
    uiScaleBox.addItem ("100%", 1);
    uiScaleBox.addItem ("90%", 2);
    uiScaleBox.addItem ("75%", 3);
    uiScaleBox.addItem ("50%", 4);
    uiScaleBox.setJustificationType (juce::Justification::centred);
    uiScaleBox.setTitle ("UI scale");
    uiScaleBox.setDescription ("UI scale - 100%, 90%, 75% or 50%");
    uiScaleBox.onChange = [this] { applyUiScale (percentForScaleId (uiScaleBox.getSelectedId())); };
    content.addAndMakeVisible (uiScaleBox);

    for (auto* tab : { &synthTab, &fxTab })
    {
        tab->setClickingTogglesState (true);
        tab->setRadioGroupId (7001);
        content.addAndMakeVisible (*tab);
    }

    synthTab.setTitle ("Synth page");
    fxTab.setTitle ("FX page");
    synthTab.setToggleState (true, juce::dontSendNotification);
    synthTab.onClick = [this] { setPage (true); };
    fxTab.onClick = [this] { setPage (false); };

    //== Restore size and scale =============================================
    setResizable (true, true);

    sizeStore = std::make_unique<juce::PropertiesFile> (sizeStoreOptions());

    const int savedScale = sizeStore->getIntValue ("uiScale", 100);
    uiScalePercent = (savedScale == 50 || savedScale == 75 || savedScale == 90) ? savedScale : 100;
    uiScaleBox.setSelectedId (scaleIdForPercent (uiScalePercent), juce::dontSendNotification);

    const bool savedGroup = sizeStore->getBoolValue ("groupPresetsByCategory", false);
    groupPreset.setToggleState (savedGroup, juce::dontSendNotification);
    processor.presetManager.setGroupByCategory (savedGroup);
    refreshPresetBox();

    const float scale = (float) uiScalePercent / 100.0f;
    const int minW = juce::roundToInt (900 * scale);
    const int minH = juce::roundToInt (620 * scale);

    // Dense cards need room for both captions and value boxes.
    setResizeLimits (minW, minH,
                     juce::roundToInt (designW * 2 * scale),
                     juce::roundToInt (designH * 2 * scale));

    const int savedW = sizeStore->getIntValue ("editorWidth", designW);
    const int savedH = sizeStore->getIntValue ("editorHeight", designH);

    // A size saved on a large desktop must not open off-screen on a laptop.
    auto& desktop = juce::Desktop::getInstance();
    auto* display = desktop.getDisplays().getDisplayForPoint (
                        desktop.getMainMouseSource().getScreenPosition().roundToInt());

    if (display == nullptr)
        display = desktop.getDisplays().getPrimaryDisplay();

    int maxW = juce::roundToInt (designW * 2 * scale);
    int maxH = juce::roundToInt (designH * 2 * scale);

    if (display != nullptr)
    {
        maxW = juce::jmin (maxW, juce::jmax (minW, display->userArea.getWidth()));
        maxH = juce::jmin (maxH, juce::jmax (minH, display->userArea.getHeight()));
    }

    const int startW = juce::jlimit (minW, maxW, savedW);
    const int startH = juce::jlimit (minH, maxH, savedH);

    // Opening at the clamped size must not overwrite the larger preference.
    lastStoredWidth  = startW;
    lastStoredHeight = startH;

    setSize (startW, startH);
    setPage (true);
}

FMSynthAudioProcessorEditor::~FMSynthAudioProcessorEditor()
{
    processor.presetChangeBroadcaster.removeChangeListener (this);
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

void FMSynthAudioProcessorEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshPresetBox();
    updateAddModButtonState();
}

void FMSynthAudioProcessorEditor::setPage (bool synthPage)
{
    for (auto* card : { &oscCard, &fmCard, &lfoCard, &modEnvCard, &utilCard,
                         &ampEnvCard, &filterCard, &modCard })
        card->setVisible (synthPage);

    for (auto* card : { &fxBanner, &chorusCard, &delayCard, &driveCard, &eqCard, &masterCard })
        card->setVisible (! synthPage);

    synthTab.setToggleState (synthPage, juce::dontSendNotification);
    fxTab.setToggleState (! synthPage, juce::dontSendNotification);

    resized();
}

void FMSynthAudioProcessorEditor::applyUiScale (int percent)
{
    percent = (percent == 50 || percent == 75 || percent == 90) ? percent : 100;

    if (percent == uiScalePercent && content.getWidth() > 0)
    {
        uiScaleBox.setSelectedId (scaleIdForPercent (percent), juce::dontSendNotification);
        return;
    }

    const float oldScale = juce::jmax (0.01f, (float) uiScalePercent / 100.0f);
    const int baseW = juce::jmax (1, juce::roundToInt ((float) getWidth() / oldScale));
    const int baseH = juce::jmax (1, juce::roundToInt ((float) getHeight() / oldScale));

    uiScalePercent = percent;

    const float scale = (float) percent / 100.0f;

    setResizeLimits (juce::roundToInt (900 * scale), juce::roundToInt (620 * scale),
                     juce::roundToInt (designW * 2 * scale),
                     juce::roundToInt (designH * 2 * scale));

    setSize (juce::roundToInt (baseW * scale), juce::roundToInt (baseH * scale));

    uiScaleBox.setSelectedId (scaleIdForPercent (percent), juce::dontSendNotification);

    if (sizeStore != nullptr)
    {
        sizeStore->setValue ("uiScale", percent);
        startTimer (400);
    }

    resized();
}

//==============================================================================
int FMSynthAudioProcessorEditor::getNumRows()
{
    return (int) filteredPresetIndices.size();
}

int FMSynthAudioProcessorEditor::presetIndexForRow (int row) const
{
    return juce::isPositiveAndBelow (row, (int) filteredPresetIndices.size())
             ? filteredPresetIndices[(size_t) row]
             : processor.presetManager.getCurrentPresetIndex();
}

void FMSynthAudioProcessorEditor::refreshPresetFilter()
{
    filteredPresetIndices.clear();

    const auto needle = presetSearch.getText().trim();

    for (int index : processor.presetManager.getDisplayOrder())
    {
        const auto name = processor.presetManager.getPresetName (index);

        if (needle.isEmpty() || name.containsIgnoreCase (needle))
            filteredPresetIndices.push_back (index);
    }
}

void FMSynthAudioProcessorEditor::addModulationRow (int destIndex, int srcIndex, float depth01)
{
    const auto& dests = smoove::dsp::modDestinationNames();
    const auto& sources = smoove::dsp::modSourceNames();

    if (! juce::isPositiveAndBelow (destIndex, dests.size())
         || ! juce::isPositiveAndBelow (srcIndex, sources.size()))
        return;

    for (int i = 1; i <= 4; ++i)
    {
        const auto suffix = juce::String (i);

        auto* dest = dynamic_cast<juce::AudioParameterChoice*> (
            processor.apvts.getParameter ("modDest" + suffix));

        if (dest == nullptr || dest->getIndex() != 0)
            continue;

        dest->setValueNotifyingHost (dest->convertTo0to1 ((float) destIndex));

        if (auto* src = processor.apvts.getParameter ("modSrc" + suffix))
            src->setValueNotifyingHost (src->convertTo0to1 ((float) srcIndex));

        if (auto* depth = processor.apvts.getParameter ("modDepth" + suffix))
            depth->setValueNotifyingHost (depth->convertTo0to1 (juce::jlimit (-1.0f, 1.0f, depth01)));

        updateAddModButtonState();
        return;
    }
}

void FMSynthAudioProcessorEditor::updateAddModButtonState()
{
    bool hasFreeRow = false;

    for (int i = 1; i <= 4 && ! hasFreeRow; ++i)
    {
        auto* dest = dynamic_cast<juce::AudioParameterChoice*> (
            processor.apvts.getParameter ("modDest" + juce::String (i)));

        hasFreeRow = (dest != nullptr && dest->getIndex() == 0);
    }

    if (addModButton.isEnabled() == hasFreeRow)
        return;

    addModButton.setEnabled (hasFreeRow);
    addModButton.setAlpha (hasFreeRow ? 1.0f : 0.35f);
    addModButton.setTooltip (hasFreeRow ? "Add modulation"
                                        : "All four modulation rows are in use");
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
    g.drawText (processor.presetManager.getPresetName (presetIndexForRow (row)),
                10, 0, width - 16, height, juce::Justification::centredLeft, true);
}

void FMSynthAudioProcessorEditor::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (row < 0 || row >= getNumRows())
        return;

    processor.setCurrentProgram (presetIndexForRow (row));
    refreshPresetBox();
}

//==============================================================================
void FMSynthAudioProcessorEditor::refreshPresetBox()
{
    updatingPresetBox = true;

    const auto order = processor.presetManager.getDisplayOrder();

    presetBox.clear (juce::dontSendNotification);

    for (int position = 0; position < order.size(); ++position)
        presetBox.addItem (processor.presetManager.getPresetName (order[position]), position + 1);

    const int currentRow = juce::jmax (0, order.indexOf (processor.presetManager.getCurrentPresetIndex()));
    presetBox.setSelectedId (currentRow + 1, juce::dontSendNotification);

    updatingPresetBox = false;

    refreshPresetFilter();
    presetList.updateContent();

    const int listRow = indexIn (filteredPresetIndices, processor.presetManager.getCurrentPresetIndex());

    if (listRow >= 0)
        presetList.selectRow (listRow);
    else
        presetList.deselectAllRows();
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

    g.setColour (smoove::ui::Palette::windowBg);
    g.fillRoundedRectangle (bounds, 8.0f);
}

void FMSynthAudioProcessorEditor::paintHeaderArea (juce::Graphics& g)
{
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
        g.drawText ("FM / SUBTRACTIVE · 3 OSC · 16 V",
                    titleRect.translated (0, juce::roundToInt (titleSize * 0.85f)),
                    juce::Justification::centredLeft, false);

    }
}

//==============================================================================
void FMSynthAudioProcessorEditor::resized()
{
    const float scale = (float) uiScalePercent / 100.0f;
    const int baseW = juce::jmax (1, juce::roundToInt ((float) getWidth() / scale));
    const int baseH = juce::jmax (1, juce::roundToInt ((float) getHeight() / scale));

    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));

    const auto wb = smoove::ui::WorkstationBounds::compute (content.getLocalBounds());

    oscCard.setBounds (wb.oscStackArea);
    fmCard.setBounds (wb.fmMatrixArea);
    lfoCard.setBounds (wb.lfoArea);
    modEnvCard.setBounds (wb.modEnvArea);
    utilCard.setBounds (wb.utilityArea);

    browseCard.setBounds (wb.browserPanel);

    ampEnvCard.setBounds (wb.ampEnvArea);
    filterCard.setBounds (wb.filterArea);
    modCard.setBounds (wb.modMatrixArea);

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
        top.removeFromLeft (2);
        groupPreset.setBounds (top.removeFromLeft (36));
        top.removeFromLeft (2);
        initPreset.setBounds (top.removeFromLeft (36));
        top.removeFromLeft (2);
        randomPreset.setBounds (top.removeFromLeft (36));
        top.removeFromLeft (2);
        similarPreset.setBounds (top.removeFromLeft (36));
        top.removeFromLeft (6);

        uiScaleBox.setBounds (top.removeFromLeft (62).withSizeKeepingCentre (
            62, juce::jmin (top.getHeight(), smoove::ui::SmooveLookAndFeel::compactChoiceHeight)));
        top.removeFromLeft (4);

        auto tabs = top.removeFromLeft (90);
        synthTab.setBounds (tabs.removeFromLeft (50).withSizeKeepingCentre (50, 24));
        tabs.removeFromLeft (2);
        fxTab.setBounds (tabs.withSizeKeepingCentre (36, 24));
        top.removeFromLeft (6);

        bpmArea = top.removeFromRight (84);
        top.removeFromRight (6);

        const int meterW = juce::jlimit (44, 70, juce::roundToInt (top.getWidth() * 0.1f));
        peakMeter.setBounds (top.removeFromRight (meterW));
        top.removeFromRight (6);

        wavePreview.setBounds (top.reduced (0, 2));

        tempoReadout.setBounds (bpmArea);
    }

    //== Browser =============================================================
    {
        auto browse = browseCard.getContentBounds();
        presetSearch.setBounds (browse.removeFromTop (juce::jmin (24, browse.getHeight())));
        browse.removeFromTop (6);
        presetList.setBounds (browse);
    }

    //== Oscillators =========================================================
    {
        auto inner = oscCard.getContentBounds();
        auto footer = inner.removeFromBottom (42);
        inner.removeFromBottom (4);

        const auto rows = smoove::ui::splitVertical<3> (inner, 4);

        for (int i = 0; i < 3; ++i)
        {
            auto r = rows[(size_t) i];

            const int waveW = juce::jmax (78, juce::roundToInt (r.getWidth() * 0.26f));
            oscWave[i]->setBounds (r.removeFromLeft (waveW).reduced (0, 2));
            r.removeFromLeft (4);

            // RATIO / FINE / LEVEL stay wide; SUB / NOISE are compact dials.
            const int bigW   = juce::roundToInt (r.getWidth() * 0.22f);
            const int smallW = juce::jmax (1, (r.getWidth() - 3 * bigW) / 2);
            oscRatio[i]->setBounds (r.removeFromLeft (bigW).reduced (1, 0));
            oscFine[i]->setBounds  (r.removeFromLeft (bigW).reduced (1, 0));
            oscLevel[i]->setBounds (r.removeFromLeft (bigW).reduced (1, 0));
            oscSub[i]->setBounds   (r.removeFromLeft (smallW).reduced (1, 0));
            oscNoise[i]->setBounds (r.reduced (1, 0));
        }

        oscToggles[0]->setBounds (footer.removeFromLeft (72).reduced (0, 2));
        auto pulse = footer.removeFromRight (84);
        oscGlobalKnobs[0]->setBounds (pulse.reduced (1, 0));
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

        // Reserve the waveform first so it never collapses; controls take the rest.
        const int graphH = juce::jlimit (30, juce::jmax (30, inner.getHeight() - 78),
                                         juce::roundToInt (inner.getHeight() * 0.34f));
        auto graphArea = inner.removeFromBottom (juce::jmin (graphH, inner.getHeight()));
        inner.removeFromBottom (4);

        const int half = inner.getWidth() / 2;

        auto topRow = inner.removeFromTop (juce::jlimit (22, 30, inner.getHeight() / 4));
        lfoChoices[0]->setBounds (topRow.getX(), topRow.getY(), half - 3, topRow.getHeight());
        lfoChoices[1]->setBounds (topRow.getX() + half + 3, topRow.getY(), half - 3, topRow.getHeight());

        inner.removeFromTop (4);
        auto toggleRow = inner.removeFromTop (juce::jlimit (20, 26, inner.getHeight() / 3));
        lfoToggles[0]->setBounds (toggleRow.getX(), toggleRow.getY(), half - 3, toggleRow.getHeight());
        lfoToggles[1]->setBounds (toggleRow.getX() + half + 3, toggleRow.getY(), half - 3, toggleRow.getHeight());

        inner.removeFromTop (4);
        auto knobRow = inner;
        const int knobW = knobRow.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            lfoKnobs[i]->setBounds (knobRow.removeFromLeft (knobW).reduced (1, 0));

        lfoGraph.setBounds (graphArea.reduced (2, 2));
    }

    //== Mod envelope ========================================================
    {
        auto inner = modEnvCard.getContentBounds();
        const int graphH = juce::jlimit (34, juce::jmax (34, inner.getHeight() - 44),
                                         juce::roundToInt (inner.getHeight() * 0.34f));
        auto graphArea = inner.removeFromBottom (juce::jmin (graphH, inner.getHeight()));
        inner.removeFromBottom (4);

        auto knobRow = inner;
        const int knobW = knobRow.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            modKnobs[i]->setBounds (knobRow.removeFromLeft (knobW).reduced (1, 0));

        modGraph.setBounds (graphArea.reduced (2, 2));
    }

    //== Routing =============================================================
    routingGraph.setBounds (utilCard.getContentBounds().reduced (2, 4));

    //== Mod matrix ==========================================================
    modMatrix.setBounds (modCard.getContentBounds().reduced (2, 3));
    addModButton.setBounds (modCard.getLocalBounds().removeFromTop (24).removeFromRight (24).reduced (2));

    //== Amp envelope ========================================================
    {
        auto inner = ampEnvCard.getContentBounds();
        const int graphH = juce::jlimit (34, juce::jmax (34, inner.getHeight() - 40),
                                         juce::roundToInt (inner.getHeight() * 0.34f));
        auto graphArea = inner.removeFromBottom (juce::jmin (graphH, inner.getHeight()));
        inner.removeFromBottom (4);

        auto knobRow = inner;
        const int knobW = knobRow.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            ampKnobs[i]->setBounds (knobRow.removeFromLeft (knobW).reduced (1, 0));

        ampGraph.setBounds (graphArea.reduced (2, 2));
    }

    //== Filter ==============================================================
    {
        auto inner = filterCard.getContentBounds();
        const int graphH = juce::jlimit (30, juce::jmax (30, inner.getHeight() - 52),
                                         juce::roundToInt (inner.getHeight() * 0.34f));
        auto graphArea = inner.removeFromBottom (juce::jmin (graphH, inner.getHeight()));
        inner.removeFromBottom (4);

        filterType[0]->setBounds (inner.removeFromTop (juce::jlimit (20, 30, inner.getHeight() / 3)));
        inner.removeFromTop (4);

        auto knobRow = inner;
        const int knobW = knobRow.getWidth() / 4;

        for (int i = 0; i < 4; ++i)
            filterKnobs[i]->setBounds (knobRow.removeFromLeft (knobW).reduced (1, 0));

        filterGraph.setBounds (graphArea.reduced (2, 2));
    }

    //== FX page: banner + five symmetric rack columns =======================
    {
        auto fxArea = wb.workspace;
        fxBanner.setBounds (fxArea.removeFromTop (46));
        fxArea.removeFromTop (6);

        const auto cols = smoove::ui::splitHorizontal<5> (fxArea, 6);
        chorusCard.setBounds (cols[0]);
        eqCard.setBounds     (cols[1]);
        delayCard.setBounds  (cols[2]);
        driveCard.setBounds  (cols[3]);
        masterCard.setBounds (cols[4]);

        // One standard dial size and a shared rhythm across the whole rack.
        // Each knob cell keeps the same compact "caption + dial + read-out"
        // height and sits at the top of its row. The first read-out then keeps
        // a fixed distance from the combo row above it, at every window size.
        constexpr int rowGap    = 8;
        constexpr int colGap    = 8;
        constexpr int choiceH   = 24;
        constexpr int maxDialPx = 52;
        constexpr int knobH     = maxDialPx + 3 * 9 + 8;

        auto knobCell = [knobH] (juce::Rectangle<int> cell)
        {
            return cell.withHeight (juce::jmin (cell.getHeight(), knobH)).reduced (1, 0);
        };

        //== Chorus ==========================================================
        {
            auto inner = chorusCard.getContentBounds();

            chorusChoices[0]->setBounds (inner.removeFromTop (choiceH).reduced (2, 0));
            inner.removeFromTop (rowGap);

            const auto rows = smoove::ui::splitVertical<3> (inner, rowGap);

            for (int row = 0; row < 3; ++row)
            {
                const auto slots = smoove::ui::splitHorizontal<2> (rows[(size_t) row], colGap);

                for (int col = 0; col < 2; ++col)
                    chorusKnobs[row * 2 + col]->setBounds (knobCell (slots[(size_t) col]));
            }
        }

        //== Delay ===========================================================
        {
            auto inner = delayCard.getContentBounds();

            auto strip = inner.removeFromTop (choiceH);
            delayToggles[0]->setBounds (strip.removeFromLeft (strip.getWidth() / 2).reduced (1, 0));
            delayChoices[0]->setBounds (strip.reduced (1, 0));
            inner.removeFromTop (6);

            auto toggleRow = inner.removeFromTop (choiceH);
            delayToggles[1]->setBounds (toggleRow.removeFromLeft (toggleRow.getWidth() / 2).reduced (1, 0));
            delayToggles[2]->setBounds (toggleRow.reduced (1, 0));
            inner.removeFromTop (rowGap);

            const auto rows = smoove::ui::splitVertical<3> (inner, rowGap);

            for (int row = 0; row < 2; ++row)
            {
                const auto slots = smoove::ui::splitHorizontal<2> (rows[(size_t) row], colGap);

                for (int col = 0; col < 2; ++col)
                    delayKnobs[row * 2 + col]->setBounds (knobCell (slots[(size_t) col]));
            }

            // Odd knob out: centred in the last row so it keeps the same dial size.
            auto lastRow = rows[2];
            lastRow = lastRow.withSizeKeepingCentre (lastRow.getWidth() / 2, lastRow.getHeight());
            delayKnobs[4]->setBounds (knobCell (lastRow));
        }

        //== Saturation: drive/tone on top, mix/bias below ===================
        {
            auto inner = driveCard.getContentBounds();

            auto strip = inner.removeFromTop (choiceH);
            satChoices[0]->setBounds (strip.removeFromLeft (strip.getWidth() / 2).reduced (2, 0));
            satChoices[1]->setBounds (strip.reduced (2, 0));
            inner.removeFromTop (rowGap);

            const auto rows = smoove::ui::splitVertical<2> (inner, rowGap);

            for (int row = 0; row < 2; ++row)
            {
                const auto slots = smoove::ui::splitHorizontal<2> (rows[(size_t) row], colGap);

                for (int col = 0; col < 2; ++col)
                    satKnobs[row * 2 + col]->setBounds (knobCell (slots[(size_t) col]));
            }
        }

        //== Master output ===================================================
        {
            auto inner = masterCard.getContentBounds();

            // CLIP is the only control on this strip, so it fills the row.
            masterToggles[0]->setBounds (inner.removeFromTop (choiceH).reduced (2, 0));
            inner.removeFromTop (rowGap);

            const auto rows = smoove::ui::splitVertical<3> (inner, rowGap);

            for (int row = 0; row < 3; ++row)
            {
                const auto slots = smoove::ui::splitHorizontal<2> (rows[(size_t) row], colGap);

                for (int col = 0; col < 2; ++col)
                    masterKnobs[row * 2 + col]->setBounds (knobCell (slots[(size_t) col]));
            }
        }

        //== Equalizer =======================================================
        {
            auto inner = eqCard.getContentBounds();

            // Two standard knob rows sit on the floor of the card; the response
            // curve takes whatever height is left instead of leaving a gap.
            const auto rows = smoove::ui::splitVertical<2> (inner.removeFromBottom (knobH * 2 + rowGap),
                                                           rowGap);
            inner.removeFromBottom (rowGap);
            const auto bypassRow = inner.removeFromBottom (choiceH);
            inner.removeFromBottom (rowGap);

            eqCurve.setBounds (inner.reduced (0, 2));
            eqToggles[0]->setBounds (bypassRow.reduced (1, 0));

            for (int row = 0; row < 2; ++row)
            {
                const auto slots = smoove::ui::splitHorizontal<4> (rows[(size_t) row], 4);

                for (int col = 0; col < 4; ++col)
                    eqKnobs[row * 4 + col]->setBounds (knobCell (slots[(size_t) col]));
            }
        }
    }

    //== Keyboard + pitch/mod wheels =========================================
    {
        auto kb = wb.keyboardBar;
        auto wheelArea = kb.removeFromLeft (94).reduced (8, 4);

        pitchLabel.setBounds (wheelArea.getX(), wheelArea.getY(), 36, 10);
        modLabel.setBounds (wheelArea.getX() + 44, wheelArea.getY(), 36, 10);

        pitchWheel.setBounds (wheelArea.getX(), wheelArea.getY() + 11, 36,
                              wheelArea.getHeight() - 11);
        modWheel.setBounds (wheelArea.getX() + 44, wheelArea.getY() + 11, 36,
                            wheelArea.getHeight() - 11);

        keyboard.setBounds (kb.reduced (2, 2));
        keyboard.setKeyWidth (juce::jmax (10.0f, (float) keyboard.getWidth() / 42.0f));
    }

    //== Macro strip =========================================================
    {
        auto macros = wb.macroStrip.withTrimmedLeft (12).reduced (4, 2);
        const int slots = 1 + macroKnobs.size();
        const int slotW = juce::jmax (24, macros.getWidth() / slots);

        unisonChoice[0]->setBounds (macros.removeFromLeft (slotW).reduced (2, 0));

        for (int i = 0; i < macroKnobs.size(); ++i)
            macroKnobs[i]->setBounds (macros.removeFromLeft (slotW).reduced (2, 0));
    }

    rememberEditorSize();
}
