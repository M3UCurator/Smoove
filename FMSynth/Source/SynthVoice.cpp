#include "SynthVoice.h"

namespace
{
    constexpr float minCutoffHz = 20.0f;
    constexpr float maxFmCycles = 4.0f;          // upper clamp for the phase modulation depth
    constexpr float fmDepthScale = 2.0f;         // 0..1 knob -> 0..2 cycles of phase modulation
    constexpr float filterEnvOctaves = 3.0f;     // filter env movement at full amount
    constexpr float lfoFilterOctaves = 3.0f;     // LFO -> cutoff movement at full amount

    const float lfoDivBeats[] = { 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 1.0f / 3.0f, 0.75f, 1.0f / 6.0f, 0.375f };
    constexpr int numLfoDivs = 9;
}

//==============================================================================
void SynthVoice::cacheParameters (juce::AudioProcessorValueTreeState& apvts)
{
    auto p = [&apvts] (const char* id) { return apvts.getRawParameterValue (id); };

    for (int i = 0; i < 3; ++i)
    {
        const auto suffix = juce::String (i + 1);
        params.oscWave[i]  = p (("osc" + suffix + "_wave").toRawUTF8());
        params.oscRatio[i] = p (("osc" + suffix + "_ratio").toRawUTF8());
        params.oscFine[i]  = p (("osc" + suffix + "_fine").toRawUTF8());
        params.oscLevel[i] = p (("osc" + suffix + "_level").toRawUTF8());
        params.oscSub[i]   = p (("osc" + suffix + "_sub").toRawUTF8());
        params.oscNoise[i] = p (("osc" + suffix + "_noise").toRawUTF8());
    }

    params.oscSync    = p ("osc_sync");
    params.pulseWidth = p ("pulse_width");

    params.fm21         = p ("fm_2to1");
    params.fm32         = p ("fm_3to2");
    params.fm31         = p ("fm_3to1");
    params.fmEnvDepth   = p ("fm_env_depth");
    params.unisonVoices = p ("unison_voices");
    params.unisonDetune = p ("unison_detune");
    params.unisonSpread = p ("unison_spread");
    params.filterType   = p ("filter_type");
    params.filterCutoff = p ("filter_cutoff");
    params.filterRes    = p ("filter_res");
    params.filterEnvAmt = p ("filter_env_amt");
    params.filterKeyTrack = p ("filter_key_track");
    params.lfoWave      = p ("lfo_wave");
    params.lfoSync      = p ("lfo_sync");
    params.lfoRetrig    = p ("lfo_retrig");
    params.lfoRate      = p ("lfo_rate");
    params.lfoDiv       = p ("lfo_div");
    params.lfoFilterAmt = p ("lfo_filter_amt");
    params.lfoPitchAmt  = p ("lfo_pitch_amt");
    params.lfoFmAmt     = p ("lfo_fm_amt");
    params.ampAttack    = p ("amp_attack");
    params.ampDecay     = p ("amp_decay");
    params.ampSustain   = p ("amp_sustain");
    params.ampRelease   = p ("amp_release");
    params.modAttack    = p ("mod_attack");
    params.modDecay     = p ("mod_decay");
    params.modSustain   = p ("mod_sustain");
    params.modRelease   = p ("mod_release");
    params.velSens      = p ("vel_sens");
    params.glideTime    = p ("glide_time");
    params.modDest      = p ("mod_dest");
    params.modDestAmt   = p ("mod_dest_amt");
    params.a4Tuning     = p ("a4_tuning");

    modMatrix.cacheParameters (apvts);
}

void SynthVoice::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;

    ampEnv.setSampleRate (sampleRate);
    modEnv.setSampleRate (sampleRate);
    cutoffSmoothed.reset (sampleRate, 0.005);
    lfo.prepare (sampleRate);

    juce::dsp::ProcessSpec spec { sampleRate, 512, 2 };
    filterStage1.prepare (spec);
    filterStage2.prepare (spec);

    const int maxCombDelay = juce::jmax (1, (int) (sampleRate * 0.06));
    combL.prepare (spec);
    combL.setMaximumDelayInSamples (maxCombDelay);
    combR.prepare (spec);
    combR.setMaximumDelayInSamples (maxCombDelay);

    resetFilters();

    for (int osc = 0; osc < 3; ++osc)
        for (int u = 0; u < maxUnison; ++u)
            oscPhase[osc][u] = (float) (u * 0.37 + osc * 0.21);
}

