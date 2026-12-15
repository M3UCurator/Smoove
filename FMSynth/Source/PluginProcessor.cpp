#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SmooveParameters.h"
#include "FxParameters.h"
#include "SmooveModMatrix.h"
#include "SmooveTempoSync.h"
#include "SmooveWavetableLoader.h"
#include "SmooveWavetableSerialisation.h"

//==============================================================================
namespace
{
    /** Saved parameters hold plain values (choice index, Hz, seconds, 0..1
        level), so an old value can be read without its parameter object. */
    bool readSavedFxParam (const juce::ValueTree& tree, const char* id, float& value)
    {
        const auto child = tree.getChildWithProperty ("id", id);

        if (! child.isValid())
            return false;

        value = (float) child.getProperty ("value");
        return true;
    }

    void applyFxParam (juce::AudioProcessorValueTreeState& apvts,
                       const char* id, float plain)
    {
        if (auto* p = apvts.getParameter (id))
        {
            const auto& range = p->getNormalisableRange();
            p->setValueNotifyingHost (range.convertTo0to1 (range.snapToLegalValue (plain)));
        }
    }

    /** Moves a session saved with the old five-stage rack onto the four-stage
        chain. Only values with a clear new home are moved. The old three-band
        EQ cannot fit in one tilt knob, so only its on/off state carries over,
        as the reason to switch Tone & Grit on. */
    void migrateOldFxState (juce::AudioProcessorValueTreeState& apvts,
                            const juce::ValueTree& tree)
    {
        //== Stage 2: Chorus ===============================================
        {
            float voices = 0.0f, mix = 0.0f, rate = 0.8f, depth = 0.35f;

            const bool hasVoices = readSavedFxParam (tree, "chorusVoices", voices);
            const bool hasMix    = readSavedFxParam (tree, "chorusMix", mix);
            const bool hasRate   = readSavedFxParam (tree, "chorusRate", rate);
            const bool hasDepth  = readSavedFxParam (tree, "chorusDepth", depth);

            if (hasMix)
                applyFxParam (apvts, "chorus_mix", juce::jlimit (0.0f, 100.0f, mix * 100.0f));

            if (hasRate)
                applyFxParam (apvts, "chorus_rate", juce::jlimit (0.1f, 8.0f, rate));

            if (hasDepth)
                applyFxParam (apvts, "chorus_depth", juce::jlimit (0.0f, 100.0f, depth * 100.0f));

            // The old chain forced the mix to zero when the voices were off.
            const bool chorusActive = (! hasVoices || voices > 0.5f)
                                        && (! hasMix || mix > 0.001f);

            if (hasVoices && chorusActive)
                applyFxParam (apvts, "chorus_on", 1.0f);
        }

        //== Stage 3: Delay ================================================
        {
            float bypass = 1.0f, mix = 0.0f, sync = 1.0f, div = 1.0f;
            float time = 0.35f, feedback = 0.3f, pingPong = 0.0f;

            const bool hasBypass   = readSavedFxParam (tree, "delayBypass", bypass);
            const bool hasMix      = readSavedFxParam (tree, "delayMix", mix);
            const bool hasSync     = readSavedFxParam (tree, "delaySync", sync);
            const bool hasDiv      = readSavedFxParam (tree, "delayDiv", div);
            const bool hasTime     = readSavedFxParam (tree, "delayTime", time);
            const bool hasFeedback = readSavedFxParam (tree, "delayFeedback", feedback);
            const bool hasPingPong = readSavedFxParam (tree, "delayPingPong", pingPong);

            if (hasMix)
                applyFxParam (apvts, "delay_mix", juce::jlimit (0.0f, 100.0f, mix * 100.0f));

            if (hasSync)
                applyFxParam (apvts, "delay_sync", sync > 0.5f ? 1.0f : 0.0f);

            if (hasDiv)
            {
                // Old order: 1/1, 1/2, 1/4, 1/4D, 1/8, 1/8D, 1/8T, 1/16.
                // New order: 1/4, 1/8, 1/8D, 1/16. Nearest choice wins.
                static const int divMap[] = { 0, 0, 0, 0, 1, 2, 1, 3 };
                const int index = juce::jlimit (0, 7, (int) std::round (div));
                applyFxParam (apvts, "delay_div", (float) divMap[index]);
            }

            if (hasTime)
                applyFxParam (apvts, "delay_time",
                              juce::jlimit (1.0f, 2000.0f, time * 1000.0f));

            if (hasFeedback)
                applyFxParam (apvts, "delay_feedback",
                              juce::jlimit (0.0f, 85.0f, feedback * 100.0f));

            if (hasPingPong)
                applyFxParam (apvts, "delay_ping_pong", pingPong > 0.5f ? 1.0f : 0.0f);

            const bool delayActive = (! hasBypass || bypass < 0.5f)
                                       && (! hasMix || mix > 0.001f);

            if (hasBypass && delayActive)
                applyFxParam (apvts, "delay_on", 1.0f);
        }

        //== Stage 4: Master Polish ========================================
        {
            float gain = -4.0f, clip = 0.0f, ceiling = -1.0f;

            if (readSavedFxParam (tree, "masterGain", gain))
                applyFxParam (apvts, "master_gain", juce::jlimit (-24.0f, 12.0f, gain));

            // The old clip switch maps onto the new soft-clip mode.
            if (readSavedFxParam (tree, "masterClip", clip))
                applyFxParam (apvts, "master_mode", clip > 0.5f ? 1.0f : 0.0f);

            if (readSavedFxParam (tree, "masterCeiling", ceiling))
                applyFxParam (apvts, "master_ceiling",
                              juce::jlimit (-3.0f, 0.0f, ceiling));
        }
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout FMSynthAudioProcessor::createParameterLayout()
{
    return smoove::params::createLayout();
}

//==============================================================================
FMSynthAudioProcessor::FMSynthAudioProcessor (juce::File presetDirectory)
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout()),
      presetManager (apvts, std::move (presetDirectory))
{
    peakLevel[0].store (0.0f);
    peakLevel[1].store (0.0f);

    for (int i = 0; i < 16; ++i)
    {
        auto* voice = new SynthVoice();
        voice->cacheParameters (apvts);
        voice->setWavetable (&wavetable);
        synth.addVoice (voice);
    }

    synth.addSound (new SynthSound());

    presetManager.onStateReplaced = [this] { reloadWavetableFromState(); };
}

//==============================================================================
void FMSynthAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);

    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (auto* voice = dynamic_cast<SynthVoice*> (synth.getVoice (i)))
            voice->prepare (sampleRate);

    synthBuffer.setSize (2, juce::jmax (samplesPerBlock, 1024), false, true, false);

    fxChain.prepare (sampleRate, juce::jmax (samplesPerBlock, 1024));
    autoGain.prepare (sampleRate);

    mergedMidi.clear();
    keyboardState.reset();
    keyboardState.allNotesOff (1);
}

