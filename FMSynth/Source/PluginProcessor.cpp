#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    const float delayDivBeats[] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
    constexpr int numDelayDivs = 6;

    juce::NormalisableRange<float> makeRange (float minV, float maxV, float skewCentre = -1.0f)
    {
        juce::NormalisableRange<float> range (minV, maxV);

        if (skewCentre > 0.0f)
            range.setSkewForCentre (skewCentre);

        return range;
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout FMSynthAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    const auto pid = [] (const char* text) { return juce::ParameterID { text, 1 }; };

    auto addFloat = [&layout, pid] (const char* id, const juce::String& name,
                                   juce::NormalisableRange<float> range, float def,
                                   const juce::String& suffix = {})
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            pid (id), name, range, def, juce::AudioParameterFloatAttributes().withLabel (suffix)));
    };

    auto addChoice = [&layout, pid] (const char* id, const juce::String& name,
                                     const juce::StringArray& items, int def)
    {
        layout.add (std::make_unique<juce::AudioParameterChoice> (pid (id), name, items, def));
    };

    auto addBool = [&layout, pid] (const char* id, const juce::String& name, bool def)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (pid (id), name, def));
    };

    //== Oscillators 1-3 ======================================================
    const float defaultRatio[3] = { 1.0f, 2.0f, 3.0f };

    for (int i = 0; i < 3; ++i)
    {
        const auto num = juce::String (i + 1);
        const auto prefix = "osc" + num;

        addChoice ((prefix + "_wave").toRawUTF8(), "Osc " + num + " Wave", fm3::waveformNames(), 0);
        addFloat  ((prefix + "_ratio").toRawUTF8(), "Osc " + num + " Ratio",
                   makeRange (0.25f, 8.0f, 1.0f), defaultRatio[i]);
        addFloat  ((prefix + "_fine").toRawUTF8(), "Osc " + num + " Fine",
                   makeRange (-50.0f, 50.0f), 0.0f, "ct");
        addFloat  ((prefix + "_level").toRawUTF8(), "Osc " + num + " Level",
                   makeRange (0.0f, 1.0f), i == 0 ? 1.0f : 0.0f);
    }

    //== FM matrix ============================================================
    addFloat ("fm_2to1", "FM 2 > 1", makeRange (0.0f, 1.0f), 0.3f);
    addFloat ("fm_3to2", "FM 3 > 2", makeRange (0.0f, 1.0f), 0.2f);
    addFloat ("fm_3to1", "FM 3 > 1", makeRange (0.0f, 1.0f), 0.0f);
    addFloat ("fm_env_depth", "FM Env Depth", makeRange (0.0f, 1.0f), 0.5f);

    //== Unison ===============================================================
    layout.add (std::make_unique<juce::AudioParameterInt> (pid ("unison_voices"), "Unison Voices", 1, 8, 1));
    addFloat ("unison_detune", "Unison Detune", makeRange (0.0f, 50.0f), 12.0f, "ct");
    addFloat ("unison_spread", "Unison Spread", makeRange (0.0f, 1.0f), 0.5f);

    //== Filter ===============================================================
    addChoice ("filter_type", "Filter Type", { "LP 12", "LP 24", "BP 12", "HP 12" }, 0);
    addFloat  ("filter_cutoff", "Cutoff", makeRange (20.0f, 20000.0f, 1000.0f), 8000.0f, "Hz");
    addFloat  ("filter_res", "Resonance", makeRange (0.0f, 1.0f), 0.15f);
    addFloat  ("filter_env_amt", "Filter Env", makeRange (-1.0f, 1.0f), 0.0f);

    //== LFO ==================================================================
    addChoice ("lfo_wave", "LFO Wave", fm3::lfoWaveformNames(), 0);
    addBool   ("lfo_sync", "LFO Sync", false);
    addBool   ("lfo_retrig", "Retrig", true);
    addFloat  ("lfo_rate", "LFO Rate", makeRange (0.05f, 20.0f, 2.0f), 5.0f, "Hz");
    addChoice ("lfo_div", "LFO Div", { "1/1", "1/2", "1/4", "1/8", "1/16", "1/8T", "1/8D", "1/16T", "1/16D" }, 2);
    addFloat  ("lfo_filter_amt", "LFO > Cutoff", makeRange (-1.0f, 1.0f), 0.0f);
    addFloat  ("lfo_pitch_amt", "LFO > Pitch", makeRange (0.0f, 1.0f), 0.0f);
    addFloat  ("lfo_fm_amt", "LFO > FM", makeRange (0.0f, 1.0f), 0.0f);

    //== Modulation matrix: the mod envelope picks one extra destination ======
    addChoice ("mod_dest", "Mod Env Destination",
               { "Filter Cutoff", "Resonance", "Pitch", "FM Depth" }, 0);
    addFloat  ("mod_dest_amt", "Mod Env Amount", makeRange (-1.0f, 1.0f), 0.0f);

    //== Envelopes ============================================================
    addFloat ("amp_attack",  "Amp Attack",  makeRange (0.001f, 10.0f, 0.4f), 0.005f, "s");
    addFloat ("amp_decay",   "Amp Decay",   makeRange (0.001f, 10.0f, 0.4f), 0.4f, "s");
    addFloat ("amp_sustain", "Amp Sustain", makeRange (0.0f, 1.0f), 0.8f);
    addFloat ("amp_release", "Amp Release", makeRange (0.001f, 10.0f, 0.4f), 0.3f, "s");

    addFloat ("mod_attack",  "Mod Attack",  makeRange (0.001f, 10.0f, 0.4f), 0.001f, "s");
    addFloat ("mod_decay",   "Mod Decay",   makeRange (0.001f, 10.0f, 0.4f), 0.25f, "s");
    addFloat ("mod_sustain", "Mod Sustain", makeRange (0.0f, 1.0f), 0.0f);
    addFloat ("mod_release", "Mod Release", makeRange (0.001f, 10.0f, 0.4f), 0.3f, "s");

    //== Performance & glide ==================================================
    addFloat  ("vel_sens", "Velocity", makeRange (0.0f, 100.0f), 40.0f, "%");
    addChoice ("voice_mode", "Voice Mode", { "Poly", "Mono", "Legato" }, 0);
    addFloat  ("glide_time", "Glide", makeRange (0.0f, 2000.0f, 250.0f), 80.0f, "ms");
    addBool   ("glide_legato", "Glide Legato", true);

    //== Post-synth FX ========================================================
    addFloat ("chorus_rate",  "Chorus Rate",  makeRange (0.05f, 5.0f, 1.0f), 0.6f, "Hz");
    addFloat ("chorus_depth", "Chorus Depth", makeRange (0.0f, 1.0f), 0.35f);
    addFloat ("chorus_mix",   "Chorus Mix",   makeRange (0.0f, 1.0f), 0.0f);

    addBool   ("delay_sync", "Delay Sync", false);
    addFloat  ("delay_time", "Delay Time", makeRange (10.0f, 2000.0f, 400.0f), 350.0f, "ms");
    addChoice ("delay_div", "Delay Div", { "1/16", "1/8", "1/8D", "1/4", "1/4D", "1/2" }, 3);
    addFloat  ("delay_feedback", "Feedback", makeRange (0.0f, 0.95f), 0.35f);
    addFloat  ("delay_damping", "Damping", makeRange (0.0f, 1.0f), 0.4f);
    addFloat  ("delay_mix", "Delay Mix", makeRange (0.0f, 1.0f), 0.0f);

    //== Master ===============================================================
        addFloat  ("master_drive", "Drive", makeRange (0.0f, 1.0f), 0.0f);
    addBool   ("master_clip", "Clip", false);
    addFloat  ("master_gain", "Gain", makeRange (-24.0f, 12.0f), -3.0f, "dB");

    //== Master tone / stereo width ==========================================
    addFloat ("master_tone", "Tone", makeRange (-1.0f, 1.0f), 0.0f);
    addFloat ("master_width", "Width", makeRange (0.0f, 2.0f), 1.0f);

    //== 3-band parametric EQ ================================================
    addBool  ("eq_bypass", "EQ Bypass", false);
    addFloat ("eq_low_freq",  "Low Freq",  makeRange (20.0f, 1000.0f, 120.0f), 120.0f);
    addFloat ("eq_low_gain",  "Low Gain",  makeRange (-18.0f, 18.0f), 1.5f, "dB");
    addFloat ("eq_mid_freq",  "Mid Freq",  makeRange (100.0f, 8000.0f, 1200.0f), 1200.0f);
    addFloat ("eq_mid_gain",  "Mid Gain",  makeRange (-18.0f, 18.0f), -1.0f, "dB");
    addFloat ("eq_mid_q",     "Mid Q",     makeRange (0.1f, 4.0f, 1.0f), 1.0f);
    addFloat ("eq_high_freq", "High Freq", makeRange (1000.0f, 16000.0f, 8000.0f), 8000.0f);
    addFloat ("eq_high_gain", "High Gain", makeRange (-18.0f, 18.0f), 2.0f, "dB");
    addFloat ("eq_mix",       "EQ Mix",    makeRange (0.0f, 1.0f), 1.0f);

    return layout;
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

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, 2 };

    chorus.prepare (spec);
    chorus.reset();

    delayLine.prepare (spec);
    delayLine.setMaximumDelayInSamples (juce::jmax (1, (int) (sampleRate * 2.5)));
    delayLine.reset();

    masterGainSmoothed.reset (sampleRate, 0.02);
    masterDriveSmoothed.reset (sampleRate, 0.02);

    // ~800 Hz split for the tilt tone control.
    toneCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 800.0f / (float) sampleRate);
    toneL = toneR = 0.0f;

    for (int ch = 0; ch < 2; ++ch)
    {
        eqLow[ch].reset();
        eqMid[ch].reset();
        eqHigh[ch].reset();
    }
    delayMixSmoothed.reset (sampleRate, 0.02);
    delayFeedbackSmoothed.reset (sampleRate, 0.02);
    delayTimeSmoothed.reset (sampleRate, 0.05);

    // Start every smoother at the value the host will hear on the first block.
    const auto paramValue = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    masterGainSmoothed.setCurrentAndTargetValue (
        juce::Decibels::decibelsToGain (paramValue ("master_gain")));
    masterDriveSmoothed.setCurrentAndTargetValue (paramValue ("master_drive"));
    delayMixSmoothed.setCurrentAndTargetValue (paramValue ("delay_mix"));
    delayFeedbackSmoothed.setCurrentAndTargetValue (paramValue ("delay_feedback"));
    delayTimeSmoothed.setCurrentAndTargetValue ((float) (sampleRate * 0.35));

    dampedL = dampedR = 0.0f;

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
    double bpm = 120.0;

    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
            if (auto hostBpm = position->getBpm())
                bpm = juce::jlimit (20.0, 300.0, *hostBpm);

    synth.setVoiceMode ((int) *apvts.getRawParameterValue ("voice_mode"));
    synth.setGlideOnlyOnLegato (*apvts.getRawParameterValue ("glide_legato") > 0.5f);

    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (auto* voice = dynamic_cast<SynthVoice*> (synth.getVoice (i)))
            voice->setTempo (bpm);

    //== Synth ================================================================
    synthBuffer.clear();

    synth.renderNextBlock (synthBuffer, mergedMidi, 0, numSamples);

    //== Chorus ===============================================================
    juce::dsp::AudioBlock<float> block (synthBuffer.getArrayOfWritePointers(), (size_t) 2, (size_t) numSamples);

    const float chorusMix = apvts.getRawParameterValue ("chorus_mix")->load();

    if (chorusMix > 0.001f)
    {
        chorus.setRate (apvts.getRawParameterValue ("chorus_rate")->load());
        chorus.setDepth (apvts.getRawParameterValue ("chorus_depth")->load());
        chorus.setCentreDelay (15.0f);
        chorus.setFeedback (0.0f);
        chorus.setMix (chorusMix);

        juce::dsp::ProcessContextReplacing<float> context (block);
        chorus.process (context);
    }

    //== Delay ================================================================
    const float delayMix = apvts.getRawParameterValue ("delay_mix")->load();
    const bool  delaySync = apvts.getRawParameterValue ("delay_sync")->load() > 0.5f;
    const float delayMs = apvts.getRawParameterValue ("delay_time")->load();
    const float feedback = apvts.getRawParameterValue ("delay_feedback")->load();
    const float damping = apvts.getRawParameterValue ("delay_damping")->load();

    float delaySeconds = (delayMs * 0.001f);

    if (delaySync)
    {
        const int divIndex = juce::jlimit (0, numDelayDivs - 1, (int) apvts.getRawParameterValue ("delay_div")->load());
        delaySeconds = (float) (delayDivBeats[divIndex] * 60.0 / bpm);
    }

    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;

    delayTimeSmoothed.setTargetValue (
        juce::jlimit (1.0f, (float) sr * 2.4f, delaySeconds * (float) sr));
    delayMixSmoothed.setTargetValue (delayMix);
    delayFeedbackSmoothed.setTargetValue (feedback);

    const float dampCutoff = 18000.0f * std::pow (0.015f, damping);
    delayDampingCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * dampCutoff / (float) sr);

    if (delayMix > 0.0001f || delayMixSmoothed.isSmoothing())
    {
        delayLine.setDelay (delayTimeSmoothed.getCurrentValue());

        auto* left  = synthBuffer.getWritePointer (0);
        auto* right = synthBuffer.getWritePointer (1);
        auto* leftRead  = synthBuffer.getReadPointer (0);
        auto* rightRead = synthBuffer.getReadPointer (1);
        juce::ignoreUnused (leftRead, rightRead);

        for (int i = 0; i < numSamples; ++i)
        {
            delayLine.setDelay (delayTimeSmoothed.getNextValue());

            const float inL = left[i];
            const float inR = right[i];

            const float wetL = delayLine.popSample (0);
            const float wetR = delayLine.popSample (1);

            dampedL += (wetL - dampedL) * delayDampingCoeff;
            dampedR += (wetR - dampedR) * delayDampingCoeff;

            const float fb = delayFeedbackSmoothed.getNextValue();

            // Ping-pong: each tap feeds the opposite side, so repeats bounce
            // left/right instead of stacking in the middle.
            const float in = (inL + inR) * 0.5f;
            delayLine.pushSample (0, in + dampedR * fb);
            delayLine.pushSample (1, dampedL * fb);

            const float mix = delayMixSmoothed.getNextValue();
            left[i]  = inL * (1.0f - mix) + dampedL * mix;
            right[i] = inR * (1.0f - mix) + dampedR * mix;
        }
    }

    //== Master drive / clip / gain ===========================================
    const float drive = apvts.getRawParameterValue ("master_drive")->load();
    const bool  clipOn = apvts.getRawParameterValue ("master_clip")->load() > 0.5f;
    const float gainDb = apvts.getRawParameterValue ("master_gain")->load();

    masterDriveSmoothed.setTargetValue (drive);
    masterGainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (gainDb));

    float peakL = 0.0f, peakR = 0.0f;

    auto* outL = numChannels > 0 ? buffer.getWritePointer (0) : nullptr;
    auto* outR = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;
    const auto* srcL = synthBuffer.getReadPointer (0);
    const auto* srcR = synthBuffer.getReadPointer (1);

    const float tone  = apvts.getRawParameterValue ("master_tone")->load();
    const float width = apvts.getRawParameterValue ("master_width")->load();

    //== 3-band EQ coefficients (block rate, no allocation) ==================
    const bool  eqActive = apvts.getRawParameterValue ("eq_bypass")->load() < 0.5f;
    const float eqMix    = apvts.getRawParameterValue ("eq_mix")->load();

    if (eqActive)
    {
        const double eqRate = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;

        const auto low  = smoove::dsp::Biquad::lowShelf (eqRate,
                              apvts.getRawParameterValue ("eq_low_freq")->load(),
                              apvts.getRawParameterValue ("eq_low_gain")->load());
        const auto mid  = smoove::dsp::Biquad::peak (eqRate,
                              apvts.getRawParameterValue ("eq_mid_freq")->load(),
                              apvts.getRawParameterValue ("eq_mid_q")->load(),
                              apvts.getRawParameterValue ("eq_mid_gain")->load());
        const auto high = smoove::dsp::Biquad::highShelf (eqRate,
                              apvts.getRawParameterValue ("eq_high_freq")->load(),
                              apvts.getRawParameterValue ("eq_high_gain")->load());

        for (int ch = 0; ch < 2; ++ch)
        {
            eqLow[ch].setCoefficients (low);
            eqMid[ch].setCoefficients (mid);
            eqHigh[ch].setCoefficients (high);
        }
    }
    else
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            eqLow[ch].reset();
            eqMid[ch].reset();
            eqHigh[ch].reset();
        }
    }

    for (int i = 0; i < numSamples; ++i)
    {
        const float driveAmount = masterDriveSmoothed.getNextValue();
        const float gain = masterGainSmoothed.getNextValue();

        float l = srcL[i];
        float r = srcR[i];

        //== 3-band EQ =======================================================
        if (eqActive)
        {
            const float wetL = eqHigh[0].process (eqMid[0].process (eqLow[0].process (l)));
            const float wetR = eqHigh[1].process (eqMid[1].process (eqLow[1].process (r)));

            l += (wetL - l) * eqMix;
            r += (wetR - r) * eqMix;
        }

        //== Stereo width (M/S) then tilt tone ================================

        const float mid  = (l + r) * 0.5f;
        const float side = (l - r) * 0.5f * width;

        l = mid + side;
        r = mid - side;

        toneL += (l - toneL) * toneCoeff;
        toneR += (r - toneR) * toneCoeff;

        l = toneL * (1.0f - tone) + (l - toneL) * (1.0f + tone);
        r = toneR * (1.0f - tone) + (r - toneR) * (1.0f + tone);

        for (int ch = 0; ch < 2; ++ch)
        {
            float sample = ch == 0 ? l : r;

            if (driveAmount > 0.0001f)
                sample = std::tanh (sample * (1.0f + driveAmount * 6.0f)) / (1.0f + driveAmount * 2.0f);

            if (clipOn)
                sample = std::tanh (sample);

            sample *= gain;

            if (! std::isfinite (sample))
                sample = 0.0f;

            if (ch == 0)
            {
                if (outL != nullptr) outL[i] = sample;
                peakL = juce::jmax (peakL, std::abs (sample));
            }
            else
            {
                if (outR != nullptr) outR[i] = sample;
                peakR = juce::jmax (peakR, std::abs (sample));
            }
        }
    }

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
}

const juce::String FMSynthAudioProcessor::getProgramName (int index)
{
    return presetManager.getPresetName (index);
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