void SynthVoice::setCurrentPlaybackSampleRate (double newRate)
{
    if (newRate > 0.0 && newRate != sampleRate)
        prepare (newRate);
}

void SynthVoice::resetFilters()
{
    filterStage1.reset();
    filterStage2.reset();
    notchL.reset();
    notchR.reset();
    combL.reset();
    combR.reset();
}

void SynthVoice::randomiseOscPhases()
{
    // Decorrelated phases stop stacked unison voices from adding up as one
    // loud, phase-coherent copy of the same oscillator.
    for (int osc = 0; osc < 3; ++osc)
        for (int u = 0; u < maxUnison; ++u)
        {
            oscPhase[osc][u] = random.nextFloat();
            subPhase[osc][u] = random.nextFloat();
        }
}

void SynthVoice::updateEnvelopeParameters()
{
    if (params.ampAttack == nullptr || params.ampDecay == nullptr
        || params.ampSustain == nullptr || params.ampRelease == nullptr
        || params.modAttack == nullptr || params.modDecay == nullptr
        || params.modSustain == nullptr || params.modRelease == nullptr)
        return;

    ampEnv.setParameters ({ params.ampAttack->load(),  params.ampDecay->load(),
                            params.ampSustain->load(), params.ampRelease->load() });
    modEnv.setParameters ({ params.modAttack->load(),  params.modDecay->load(),
                            params.modSustain->load(), params.modRelease->load() });
}

void SynthVoice::computeGlideCoefficient()
{
    if (params.glideTime == nullptr || params.glideTime->load() <= 0.5f)
    {
        glideCoefficient = 1.0f;
        return;
    }

    const double seconds = juce::jmax (0.001, params.glideTime->load() * 0.001);
    glideCoefficient = (float) (1.0 - std::exp (-1.0 / (seconds * sampleRate)));
}

//==============================================================================
bool SynthVoice::canPlaySound (juce::SynthesiserSound* sound)
{
    return dynamic_cast<SynthSound*> (sound) != nullptr;
}

void SynthVoice::startNote (int midiNoteNumber, float velocity,
                            juce::SynthesiserSound*, int currentPitchWheelPosition)
{
    if (params.glideTime == nullptr)
        return;

    currentNote   = midiNoteNumber;
    noteVelocity  = velocity;
    pitchWheelValue = currentPitchWheelPosition;

    const float velSens = ((params.velSens != nullptr) ? params.velSens->load() : 40.0f) * 0.01f;
    velocityGain = juce::jlimit (0.0f, 2.0f, (1.0f - velSens) + velSens * velocity);

    targetFreq  = juce::MidiMessage::getMidiNoteInHertz (midiNoteNumber);
    currentFreq = targetFreq;
    glideActive = false;

    updateEnvelopeParameters();

    // Snap the cutoff to the current value so the first block does not start
    // the low-pass at 0 Hz (which would mute the new voice).
    if (params.filterCutoff != nullptr)
        cutoffSmoothed.setCurrentAndTargetValue (
            juce::jlimit (minCutoffHz, 20000.0f, params.filterCutoff->load()));

    ampEnv.reset();
    modEnv.reset();
    ampEnv.noteOn();
    modEnv.noteOn();
    resetFilters();
    randomiseOscPhases();

    driftPhase = random.nextFloat();
    driftRateHz = 0.05f + random.nextFloat() * 0.10f;
    driftOffsetCents = random.nextFloat() * 2.0f - 1.0f;

    if (params.lfoRetrig != nullptr && params.lfoRetrig->load() > 0.5f)
        lfo.reset();
}

void SynthVoice::stopNote (float, bool allowTailOff)
{
    if (allowTailOff)
    {
        ampEnv.noteOff();
        modEnv.noteOff();
    }
    else
    {
        ampEnv.reset();
        modEnv.reset();
        clearCurrentNote();
    }
}