void FMSynthAudioProcessor::releaseResources()
{
    mergedMidi.clear();
    keyboardState.allNotesOff (1);
}

void FMSynthAudioProcessor::reset()
{
    // The host calls this when it disables processing (including a smart
    // disable). Drop every voice and tail so re-enabling starts clean.
    synth.allNotesOff (0, false);

    fxChain.reset();
    autoGain.reset();
    synthBuffer.clear();
    mergedMidi.clear();
    keyboardState.reset();
    keyboardState.allNotesOff (1);

    peakLevel[0].store (0.0f);
    peakLevel[1].store (0.0f);

    silentSamples = 0;
    idle.store (false);
    lastPitchWheel = pitchWheelUi.load();
    lastModWheel = modWheelUi.load();
}

bool FMSynthAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

//==============================================================================
void FMSynthAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    for (int ch = 2; ch < numChannels; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples <= 0)
        return;

    if (synthBuffer.getNumSamples() < numSamples)
        synthBuffer.setSize (2, numSamples, false, false, true);

    //== MIDI assembly ========================================================
    mergedMidi.clear();
    mergedMidi.addEvents (midiMessages, 0, numSamples, 0);

    const int pitchValue = pitchWheelUi.load();
    if (pitchValue != lastPitchWheel)
    {
        mergedMidi.addEvent (juce::MidiMessage::pitchWheel (1, pitchValue), 0);
        lastPitchWheel = pitchValue;
    }

    const int modValue = modWheelUi.load();
    if (modValue != lastModWheel)
    {
        mergedMidi.addEvent (juce::MidiMessage::controllerEvent (1, 1, modValue), 0);
        lastModWheel = modValue;
    }

    // Feed the merged stream through the shared keyboard state. It marks the
    // host's notes as held for the on-screen keyboard and injects the notes
    // played on that keyboard into the same stream.
    keyboardState.processNextMidiBuffer (mergedMidi, 0, numSamples, true);

    const bool hadMidi = ! mergedMidi.isEmpty();

    // Host MIDI program changes map straight to the factory/user bank. The
    // load reads files, so hand it to the message thread via AsyncUpdater.
    for (const auto metadata : mergedMidi)
        if (metadata.getMessage().isProgramChange())
        {
            pendingProgramChange.store (metadata.getMessage().getProgramChangeNumber());
            triggerAsyncUpdate();
            break;
        }

    // Smart disable: while idle, stay silent until some MIDI arrives.
    if (idle.load())
    {
        if (! hadMidi)
        {
            buffer.clear();
            peakLevel[0].store (peakLevel[0].load() * 0.86f);
            peakLevel[1].store (peakLevel[1].load() * 0.86f);
            return;
        }

        idle.store (false);
        silentSamples = 0;
    }

    //== Tempo / voice mode ===================================================
    // queryTempoInfo() falls back to a musical BPM when the host reports none.
    const double bpm = smoove::dsp::queryTempoInfo (getPlayHead()).bpm;
    currentBpm.store (bpm);

    synth.setVoiceMode ((int) *apvts.getRawParameterValue ("voice_mode"));
    synth.setGlideOnlyOnLegato (*apvts.getRawParameterValue ("glide_legato") > 0.5f);

    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (auto* voice = dynamic_cast<SynthVoice*> (synth.getVoice (i)))
            voice->setTempo (bpm);

    //== Synth ================================================================
    synthBuffer.clear();

    synth.renderNextBlock (synthBuffer, mergedMidi, 0, numSamples);

    //== Matrix FX-mix modulation ============================================
    // Voices write their latest FX MIX destination here; the strongest value
    // drives the global chorus and delay mixes.
    float fxMixMod = 0.0f;

    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (auto* voice = dynamic_cast<SynthVoice*> (synth.getVoice (i)))
        {
            if (! voice->isVoiceActive())
                continue;

            const float v = voice->getFxMixModulation();

            if (std::abs (v) > std::abs (fxMixMod))
                fxMixMod = v;
        }

    //== FX rack ==============================================================
    const auto param = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    smoove::dsp::FxChainParams fxParams;

    fxParams.eqPanOn    = param ("eqPanEnabled") > 0.5f;
    fxParams.eqPanFreq  = param ("eqPanFreq");
    fxParams.eqPanLevel = param ("eqPanLevel");
    fxParams.eqPanQ     = param ("eqPanQ");
    fxParams.eqPanTone  = param ("eqPanTone");
    fxParams.eqPanPan   = param ("eqPanLR");
    fxParams.eqPanWidth = param ("eqPanWidth");

    // Stage 2: Chorus
    fxParams.chorusOn    = param ("chorus_on") > 0.5f;
    fxParams.chorusRate  = param ("chorus_rate");
    fxParams.chorusDepth = param ("chorus_depth");
    fxParams.chorusMix   = param ("chorus_mix");

    // Stage 3: Delay
    fxParams.delayOn       = param ("delay_on") > 0.5f;
    fxParams.delaySync     = param ("delay_sync") > 0.5f;
    fxParams.delayPingPong = param ("delay_ping_pong") > 0.5f;
    fxParams.delayDiv      = (int) param ("delay_div");
    fxParams.delayTime     = param ("delay_time");
    fxParams.delayFeedback = param ("delay_feedback");
    fxParams.delayMix      = param ("delay_mix");

    // Stage 4: Master Polish
    fxParams.masterGain    = param ("master_gain");
    fxParams.masterMode    = (int) param ("master_mode");
    fxParams.masterCeiling = param ("master_ceiling");
    fxParams.bpm           = bpm;

    // Process only the valid samples: synthBuffer may be larger than this block,
    // and the tail would otherwise carry stale data through the FX chain.
    juce::AudioBuffer<float> fxBuffer (synthBuffer.getArrayOfWritePointers(), 2, numSamples);
    fxChain.process (fxBuffer, fxParams, fxMixMod);

    // Copy the processed synth signal to the host buffer and meter it.
    const float peakL = fxChain.getPeakLeft();
    const float peakR = fxChain.getPeakRight();

    //== Auto-gain staging ====================================================
    // Keep the master output below a safe ceiling when voices and FX stack up.
    // The gain ramps per sample: a gain step once per block is a click.
    const bool autoGainOn = *apvts.getRawParameterValue ("auto_gain") > 0.5f;
    autoGain.process (fxBuffer, juce::jmax (peakL, peakR), autoGainOn);

    for (int ch = 0; ch < juce::jmin (numChannels, 2); ++ch)
        buffer.copyFrom (ch, 0, synthBuffer, ch, 0, numSamples);

    // one-pole release so the meter falls back smoothly
    const float previousL = peakLevel[0].load();
    const float previousR = peakLevel[1].load();
    peakLevel[0].store (juce::jmax (peakL, previousL * 0.86f));
    peakLevel[1].store (juce::jmax (peakR, previousR * 0.86f));

    if (numChannels == 1)
        peakLevel[1].store (peakLevel[0].load());

    //== Smart disable detection =============================================
    bool anyVoiceActive = false;

    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (synth.getVoice (i)->isVoiceActive())
        {
            anyVoiceActive = true;
            break;
        }

    const float blockPeak = juce::jmax (peakL, peakR);

    if (! anyVoiceActive && ! hadMidi && blockPeak < 1.0e-5f)
        silentSamples += numSamples;
    else
        silentSamples = 0;

    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;

    if (silentSamples > (juce::int64) (sr * 2.5))
        idle.store (true);
}


