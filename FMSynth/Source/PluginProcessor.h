#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

#include "PresetManager.h"
#include "SmooveEq.h"
#include "SynthVoice.h"

//==============================================================================
class FMSynthAudioProcessor : public juce::AudioProcessor
{
public:
    FMSynthAudioProcessor();
    ~FMSynthAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                      { return true; }

    const juce::String getName() const override          { return "Smoove"; }
    bool acceptsMidi() const override                    { return true; }
    bool producesMidi() const override                   { return false; }
    bool isMidiEffect() const override                   { return false; }
    double getTailLengthSeconds() const override         { return 2.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //== UI bridges ===========================================================
    void setPitchWheelFromUi (int value) noexcept  { pitchWheelUi.store (juce::jlimit (0, 16383, value)); }
    void setModWheelFromUi (int value) noexcept    { modWheelUi.store (juce::jlimit (0, 127, value)); }
    float getPeakLevel (int channel) const noexcept { return peakLevel[(size_t) juce::jlimit (0, 1, channel)].load(); }

    /** Host tempo last seen in processBlock (falls back to 120 BPM). */
    double getCurrentBpm() const noexcept { return currentBpm.load(); }

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    PresetManager presetManager;

    /** Broadcasts when the current preset (and its name) changes, so the editor
        can refresh its preset combo after a host program change or state load. */
    juce::ChangeBroadcaster presetChangeBroadcaster;

    /** Tells the host and any editor that the current preset name changed. */
    void notifyPresetChanged();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    //== Voice mode aware synthesiser =========================================
    class FM3Synthesiser : public juce::Synthesiser
    {
    public:
        void setVoiceMode (int newMode) noexcept              { mode = newMode; }
        void setGlideOnlyOnLegato (bool shouldGlide) noexcept { glideLegato = shouldGlide; }

    protected:
        void handleMidiEvent (const juce::MidiMessage& m) override;

    private:
        SynthVoice* getActiveVoice() const;

        juce::Array<int> heldNotes;
        int  mode = 0;
        int  voiceStartNote = -1;
        bool glideLegato = true;
    };

    FM3Synthesiser synth;
    juce::MidiBuffer mergedMidi;
    juce::AudioBuffer<float> synthBuffer;

    //== Post-synth FX ========================================================
    // Multi-voice chorus: one modulated delay line per voice per channel.
    struct ChorusVoiceLines
    {
        juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> left  { 9600 };
        juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> right { 9600 };
    };
    ChorusVoiceLines chorusVoices[4];
    float chorusPhase = 0.0f;
    float chorusHpCoeff = 0.0f;
    float chorusHpState[2] { 0.0f, 0.0f };

    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delayLine { 192000 };

    // Saturation stage state (bias DC block, tilt tone, post low-pass).
    float satDcCoeff = 0.0f, satToneCoeff = 0.0f, satPostCoeff = 0.0f;
    float satDc[2] { 0.0f, 0.0f };
    float satToneState[2] { 0.0f, 0.0f };
    float satPostState[2] { 0.0f, 0.0f };

    // Limiter.
    float limiterGain = 1.0f;

    juce::SmoothedValue<float> masterGainSmoothed;
    juce::SmoothedValue<float> masterMixSmoothed;
    juce::SmoothedValue<float> satMixSmoothed;
    juce::SmoothedValue<float> delayMixSmoothed;
    juce::SmoothedValue<float> delayFeedbackSmoothed;
    juce::SmoothedValue<float> delayTimeSmoothed;

    float delayDampingCoeff = 0.0f;
    float dampedL = 0.0f, dampedR = 0.0f;

    // Master tilt tone state.
    float toneCoeff = 0.0f;
    float toneL = 0.0f, toneR = 0.0f;

    // 3-band master EQ, one set of filters per channel.
    smoove::dsp::Biquad eqLow[2], eqMid[2], eqHigh[2];

    //== Metering / UI message injection ======================================
    std::atomic<float> peakLevel[2];
    std::atomic<double> currentBpm { 120.0 };
    std::atomic<int> pitchWheelUi { 8192 };
    std::atomic<int> modWheelUi   { 0 };
    int lastPitchWheel = 8192;
    int lastModWheel   = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FMSynthAudioProcessor)
};