void SynthVoice::legatoTo (int newNote, float velocity, bool retrigger, bool glide)
{
    if (params.glideTime == nullptr)
        return;

    currentNote = newNote;
    targetFreq  = juce::MidiMessage::getMidiNoteInHertz (newNote);

    if (velocity > 0.0f)
    {
        noteVelocity = velocity;
        const float velSens = ((params.velSens != nullptr) ? params.velSens->load() : 40.0f) * 0.01f;
        velocityGain = juce::jlimit (0.0f, 2.0f, (1.0f - velSens) + velSens * velocity);
    }

    if (glide && params.glideTime->load() > 0.5f)
        glideActive = true;
    else
    {
        currentFreq = targetFreq;
        glideActive = false;
    }

    if (retrigger)
    {
        ampEnv.reset();
        modEnv.reset();
        ampEnv.noteOn();
        modEnv.noteOn();
        resetFilters();
        randomiseOscPhases();
    }
}

void SynthVoice::pitchWheelMoved (int newValue)
{
    pitchWheelValue = newValue;
}

void SynthVoice::controllerMoved (int controllerNumber, int newValue)
{
    if (controllerNumber == 1)
        modWheel = juce::jlimit (0.0f, 1.0f, newValue / 127.0f);
}

//==============================================================================
void SynthVoice::renderNextBlock (juce::AudioBuffer<float>& outputBuffer, int startSample, int numSamples)
{
    if (! isVoiceActive() || currentNote < 0 || params.oscWave[0] == nullptr
        || params.oscWave[1] == nullptr || params.oscWave[2] == nullptr
        || params.a4Tuning == nullptr || numSamples <= 0)
        return;

    const int numChannels = outputBuffer.getNumChannels();

    if (numChannels < 1 || startSample < 0
        || startSample + numSamples > outputBuffer.getNumSamples())
        return;

    const bool stereo = numChannels > 1;
    float* left  = outputBuffer.getWritePointer (0, startSample);
    float* right = stereo ? outputBuffer.getWritePointer (1, startSample) : nullptr;

    //== per-block parameter snapshot ==========================================
    const int   wave[3]   = { (int) params.oscWave[0]->load(), (int) params.oscWave[1]->load(), (int) params.oscWave[2]->load() };
    const float level[3]  = { (params.oscLevel[0] != nullptr) ? params.oscLevel[0]->load() : 1.0f,
                              (params.oscLevel[1] != nullptr) ? params.oscLevel[1]->load() : 0.0f,
                              (params.oscLevel[2] != nullptr) ? params.oscLevel[2]->load() : 0.0f };
    float       ratio[3]  = { (params.oscRatio[0] != nullptr) ? params.oscRatio[0]->load() : 1.0f,
                              (params.oscRatio[1] != nullptr) ? params.oscRatio[1]->load() : 2.0f,
                              (params.oscRatio[2] != nullptr) ? params.oscRatio[2]->load() : 3.0f };
    const float subLevel[3]   = { (params.oscSub[0] != nullptr) ? params.oscSub[0]->load() : 0.0f,
                                  (params.oscSub[1] != nullptr) ? params.oscSub[1]->load() : 0.0f,
                                  (params.oscSub[2] != nullptr) ? params.oscSub[2]->load() : 0.0f };
    const float noiseLevel[3] = { (params.oscNoise[0] != nullptr) ? params.oscNoise[0]->load() : 0.0f,
                                  (params.oscNoise[1] != nullptr) ? params.oscNoise[1]->load() : 0.0f,
                                  (params.oscNoise[2] != nullptr) ? params.oscNoise[2]->load() : 0.0f };
    const float noiseTotal    = juce::jlimit (0.0f, 1.0f, noiseLevel[0] + noiseLevel[1] + noiseLevel[2]);

    for (int i = 0; i < 3; ++i)
    {
        ratio[i] = juce::jmax (0.001f, ratio[i]);
        const float fineCents = (params.oscFine[i] != nullptr) ? params.oscFine[i]->load() : 0.0f;
        oscFineRatio[i] = std::exp2 (fineCents / 1200.0f);
    }

    // Global A4 reference: every oscillator tracks the tuning ratio.
    const double tuningRatio = (double) params.a4Tuning->load() / 440.0; // guarded above

    const float fm21Base = (params.fm21 != nullptr) ? params.fm21->load() : 0.0f;
    const float fm32Base = (params.fm32 != nullptr) ? params.fm32->load() : 0.0f;
    const float fm31Base = (params.fm31 != nullptr) ? params.fm31->load() : 0.0f;
    const float fmEnvAmt = (params.fmEnvDepth != nullptr) ? params.fmEnvDepth->load() : 0.0f;

    const int   unisonCount = juce::jlimit (1, maxUnison, (params.unisonVoices != nullptr) ? (int) params.unisonVoices->load() : 1);
    const float spread      = (params.unisonSpread != nullptr) ? params.unisonSpread->load() : 0.5f;

    // Detune is part of the control-rate modulation update below, so MOD ENV /
    // LFO / velocity reach it instead of a block-start snapshot.
    const float baseDetuneCents = (params.unisonDetune != nullptr) ? params.unisonDetune->load() : 12.0f;
    float tPerVoice[maxUnison] {};

    for (int u = 0; u < maxUnison; ++u)
    {
        const float t = unisonCount > 1 ? (2.0f * (float) u / (float) (unisonCount - 1) - 1.0f) : 0.0f;
        tPerVoice[u] = t;
        unisonRatio[u] = std::exp2 (baseDetuneCents * t / 1200.0f);

        const float pan   = juce::jlimit (-1.0f, 1.0f, t * spread);
        const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        unisonPanL[u] = std::cos (angle);
        unisonPanR[u] = std::sin (angle);
    }

    const float unisonGain = 1.0f / std::sqrt ((float) unisonCount);
    const bool oscSync = (params.oscSync != nullptr) && params.oscSync->load() > 0.5f;
    const float pulseWidth = juce::jlimit (0.05f, 0.95f,
        (params.pulseWidth != nullptr) ? params.pulseWidth->load() : 0.5f);

    //== filter ===============================================================
    const int   filterTypeIndex = juce::jlimit (0, 5, (params.filterType != nullptr) ? (int) params.filterType->load() : 0);
    const bool  lp24       = filterTypeIndex == 1;
    const bool  notch      = filterTypeIndex == 4;
    const bool  comb       = filterTypeIndex == 5;
    const float cutoffBase = (params.filterCutoff != nullptr) ? params.filterCutoff->load() : 8000.0f;
    const float resonance  = juce::jlimit (0.0f, 0.98f, (params.filterRes != nullptr) ? params.filterRes->load() : 0.15f);

    if (filterTypeIndex != lastFilterType)
    {
        resetFilters();
        lastFilterType = filterTypeIndex;
    }

    // Soft playing also opens the filter less, which makes velocity expressive.
    const float velSens = ((params.velSens != nullptr) ? params.velSens->load() : 40.0f) * 0.01f;
    const float velEnvScale = 1.0f + (noteVelocity - 1.0f) * velSens;
    const float velocityCutoffOctaves = (noteVelocity - 1.0f) * velSens * 3.0f;
    const float filterEnvAmt   = ((params.filterEnvAmt != nullptr) ? params.filterEnvAmt->load() : 0.0f) * velEnvScale;
    const float keyTrack       = (params.filterKeyTrack != nullptr) ? params.filterKeyTrack->load() : 0.0f;
    // 100% tracking moves the cutoff one octave per played octave, with C4 fixed.
    const float keyTrackOctaves = keyTrack * ((float) currentNote - 60.0f) / 12.0f;
    const float lfoFilterAmt   = (params.lfoFilterAmt != nullptr) ? params.lfoFilterAmt->load() : 0.0f;
    const int   modDestIndex   = juce::jlimit (0, 3, (params.modDest != nullptr) ? (int) params.modDest->load() : 0);
    const float modDestAmt     = (params.modDestAmt != nullptr) ? params.modDestAmt->load() : 0.0f;
    const float filterMaxHz    = (float) juce::jmin (sampleRate * 0.45, 20000.0);

    if (! notch && ! comb)
    {
        juce::dsp::StateVariableTPTFilterType type = juce::dsp::StateVariableTPTFilterType::lowpass;

        if (filterTypeIndex == 2)      type = juce::dsp::StateVariableTPTFilterType::bandpass;
        else if (filterTypeIndex == 3) type = juce::dsp::StateVariableTPTFilterType::highpass;

        filterStage1.setType (type);
        filterStage2.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        filterStage1.setResonance (resonance);
        filterStage2.setResonance (resonance);
    }

    //== LFO (free-running or host-synced, with BPM fallback) ==================
    lfo.setWaveform ((params.lfoWave != nullptr) ? (int) params.lfoWave->load() : 0);
    lfo.setSync ((params.lfoSync != nullptr) ? (params.lfoSync->load() > 0.5f) : false);
    lfo.setFreeRateHz ((params.lfoRate != nullptr) ? params.lfoRate->load() : 5.0f);
    lfo.setTempoBpm (tempoBpm);

    {
        const int divIndex = juce::jlimit (0, numLfoDivs - 1,
            (params.lfoDiv != nullptr) ? (int) params.lfoDiv->load() : 2);
        lfo.setDivisionBeats (lfoDivBeats[divIndex]);
    }

    const float lfoPitchAmt = (params.lfoPitchAmt != nullptr) ? params.lfoPitchAmt->load() : 0.0f;
    const float lfoFmAmt    = (params.lfoFmAmt != nullptr) ? params.lfoFmAmt->load() : 0.0f;

    //== performance ==========================================================
    const float bendSemitones = ((float) pitchWheelValue - 8192.0f) / 8192.0f * 2.0f;
    const float vibratoDepth  = lfoPitchAmt * 2.0f + modWheel * 0.5f;

    updateEnvelopeParameters();
    computeGlideCoefficient();

    cutoffSmoothed.setTargetValue (cutoffBase);

    // Control-rate state, refreshed every controlInterval samples so the
    // per-sample path is free of exp2/tanh work.
    constexpr int controlInterval = 16;
    float oscPitchRatioHeld[3] { 1.0f, 1.0f, 1.0f };
    float driveGainHeld  = 1.0f;
    bool  driveActive    = false;
    float levelModHeld   = 1.0f;
    float cutoffOctHeld  = 0.0f;
    float resModHeld     = 0.0f;
    float filterResHeld  = resonance;
    float fm21ScaleHeld  = 1.0f;
    float pitchRatioHeld = 1.0f;

    //== sample loop ==========================================================
    for (int i = 0; i < numSamples; ++i)
    {
        if (glideActive)
        {
            currentFreq += (targetFreq - currentFreq) * glideCoefficient;

            if (std::abs (targetFreq - currentFreq) < 0.05)
            {
                currentFreq = targetFreq;
                glideActive = false;
            }
        }

        const float lfoValue = lfo.nextSample();
        const float lfoDepth = 1.0f + lfoValue * lfoFmAmt;

        const float modValue = modEnv.getNextSample();
        const float ampValue = ampEnv.getNextSample();
        const float modDestValue = modDestAmt * modValue;

        // Control-rate matrix update: it reads this sample's LFO and mod-envelope
        // values (so MOD ENV -> DETUNE works), then holds the shaped values.
        if ((i % controlInterval) == 0)
        {
            smoove::dsp::ModSources modSources;
            modSources.lfo = lfoValue;
            modSources.modEnv = modValue;
            modSources.modWheel = modWheel;
            modSources.velocity = noteVelocity;

            smoove::dsp::ModDestinations modDests;
            modMatrix.evaluate (modSources, modDests);
            fxMixModulation.store (modDests.fxMix);

            const float detuneCents = baseDetuneCents + modDests.detuneCents;

            for (int u = 0; u < unisonCount; ++u)
                unisonRatio[u] = std::exp2 (detuneCents * tPerVoice[u] / 1200.0f);

            oscPitchRatioHeld[0] = std::exp2 (modDests.oscPitchSemis[0] / 12.0f);
            oscPitchRatioHeld[1] = std::exp2 (modDests.oscPitchSemis[1] / 12.0f);
            oscPitchRatioHeld[2] = std::exp2 (modDests.oscPitchSemis[2] / 12.0f);

            driveGainHeld = juce::jmax (0.0f, 1.0f + 4.0f * modDests.drive);
            driveActive   = modDests.drive != 0.0f;
            levelModHeld  = juce::jlimit (0.0f, 4.0f, 1.0f + modDests.ampLevel);
            cutoffOctHeld = modDests.filterCutoffOct;
            resModHeld    = modDests.filterRes;
            filterResHeld = juce::jlimit (0.0f, 0.98f,
                (modDestIndex == 1 ? resonance + modDestValue : resonance) + resModHeld);
            fm21ScaleHeld = juce::jmax (0.0f, 1.0f + modDests.fm21);

            driftPhase += driftRateHz * (float) controlInterval / (float) sampleRate;
            if (driftPhase >= 1.0f)
                driftPhase -= std::floor (driftPhase);

            const float driftCents = driftOffsetCents
                + std::sin (juce::MathConstants<float>::twoPi * driftPhase) * 1.5f;

            const float modPitchSemis = modDestIndex == 2 ? modDestValue * 12.0f : 0.0f;
            pitchRatioHeld = std::exp2 ((bendSemitones + lfoValue * vibratoDepth
                                          + modPitchSemis + driftCents / 100.0f) / 12.0f);
        }

        const double freq = currentFreq * tuningRatio * (double) pitchRatioHeld;

        // The mod envelope can still drive one selectable destination.
        const float modFmScale = modDestIndex == 3
                                   ? juce::jmax (0.0f, 1.0f + modDestValue)
                                   : 1.0f;

        const float envDepth = 1.0f + modValue * fmEnvAmt;
        const float idx21 = juce::jlimit (0.0f, maxFmCycles, fm21Base * fmDepthScale * envDepth * lfoDepth * modFmScale * fm21ScaleHeld);
        const float idx32 = juce::jlimit (0.0f, maxFmCycles, fm32Base * fmDepthScale * envDepth * lfoDepth * modFmScale);
        const float idx31 = juce::jlimit (0.0f, maxFmCycles, fm31Base * fmDepthScale * envDepth * lfoDepth * modFmScale);

        float sumL = 0.0f, sumR = 0.0f;

        // One noise source per sample, shared by the three oscillator noise
        // dials so the CPU cost stays low.
        const float noiseSample = random.nextFloat() * 2.0f - 1.0f;

        for (int u = 0; u < unisonCount; ++u)
        {
            const float baseFreq = (float) (freq * (double) unisonRatio[u]);

            const float inc1 = baseFreq * ratio[0] * oscFineRatio[0] * oscPitchRatioHeld[0] / (float) sampleRate;
            const float inc2 = baseFreq * ratio[1] * oscFineRatio[1] * oscPitchRatioHeld[1] / (float) sampleRate;
            const float inc3 = baseFreq * ratio[2] * oscFineRatio[2] * oscPitchRatioHeld[2] / (float) sampleRate;

            const bool osc1Wrapped = (oscPhase[0][u] + inc1) >= 1.0f;
            const float phase3 = oscPhase[2][u];
            const float s3 = fm3::oscillatorSample (wave[2], phase3, inc3, random, pulseWidth);
            const float s2 = fm3::oscillatorSample (wave[1], oscPhase[1][u] + s3 * idx32, inc2, random, pulseWidth);
            const float s1 = fm3::oscillatorSample (wave[0], oscPhase[0][u] + s2 * idx21 + s3 * idx31, inc1, random, pulseWidth);

            // Sub oscillators run one octave below each oscillator.
            const float sub1 = std::sin (juce::MathConstants<float>::twoPi * subPhase[0][u]);
            const float sub2 = std::sin (juce::MathConstants<float>::twoPi * subPhase[1][u]);
            const float sub3 = std::sin (juce::MathConstants<float>::twoPi * subPhase[2][u]);

            const float sample = s1 * level[0] + s2 * level[1] + s3 * level[2]
                                   + sub1 * subLevel[0] + sub2 * subLevel[1] + sub3 * subLevel[2];

            oscPhase[0][u] = fm3::wrapPhase (oscPhase[0][u] + inc1);
            oscPhase[1][u] = fm3::wrapPhase (oscPhase[1][u] + inc2);
            oscPhase[2][u] = fm3::wrapPhase (oscPhase[2][u] + inc3);
            subPhase[0][u] = fm3::wrapPhase (subPhase[0][u] + inc1 * 0.5f);
            subPhase[1][u] = fm3::wrapPhase (subPhase[1][u] + inc2 * 0.5f);
            subPhase[2][u] = fm3::wrapPhase (subPhase[2][u] + inc3 * 0.5f);

            if (oscSync && osc1Wrapped)
            {
                oscPhase[1][u] = 0.0f;
                oscPhase[2][u] = 0.0f;
                // The sub stays free-running: resetting it at the master rate
                // would pull it up to the master pitch instead of one octave down.
            }

            sumL += sample * unisonPanL[u];
            sumR += sample * unisonPanR[u];
        }

        sumL *= unisonGain;
        sumR *= unisonGain;

        sumL += noiseSample * noiseTotal;
        sumR += noiseSample * noiseTotal;

        // Per-voice drive: control-rate gain and a cheap rational soft clip, so
        // there is no tanh in the per-sample path.
        if (driveActive)
        {
            const float dl = sumL * driveGainHeld;
            const float dr = sumR * driveGainHeld;
            sumL = dl / (1.0f + std::abs (dl));
            sumR = dr / (1.0f + std::abs (dr));
        }

        const float baseCutoff = cutoffSmoothed.getNextValue();

        if ((i & 7) == 0)
        {
            const float modCutoffOct = modDestIndex == 0 ? modDestValue * filterEnvOctaves : 0.0f;

            const float cutoff = juce::jlimit (minCutoffHz, filterMaxHz,
                baseCutoff * std::exp2 (keyTrackOctaves
                                          + velocityCutoffOctaves
                                          + filterEnvAmt * modValue * filterEnvOctaves
                                          + lfoFilterAmt * lfoValue * lfoFilterOctaves
                                          + modCutoffOct
                                          + cutoffOctHeld));

            if (notch)
            {
                const float q = 0.5f + filterResHeld * 9.5f;
                const auto coefficients = smoove::dsp::Biquad::notch (sampleRate, cutoff, q);
                notchL.setCoefficients (coefficients);
                notchR.setCoefficients (coefficients);
            }
            else if (comb)
            {
                const float delaySamples = juce::jlimit (1.0f,
                    (float) combL.getMaximumDelayInSamples() - 1.0f,
                    (float) sampleRate / juce::jmax (minCutoffHz, cutoff));
                combL.setDelay (delaySamples);
                combR.setDelay (delaySamples);
            }
            else
            {
                filterStage1.setCutoffFrequency (cutoff);
                filterStage2.setCutoffFrequency (cutoff);
                filterStage1.setResonance (filterResHeld);
                filterStage2.setResonance (filterResHeld);
            }
        }

        float filteredL, filteredR;

        if (notch)
        {
            filteredL = notchL.process (sumL);
            filteredR = notchR.process (sumR);
        }
        else if (comb)
        {
            const float delayedL = combL.popSample (0);
            const float delayedR = combR.popSample (1);
            const float combFeedback = 0.1f + filterResHeld * 0.8f;

            combL.pushSample (0, sumL + delayedL * combFeedback);
            combR.pushSample (1, sumR + delayedR * combFeedback);

            filteredL = sumL * 0.5f + delayedL * 0.5f * (1.0f - combFeedback);
            filteredR = sumR * 0.5f + delayedR * 0.5f * (1.0f - combFeedback);
        }
        else
        {
            filteredL = filterStage1.processSample (0, sumL);
            filteredR = filterStage1.processSample (1, sumR);

            if (lp24)
            {
                filteredL = filterStage2.processSample (0, filteredL);
                filteredR = filterStage2.processSample (1, filteredR);
            }
        }

        // A NaN or Inf anywhere in the chain would silence the whole voice.
        if (! std::isfinite (filteredL)) filteredL = 0.0f;
        if (! std::isfinite (filteredR)) filteredR = 0.0f;

        const float gain = ampValue * velocityGain * levelModHeld;
        left[i] += filteredL * gain;

        if (right != nullptr)
            right[i] += filteredR * gain;

        if (! ampEnv.isActive() && ! modEnv.isActive())
        {
            ampEnv.reset();
            clearCurrentNote();
            break;
        }
    }

}
