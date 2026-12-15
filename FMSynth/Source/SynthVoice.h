#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <cmath>

#include "SmooveLfo.h"
#include "SmooveModMatrix.h"
#include "SmooveEq.h"
#include "SmooveSine.h"
#include "SmooveWavetable.h"

//==============================================================================
/** Small shared DSP helpers used by the voice and by the UI wave preview. */
namespace fm3
{
    inline float wrapPhase (float phase) noexcept
    {
        // Floor without std::floor: truncation toward zero, then correct the
        // negative side. Fast and branch-predictable on the hot path.
        const int whole = (int) phase;
        phase -= (float) whole;
        if (phase < 0.0f)
            phase += 1.0f;
        if (phase >= 1.0f)
            phase -= 1.0f;
        return phase;
    }

    /** PolyBLEP residual for band-limiting Saw / Square edges. t and dt are in cycles. */
    inline float polyBlep (float t, float dt) noexcept
    {
        if (dt <= 0.0f)
            return 0.0f;

        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0f;
        }

        if (t > 1.0f - dt)
        {
            t = (t - 1.0f) / dt;
            return t * t + t + t + 1.0f;
        }

        return 0.0f;
    }

    /** Evaluates one oscillator. wave: 0 sine, 1 triangle, 2 saw, 3 square,
        4 noise, 5 wavetable. The wavetable pointer may be null when no file
        is loaded, in which case the wavetable oscillator is silent. */
    inline float oscillatorSample (int wave, float phase, float dt, juce::Random& random,
                                   float pulseWidth = 0.5f,
                                   const smoove::dsp::Wavetable::Table* wavetable = nullptr) noexcept
    {
        phase = wrapPhase (phase);

        switch (wave)
        {
            case 0:  return smoove::dsp::fastSin (phase);
            case 1:  return 4.0f * std::abs (phase - 0.5f) - 1.0f;
            case 2:  return 2.0f * phase - 1.0f - polyBlep (phase, dt);
            case 3:
            {
                const float pw = juce::jlimit (0.05f, 0.95f, pulseWidth);
                return (phase < pw ? 1.0f : -1.0f)
                       + polyBlep (phase, dt)
                       - polyBlep (wrapPhase (phase + (1.0f - pw)), dt);
            }
            case 4:  return random.nextFloat() * 2.0f - 1.0f;
            case 5:  return wavetable != nullptr ? wavetable->sample (phase) : 0.0f;
            default: return 0.0f;
        }
    }

    inline const juce::StringArray& waveformNames()
    {
        static const juce::StringArray names { "Sine", "Triangle", "Saw", "Square", "Noise", "Wavetable" };
        return names;
    }

    inline const juce::StringArray& lfoWaveformNames()
    {
        static const juce::StringArray names { "Sine", "Triangle", "Saw", "Square", "S&H" };
        return names;
    }
}

//==============================================================================
struct SynthSound : public juce::SynthesiserSound
{
    bool appliesToNote (int) override    { return true; }
    bool appliesToChannel (int) override { return true; }
};

//==============================================================================
class SynthVoice : public juce::SynthesiserVoice
{
public:
    static constexpr int maxUnison = 8;

    SynthVoice() = default;

    //== Setup =================================================================
    void cacheParameters (juce::AudioProcessorValueTreeState& apvts);
    void prepare (double newSampleRate);

    //== Driven by the Synthesiser / processor =================================
    void setTempo (double bpm) noexcept              { tempoBpm = bpm; }
    void setWavetable (const smoove::dsp::Wavetable* newTable) noexcept { wavetable = newTable; }
    void legatoTo (int newNote, float velocity, bool retrigger, bool glide);
    int getCurrentNote() const noexcept              { return currentNote; }

    /** Latest FX-mix modulation produced by this voice's matrix. The processor
        sums it into the global chorus/delay mixes. */
    float getFxMixModulation() const noexcept        { return fxMixModulation.load(); }