//==============================================================================
juce::AudioProcessorEditor* FMSynthAudioProcessor::createEditor()
{
    return new FMSynthAudioProcessorEditor (*this);
}

//==============================================================================
int FMSynthAudioProcessor::getNumPrograms()
{
    return juce::jmax (1, presetManager.getNumPresets());
}

int FMSynthAudioProcessor::getCurrentProgram()
{
    return presetManager.getCurrentPresetIndex();
}

void FMSynthAudioProcessor::setCurrentProgram (int index)
{
    // A host restores the saved program after it loads the plug-in state. If
    // this is that program, reloading the factory patch would throw away the
    // restored (possibly edited) sound. Keep the restored state, and forget
    // the marker so a later MIDI or browser program change still loads.
    if (index == lastRestoredProgramIndex)
    {
        lastRestoredProgramIndex = -1;
        return;
    }

    // Picking the preset that is already loaded keeps the current edits.
    if (index == presetManager.getCurrentPresetIndex())
        return;

    presetManager.loadPreset (index);
    notifyPresetChanged();
}

const juce::String FMSynthAudioProcessor::getProgramName (int index)
{
    if (index == presetManager.getCurrentPresetIndex())
        return presetManager.getCurrentPresetName();

    return presetManager.getPresetName (index);
}

void FMSynthAudioProcessor::notifyPresetChanged()
{
    // Make the DAW read the preset name ("Electric Piano") rather than the
    // plug-in name, and refresh any open editor's preset list.
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withProgramChanged (true));
    presetChangeBroadcaster.sendChangeMessage();
}

