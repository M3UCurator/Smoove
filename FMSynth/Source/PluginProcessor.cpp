#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FxParameters.h"
#include "SmooveModMatrix.h"
#include "SmooveTempoSync.h"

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
    addFloat ("fm_2to1", "FM 2 > 1", makeRange (0.0f, 1.0f), 0.0f);
    addFloat ("fm_3to2", "FM 3 > 2", makeRange (0.0f, 1.0f), 0.0f);
    addFloat ("fm_3to1", "FM 3 > 1", makeRange (0.0f, 1.0f), 0.0f);
    addFloat ("fm_env_depth", "FM Env Depth", makeRange (0.0f, 1.0f), 0.0f);

    //== Unison ===============================================================
    layout.add (std::make_unique<juce::AudioParameterChoice> (pid ("unison_voices"), "Unison Voices",
               juce::StringArray { "0", "1", "2", "3", "4", "5", "6", "7", "8" }, 1));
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
    addFloat ("mod_dest_amt", "Mod Env Amount", makeRange (-1.0f, 1.0f), 0.0f);

    //== 4-row modulation matrix =============================================
    // Source/destination labels come from SmooveModMatrix.h so the APVTS choice
    // order and the editor's combo boxes can never drift apart.
    {
        const auto sources = smoove::dsp::modSourceNames();
        const auto dests   = smoove::dsp::modDestinationNames();

        for (int i = 1; i <= 4; ++i)
        {
            const auto suffix = juce::String (i);
            addChoice (("modSrc" + suffix).toRawUTF8(), "Mod Source " + suffix, sources, 0);
            addChoice (("modDest" + suffix).toRawUTF8(), "Mod Dest " + suffix, dests, 0);
            addFloat  (("modDepth" + suffix).toRawUTF8(), "Mod Depth " + suffix,
                       makeRange (-1.0f, 1.0f), 0.0f);
        }
    }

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

    //== Tuning ===============================================================
    addFloat  ("a4_tuning", "A4 Reference", makeRange (415.0f, 466.0f), 440.0f, "Hz");

        //== Master tone / stereo width ==========================================
    addFloat ("master_tone", "Tone", makeRange (-1.0f, 1.0f), 0.0f);
    addFloat ("master_width", "Width", makeRange (0.0f, 2.0f), 1.0f);

    //== FX rack: chorus, EQ, delay, saturation and the master limiter =======
    smoove::params::addFxParameters (layout);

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

    for (auto& voice : chorusVoices)
    {
        voice.left.prepare (spec);
        voice.left.setMaximumDelayInSamples (juce::jmax (1, (int) (sampleRate * 0.06)));
        voice.left.reset();
        voice.right.prepare (spec);
        voice.right.setMaximumDelayInSamples (juce::jmax (1, (int) (sampleRate * 0.06)));
        voice.right.reset();
    }

    chorusPhase = 0.0f;
    chorusHpState[0] = chorusHpState[1] = 0.0f;

    delayLine.prepare (spec);
    delayLine.setMaximumDelayInSamples (juce::jmax (1, (int) (sampleRate * 2.5)));
    delayLine.reset();

    for (int ch = 0; ch < 2; ++ch)
    {
        satDc[ch] = 0.0f;
        satToneState[ch] = 0.0f;
        satPostState[ch] = 0.0f;
    }

    limiterGain = 1.0f;

    masterGainSmoothed.reset (sampleRate, 0.02);
    masterMixSmoothed.reset (sampleRate, 0.02);
    satMixSmoothed.reset (sampleRate, 0.02);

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
        juce::Decibels::decibelsToGain (paramValue ("masterGain")));
    masterMixSmoothed.setCurrentAndTargetValue (paramValue ("masterMix"));
    satMixSmoothed.setCurrentAndTargetValue (paramValue ("satMix"));
    delayMixSmoothed.setCurrentAndTargetValue (paramValue ("delayMix"));
    delayFeedbackSmoothed.setCurrentAndTargetValue (paramValue ("delayFeedback"));
    delayTimeSmoothed.setCurrentAndTargetValue ((float) (sampleRate * 0.25));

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

    //== Chorus (multi-voice, low-cut wet path) ==============================
    const auto param = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;

    {
        const float rate   = param ("chorusRate");
        const float depth  = param ("chorusDepth");
        const float mix    = juce::jlimit (0.0f, 1.0f, param ("chorusMix") + fxMixMod);
        // 0 = Off, 1 = 2 voices, 2 = 3 voices, 3 = 4 voices.
        const int voicesIndex = juce::jlimit (0, 3, (int) param ("chorusVoices"));
        const int   voices = (voicesIndex == 0) ? 0 : (voicesIndex + 1);
        const float spread = param ("chorusSpread");
        const float feedback = juce::jlimit (0.0f, 0.35f, param ("chorusFeedback"));
        const float lowCut = param ("chorusLowCut");

        if (voices > 0 && mix > 0.0001f)
        {
            chorusHpCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * lowCut / (float) sr);

            const float centreSamples = 0.012f * (float) sr;
            const float depthSamples  = depth * 0.0045f * (float) sr;
            const float norm = 1.0f / (float) voices;
            const float phaseInc = rate / (float) sr;

            auto* left  = synthBuffer.getWritePointer (0);
            auto* right = synthBuffer.getWritePointer (1);

            for (int i = 0; i < numSamples; ++i)
            {
                chorusPhase += phaseInc;
                if (chorusPhase >= 1.0f)
                    chorusPhase -= 1.0f;

                float wetL = 0.0f, wetR = 0.0f;

                for (int v = 0; v < voices; ++v)
                {
                    const float phase  = chorusPhase + (float) v / (float) voices;
                    const float angleL = juce::MathConstants<float>::twoPi * phase;
                    const float angleR = angleL + spread * juce::MathConstants<float>::halfPi;

                    auto& vl = chorusVoices[v].left;
                    auto& vr = chorusVoices[v].right;

                    const float dL = juce::jlimit (1.0f, (float) vl.getMaximumDelayInSamples() - 1.0f,
                                                   centreSamples + std::sin (angleL) * depthSamples);
                    const float dR = juce::jlimit (1.0f, (float) vr.getMaximumDelayInSamples() - 1.0f,
                                                   centreSamples + std::sin (angleR) * depthSamples);
                    vl.setDelay (dL);
                    vr.setDelay (dR);

                    wetL += vl.popSample (0);
                    wetR += vr.popSample (1);
                }

                wetL *= norm;
                wetR *= norm;

                // Low cut on the wet path only, so the dry signal stays intact.
                chorusHpState[0] += (wetL - chorusHpState[0]) * chorusHpCoeff;
                chorusHpState[1] += (wetR - chorusHpState[1]) * chorusHpCoeff;
                wetL -= chorusHpState[0];
                wetR -= chorusHpState[1];

                for (int v = 0; v < voices; ++v)
                {
                    chorusVoices[v].left.pushSample (0, left[i] + std::tanh (wetL * feedback));
                    chorusVoices[v].right.pushSample (1, right[i] + std::tanh (wetR * feedback));
                }

                left[i]  += (wetL - left[i])  * mix;
                right[i] += (wetR - right[i]) * mix;
            }
        }
    }

    //== Tempo-synced delay ==================================================
    {
        const float delayMix = juce::jlimit (0.0f, 1.0f, param ("delayMix") + fxMixMod);
        const bool  sync     = param ("delaySync") > 0.5f;
        const float feedback = param ("delayFeedback");
        const float damping  = param ("delayDamping");
        const bool  pingPong = param ("delayPingPong") > 0.5f;
        const float width    = param ("delayWidth");
        const bool  bypass   = param ("delayBypass") > 0.5f;

        // "1/1", "1/2", "1/4", "1/4D", "1/8", "1/8D", "1/8T", "1/16" in beats.
        static const float divisionBeats[] = { 4.0f, 2.0f, 1.0f, 1.5f, 0.5f, 0.75f, 1.0f / 3.0f, 0.25f };
        const int divIndex = juce::jlimit (0, 7, (int) param ("delayDiv"));

        const float delaySeconds = sync ? divisionBeats[divIndex] * 60.0f / (float) bpm
                                        : param ("delayTime");

        delayTimeSmoothed.setTargetValue (
            juce::jlimit (1.0f, (float) sr * 2.4f, delaySeconds * (float) sr));
        delayMixSmoothed.setTargetValue (delayMix);
        delayFeedbackSmoothed.setTargetValue (juce::jlimit (0.0f, 0.7f, feedback));

        const float dampCutoff = 18000.0f * std::pow (0.015f, damping);
        delayDampingCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * dampCutoff / (float) sr);

        if (! bypass && (delayMix > 0.0001f || delayMixSmoothed.isSmoothing()))
        {
            auto* left  = synthBuffer.getWritePointer (0);
            auto* right = synthBuffer.getWritePointer (1);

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

                if (pingPong)
                {
                    // Each tap feeds the other side, so the repeats bounce.
                    delayLine.pushSample (0, inL + std::tanh (dampedR * fb));
                    delayLine.pushSample (1, inR + std::tanh (dampedL * fb));
                }
                else
                {
                    delayLine.pushSample (0, inL + std::tanh (dampedL * fb));
                    delayLine.pushSample (1, inR + std::tanh (dampedR * fb));
                }

                const float midWet  = (dampedL + dampedR) * 0.5f;
                const float sideWet = (dampedL - dampedR) * 0.5f * width;

                const float outL = midWet + sideWet;
                const float outR = midWet - sideWet;

                const float mix = delayMixSmoothed.getNextValue();
                left[i]  = inL * (1.0f - mix) + outL * mix;
                right[i] = inR * (1.0f - mix) + outR * mix;
            }
        }
    }

    //== Saturation stage coefficients =======================================
    // 0 = Off, 1 = Soft Tube, 2 = Warm Tape, 3 = Hard Clip.
    const int   satType     = juce::jlimit (0, 3, (int) param ("satType"));
    const float satDrive    = param ("satDrive");
    const float satTone     = param ("satTone");
    const float satBias     = param ("satBias");
    const int   postFilter  = juce::jlimit (0, 3, (int) param ("satPostFilter"));
    const float satPreGain  = 1.0f + satDrive * 3.0f;
    const float satBiasAmt  = satBias * satDrive;
    const bool  satActive   = satType > 0 && satDrive > 0.0005f;

    satDcCoeff   = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 12.0f / (float) sr);
    satToneCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 1200.0f / (float) sr);

    static const float postCutoffs[] = { 20000.0f, 16000.0f, 12000.0f, 8000.0f };
    satPostCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * postCutoffs[postFilter] / (float) sr);

    satMixSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, param ("satMix") + fxMixMod));

    //== Master output =======================================================
    const float gainDb     = param ("masterGain");
    const bool  clipOn     = param ("masterClip") > 0.5f;
    const float ceilingLin = juce::Decibels::decibelsToGain (param ("masterCeiling"));
    const float releaseSec = juce::jmax (0.01f, param ("masterRelease"));
    const float masterMix  = param ("masterMix");
    const float tone       = param ("master_tone");
    const float width      = param ("master_width");

    masterGainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (gainDb));
    masterMixSmoothed.setTargetValue (masterMix);

    const float limiterReleaseCoeff = std::exp (-1.0f / (releaseSec * (float) sr));

    //== 3-band EQ coefficients (block rate, no allocation) ==================
    const bool  eqActive = param ("eqBypass") < 0.5f;
    const float eqMix    = param ("eqMix");

    if (eqActive)
    {
        const double eqRate = sr;

        const auto low  = smoove::dsp::Biquad::lowShelf (eqRate, param ("eqLowFreq"), param ("eqLowGain"));
        const auto mid  = smoove::dsp::Biquad::peak (eqRate, param ("eqMidFreq"),
                                                     param ("eqMidQ"), param ("eqMidGain"));
        const auto high = smoove::dsp::Biquad::highShelf (eqRate, param ("eqHighFreq"), param ("eqHighGain"));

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

    float peakL = 0.0f, peakR = 0.0f;

    auto* outLeft  = numChannels > 0 ? buffer.getWritePointer (0) : nullptr;
    auto* outRight = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;
    const auto* srcL = synthBuffer.getReadPointer (0);
    const auto* srcR = synthBuffer.getReadPointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        const float gain  = masterGainSmoothed.getNextValue();
        const float mix   = masterMixSmoothed.getNextValue();
        const float blend = satMixSmoothed.getNextValue();

        const float dryL = srcL[i];
        const float dryR = srcR[i];

        float l = dryL;
        float r = dryR;

        //== Saturation (bypassed at zero drive) =============================
        if (satActive)
        {
            float sl = l * satPreGain + satBiasAmt;
            float sr2 = r * satPreGain + satBiasAmt;

            if (satType == 1)
            {
                sl  = std::tanh (sl * 1.4f);
                sr2 = std::tanh (sr2 * 1.4f);
            }
            else if (satType == 2)
            {
                sl  = sl  / (1.0f + std::abs (sl));
                sr2 = sr2 / (1.0f + std::abs (sr2));
            }
            else
            {
                sl  = juce::jlimit (-1.0f, 1.0f, sl);
                sr2 = juce::jlimit (-1.0f, 1.0f, sr2);
            }

            // Remove the DC the bias offset introduced.
            satDc[0] += (sl  - satDc[0]) * satDcCoeff;
            satDc[1] += (sr2 - satDc[1]) * satDcCoeff;
            sl  -= satDc[0];
            sr2 -= satDc[1];

            // Tilt: 0 = dark, 1 = bright.
            satToneState[0] += (sl  - satToneState[0]) * satToneCoeff;
            satToneState[1] += (sr2 - satToneState[1]) * satToneCoeff;

            sl  = satToneState[0] * (1.0f - satTone) + (sl  - satToneState[0]) * satTone;
            sr2 = satToneState[1] * (1.0f - satTone) + (sr2 - satToneState[1]) * satTone;

            satPostState[0] += (sl  - satPostState[0]) * satPostCoeff;
            satPostState[1] += (sr2 - satPostState[1]) * satPostCoeff;

            l += (satPostState[0] - l) * blend;
            r += (satPostState[1] - r) * blend;
        }
        else
        {
            // Keep the saturation state from drifting while the stage is off.
            satDc[0] = satDc[1] = 0.0f;
            satToneState[0] = satToneState[1] = 0.0f;
            satPostState[0] = satPostState[1] = 0.0f;
        }

        //== 3-band EQ =======================================================
        if (eqActive)
        {
            const float wetL = eqHigh[0].process (eqMid[0].process (eqLow[0].process (l)));
            const float wetR = eqHigh[1].process (eqMid[1].process (eqLow[1].process (r)));

            l += (wetL - l) * eqMix;
            r += (wetR - r) * eqMix;
        }

        //== Stereo width (M/S) then tilt tone ===============================
        const float mid  = (l + r) * 0.5f;
        const float side = (l - r) * 0.5f * width;

        l = mid + side;
        r = mid - side;

        toneL += (l - toneL) * toneCoeff;
        toneR += (r - toneR) * toneCoeff;

        l = toneL * (1.0f - tone) + (l - toneL) * (1.0f + tone);
        r = toneR * (1.0f - tone) + (r - toneR) * (1.0f + tone);

        //== Master gain, limiter and clip ===================================
        const float masterDryL = l;
        const float masterDryR = r;
        float mixL = l * gain;
        float mixR = r * gain;

        const float peak = juce::jmax (std::abs (mixL), std::abs (mixR));
        const float required = (peak > ceilingLin && peak > 0.0f) ? ceilingLin / peak : 1.0f;

        if (required < limiterGain)
            limiterGain = required;                      // instant attack
        else
            limiterGain = required + (limiterGain - required) * limiterReleaseCoeff;

        mixL *= limiterGain;
        mixR *= limiterGain;

        if (clipOn)
        {
            // Soft clip instead of a hard wall, to avoid the harsh edge.
            mixL = std::tanh (mixL / juce::jmax (0.0001f, ceilingLin)) * ceilingLin;
            mixR = std::tanh (mixR / juce::jmax (0.0001f, ceilingLin)) * ceilingLin;
        }

        // Master dry/wet, so the limiter can be blended in.
        mixL = masterDryL + (mixL - masterDryL) * mix;
        mixR = masterDryR + (mixR - masterDryR) * mix;

        // Final safety soft clip so nothing downstream ever clips hard.
        mixL = std::tanh (mixL);
        mixR = std::tanh (mixR);

        if (! std::isfinite (mixL)) mixL = 0.0f;
        if (! std::isfinite (mixR)) mixR = 0.0f;

        if (outLeft != nullptr)
        {
            outLeft[i] = mixL;
            peakL = juce::jmax (peakL, std::abs (mixL));
        }

        if (outRight != nullptr)
        {
            outRight[i] = mixR;
            peakR = juce::jmax (peakR, std::abs (mixR));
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