    bool canPlaySound (juce::SynthesiserSound* sound) override;
    void startNote (int midiNoteNumber, float velocity,
                    juce::SynthesiserSound* sound, int currentPitchWheelPosition) override;
    void stopNote (float velocity, bool allowTailOff) override;
    void pitchWheelMoved (int newValue) override;
    void controllerMoved (int controllerNumber, int newValue) override;
    void setCurrentPlaybackSampleRate (double newRate) override;
    void renderNextBlock (juce::AudioBuffer<float>& outputBuffer,
                          int startSample, int numSamples) override;

private:
    struct Params
    {
        std::atomic<float>* oscWave[3]   { nullptr, nullptr, nullptr };
        std::atomic<float>* oscRatio[3]  { nullptr, nullptr, nullptr };
        std::atomic<float>* oscFine[3]   { nullptr, nullptr, nullptr };
        std::atomic<float>* oscLevel[3]  { nullptr, nullptr, nullptr };
        std::atomic<float>* oscSub[3]    { nullptr, nullptr, nullptr };
        std::atomic<float>* oscNoise[3]  { nullptr, nullptr, nullptr };
        std::atomic<float>* oscSync      { nullptr };
        std::atomic<float>* pulseWidth   { nullptr };
        std::atomic<float>* fm21         { nullptr };
        std::atomic<float>* fm32         { nullptr };
        std::atomic<float>* fm31         { nullptr };
        std::atomic<float>* fmEnvDepth   { nullptr };
        std::atomic<float>* unisonVoices { nullptr };
        std::atomic<float>* unisonDetune { nullptr };
        std::atomic<float>* unisonSpread { nullptr };
        std::atomic<float>* filterType   { nullptr };
        std::atomic<float>* filterCutoff { nullptr };
        std::atomic<float>* filterRes    { nullptr };
        std::atomic<float>* filterEnvAmt { nullptr };
        std::atomic<float>* filterKeyTrack { nullptr };
        std::atomic<float>* lfoWave      { nullptr };
        std::atomic<float>* lfoSync      { nullptr };
        std::atomic<float>* lfoRetrig    { nullptr };
        std::atomic<float>* lfoRate      { nullptr };
        std::atomic<float>* lfoDiv       { nullptr };
        std::atomic<float>* lfoFilterAmt { nullptr };
        std::atomic<float>* lfoPitchAmt  { nullptr };
        std::atomic<float>* lfoFmAmt     { nullptr };
        std::atomic<float>* ampAttack    { nullptr };
        std::atomic<float>* ampDecay     { nullptr };
        std::atomic<float>* ampSustain   { nullptr };
        std::atomic<float>* ampRelease   { nullptr };
        std::atomic<float>* modAttack    { nullptr };
        std::atomic<float>* modDecay     { nullptr };
        std::atomic<float>* modSustain   { nullptr };
        std::atomic<float>* modRelease   { nullptr };
        std::atomic<float>* velSens      { nullptr };
        std::atomic<float>* glideTime    { nullptr };
        std::atomic<float>* modDest      { nullptr };
        std::atomic<float>* modDestAmt   { nullptr };
        std::atomic<float>* a4Tuning     { nullptr };
        std::atomic<float>* declickTime  { nullptr };
    };

    void resetFilters();
    void randomiseOscPhases();
    void updateEnvelopeParameters();
    void computeGlideCoefficient();
    void configureActiveFilter (float resonance);
    void primeSmoothers();

    Params params;

    double sampleRate = 44100.0;
    double tempoBpm   = 120.0;

    int   currentNote      = -1;
    float noteVelocity     = 1.0f;
    float velocityGain     = 1.0f;
    int   pitchWheelValue  = 8192;
    float modWheel         = 0.0f;

    double currentFreq = 0.0;
    double targetFreq  = 0.0;
        float glideCoefficient = 1.0f;
    bool   glideActive = false;

    // Slow per-voice pitch drift, so a held note does not sound frozen.
    float driftPhase = 0.0f;
    float driftRateHz = 0.1f;
    float driftOffsetCents = 0.0f;

    float oscPhase[3][maxUnison] {};
    float subPhase[3][maxUnison] {};
    float unisonRatio[maxUnison] {};
    float unisonPanL[maxUnison] {};
    float unisonPanR[maxUnison] {};
    float oscFineRatio[3] { 1.0f, 1.0f, 1.0f };

    juce::ADSR ampEnv;
    juce::ADSR modEnv;

    juce::dsp::StateVariableTPTFilter<float> filterStage1;
    juce::dsp::StateVariableTPTFilter<float> filterStage2;
    smoove::dsp::Biquad notchL, notchR;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> combL { 3072 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> combR { 3072 };

    // Filter type is switched behind a short fade, because the two filters
    // never agree on the sample value at the join. A hard switch pops.
    int  activeFilterType  = -1;
    int  pendingFilterType = -1;
    bool filterSwitchPending = false;

    juce::SmoothedValue<float> cutoffSmoothed;
    juce::SmoothedValue<float> resonanceSmoothed;

    // Every control that scales or shapes the signal is smoothed per sample.
    // A step in any of them is a click.
    juce::SmoothedValue<float> oscLevelSmoothed[3];
    juce::SmoothedValue<float> oscSubSmoothed[3];
    juce::SmoothedValue<float> noiseSmoothed;
    juce::SmoothedValue<float> pulseWidthSmoothed;
    juce::SmoothedValue<float> driveGainSmoothed;
    juce::SmoothedValue<float> driveAmountSmoothed;
    juce::SmoothedValue<float> ampLevelModSmoothed;
    juce::SmoothedValue<float> fmIndexSmoothed[3];
    juce::SmoothedValue<float> unisonNormSmoothed;
    juce::SmoothedValue<float> unisonVoiceGainSmoothed[maxUnison];
    juce::SmoothedValue<float> combDelaySmoothed;
    juce::SmoothedValue<float> filterTypeGainSmoothed;
    juce::SmoothedValue<float> declickGainSmoothed;

    // Host-synced LFO and the 4-row modulation matrix (both audio-thread only).
    smoove::dsp::Lfo lfo;
    smoove::dsp::ModMatrix modMatrix;
    std::atomic<float> fxMixModulation { 0.0f };

    juce::Random random;
    const smoove::dsp::Wavetable* wavetable = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthVoice)
};