void FMSynthAudioProcessor::changeProgramName (int, const juce::String&)
{
}

void FMSynthAudioProcessor::handleAsyncUpdate()
{
    const int program = pendingProgramChange.exchange (-1);

    if (program < 0)
        return;

    const int index = presetManager.presetIndexForProgramChange (program);

    if (index >= 0)
        setCurrentProgram (index);
}

//==============================================================================
bool FMSynthAudioProcessor::loadWavetable (const juce::File& file, juce::String& error)
{
    if (! smoove::dsp::loadWavetableFromFile (file, wavetable, error))
        return false;

    const auto table = wavetable.snapshot();

    if (table == nullptr)
    {
        error = "Cannot read this WAV file";
        return false;
    }

    apvts.state.setProperty (smoove::dsp::wavetableDataProperty,
                             smoove::dsp::encodeWavetable (*table), nullptr);
    apvts.state.setProperty (smoove::dsp::wavetableNameProperty, file.getFileName(), nullptr);
    wavetableName = file.getFileName();
    return true;
}

void FMSynthAudioProcessor::reloadWavetableFromState()
{
    const auto data = apvts.state.getProperty (smoove::dsp::wavetableDataProperty).toString();
    const auto name = apvts.state.getProperty (smoove::dsp::wavetableNameProperty).toString();
    auto table = smoove::dsp::decodeWavetable (data);

    if (table != nullptr)
    {
        wavetable.setTable (table);
        wavetableName = name;
    }
    else
    {
        wavetable.setTable (nullptr);
        wavetableName = {};
    }
}

