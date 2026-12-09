#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SmooveParameters.h"
#include "FxParameters.h"
#include "SmooveModMatrix.h"
#include "SmooveTempoSync.h"

namespace
{
    const float delayDivBeats[] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
    constexpr int numDelayDivs = 6;
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout FMSynthAudioProcessor::createParameterLayout()
{
    return smoove::params::createLayout();
}

//==============================================================================
FMSynthAudioProcessor::FMSynthAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout()),
      presetManager (apvts)
{
    peakLevel[0].store (0.0f);
    peakLevel[1].store (0.0f);

    for (int i = 0; i < 16; ++i)
    {
        auto* voice = new SynthVoice();
        voice->cacheParameters (apvts);
        synth.addVoice (voice);
    }

    synth.addSound (new SynthSound());
}

//==============================================================================
void FMSynthAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);

    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (auto* voice = dynamic_cast<SynthVoice*> (synth.getVoice (i)))
            voice->prepare (sampleRate, samplesPerBlock);

    synthBuffer.setSize (2, juce::jmax (samplesPerBlock, 1024), false, true, false);

    fxChain.prepare (sampleRate, samplesPerBlock);

    mergedMidi.clear();
    keyboardState.reset();
    keyboardState.allNotesOff (1);
}

void FMSynthAudioProcessor::releaseResources()
{
    mergedMidi.clear();
    keyboardState.allNotesOff (1);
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

    juce::MidiBuffer uiKeyboardBuffer;
    keyboardState.processNextMidiBuffer (uiKeyboardBuffer, 0, numSamples, true);
    mergedMidi.addEvents (uiKeyboardBuffer, 0, numSamples, 0);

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
    // drives the global chorus, delay and saturation mixes.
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

    fxParams.chorusRate     = param ("chorusRate");
    fxParams.chorusDepth    = param ("chorusDepth");
    fxParams.chorusMix      = param ("chorusMix");
    fxParams.chorusVoices   = (int) param ("chorusVoices");
    fxParams.chorusSpread   = param ("chorusSpread");
    fxParams.chorusFeedback = param ("chorusFeedback");
    fxParams.chorusLowCut   = param ("chorusLowCut");

    fxParams.eqBypass   = param ("eqBypass") > 0.5f;
    fxParams.eqMix      = param ("eqMix");
    fxParams.eqLowFreq  = param ("eqLowFreq");
    fxParams.eqLowGain  = param ("eqLowGain");
    fxParams.eqMidFreq  = param ("eqMidFreq");
    fxParams.eqMidGain  = param ("eqMidGain");
    fxParams.eqMidQ     = param ("eqMidQ");
    fxParams.eqHighFreq = param ("eqHighFreq");
    fxParams.eqHighGain = param ("eqHighGain");

    fxParams.delayBypass   = param ("delayBypass") > 0.5f;
    fxParams.delaySync     = param ("delaySync") > 0.5f;
    fxParams.delayPingPong = param ("delayPingPong") > 0.5f;
    fxParams.delayDiv      = (int) param ("delayDiv");
    fxParams.delayTime     = param ("delayTime");
    fxParams.delayFeedback = param ("delayFeedback");
    fxParams.delayDamping  = param ("delayDamping");
    fxParams.delayWidth    = param ("delayWidth");
    fxParams.delayMix      = param ("delayMix");

    fxParams.satType       = (int) param ("satType");
    fxParams.satDrive      = param ("satDrive");
    fxParams.satTone       = param ("satTone");
    fxParams.satBias       = param ("satBias");
    fxParams.satPostFilter = (int) param ("satPostFilter");
    fxParams.satMix        = param ("satMix");

    fxParams.masterGain    = param ("masterGain");
    fxParams.masterClip    = param ("masterClip") > 0.5f;
    fxParams.masterCeiling = param ("masterCeiling");
    fxParams.masterRelease = param ("masterRelease");
    fxParams.masterMix     = param ("masterMix");
    fxParams.masterTone    = param ("master_tone");
    fxParams.masterWidth   = param ("master_width");
    fxParams.bpm           = bpm;

    fxChain.process (synthBuffer, fxParams, fxMixMod);

    // Copy the processed synth signal to the host buffer and meter it.
    const float peakL = fxChain.getPeakLeft();
    const float peakR = fxChain.getPeakRight();

    for (int ch = 0; ch < juce::jmin (numChannels, 2); ++ch)
        buffer.copyFrom (ch, 0, synthBuffer, ch, 0, numSamples);

    // one-pole release so the meter falls back smoothly
    const float previousL = peakLevel[0].load();
    const float previousR = peakLevel[1].load();
    peakLevel[0].store (juce::jmax (peakL, previousL * 0.86f));
    peakLevel[1].store (juce::jmax (peakR, previousR * 0.86f));

    if (numChannels == 1)
        peakLevel[1].store (peakLevel[0].load());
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

//==============================================================================
void FMSynthAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", presetManager.getCurrentPresetName(), nullptr);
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

    apvts.replaceState (tree);

    // Keep the preset name/identity from the session instead of reverting to
    // Init Sine, and let the host show the restored preset name.
    presetManager.restoreFromState (tree);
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