//==============================================================================
void FMSynthAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", presetManager.getCurrentPresetName(), nullptr);
    state.setProperty ("presetIndex", presetManager.getCurrentPresetIndex(), nullptr);
    state.setProperty ("presetIsUser", presetManager.isCurrentPresetUser(), nullptr);
    state.setProperty ("presetFormat", PresetManager::presetFormatVersion, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void FMSynthAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);

    if (! tree.isValid())
        return;

    // A session saved by a newer Smoove keeps this one on its current state
    // rather than half-loading unknown fields. Older sessions load as format 1.
    if ((int) tree.getProperty ("presetFormat", 1) > PresetManager::presetFormatVersion)
        return;

    // A session saved before the four-stage FX chain holds the old parameter
    // IDs and no chorus_on. replaceState adds chorus_on with its default value,
    // so check for the old state before the swap, then move its values over.
    const bool hasOldFxState = ! tree.getChildWithProperty ("id", "chorus_on").isValid();

    // Keep the saved values as they were written. replaceState clamps them to
    // the current ranges, so reading them back from the live tree would turn
    // an old 0.002 s attack into 1 ms before the unit conversion sees it.
    const auto savedTree = tree.createCopy();

    apvts.replaceState (tree);

    // Sessions before format 3 store the amp envelope in seconds and 0..1.
    smoove::params::convertLegacyAdsrUnits (apvts, savedTree);

    if (hasOldFxState)
        migrateOldFxState (apvts, savedTree);

    // Load the wavetable from the restored state (or clear it when absent).
    reloadWavetableFromState();

    // Keep the preset name/identity from the session instead of reverting to
    // Init Sine, and let the host show the restored preset name.
    presetManager.restoreFromState (tree);

    // Remember the program index the host will set next, so its reload does
    // not overwrite the restored patch.
    lastRestoredProgramIndex = (int) tree.getProperty ("presetIndex", -1);

    notifyPresetChanged();
}

//==============================================================================
void FMSynthAudioProcessor::FM3Synthesiser::handleMidiEvent (const juce::MidiMessage& m)
{
    if (mode == 0)
    {
        juce::Synthesiser::handleMidiEvent (m);
        return;
    }

    if (m.isNoteOn())
    {
        heldNotes.addIfNotAlreadyThere (m.getNoteNumber());

        if (auto* active = getActiveVoice())
        {
            const bool glide = (mode == 2) || ! glideLegato;
            active->legatoTo (m.getNoteNumber(), m.getFloatVelocity(), mode == 1, glide);
        }
        else
        {
            voiceStartNote = m.getNoteNumber();
            juce::Synthesiser::handleMidiEvent (m);
        }

        return;
    }

    if (m.isNoteOff())
    {
        heldNotes.removeAllInstancesOf (m.getNoteNumber());

        if (heldNotes.isEmpty())
        {
            const int noteToStop = voiceStartNote >= 0 ? voiceStartNote : m.getNoteNumber();
            voiceStartNote = -1;

            juce::Synthesiser::handleMidiEvent (
                juce::MidiMessage::noteOff (m.getChannel(), noteToStop, m.getFloatVelocity()));
        }
        else if (auto* active = getActiveVoice())
        {
            const int top = heldNotes.getLast();

            if (top != active->getCurrentNote())
                active->legatoTo (top, 0.8f, false, true);
        }

        return;
    }

    if (m.isAllNotesOff() || m.isAllSoundOff())
        heldNotes.clearQuick();

    juce::Synthesiser::handleMidiEvent (m);
}

SynthVoice* FMSynthAudioProcessor::FM3Synthesiser::getActiveVoice() const
{
    for (int i = 0; i < getNumVoices(); ++i)
        if (auto* voice = getVoice (i))
            if (voice->isVoiceActive())
                return dynamic_cast<SynthVoice*> (voice);

    return nullptr;
}

//==============================================================================
// Entry point the JUCE VST3 and standalone clients link against.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FMSynthAudioProcessor();
}
