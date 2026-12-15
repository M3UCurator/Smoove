#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

#include "PresetManager.h"
#include "SmooveAutoGain.h"
#include "SmooveEq.h"
#include "SmooveFxChain.h"
#include "SynthVoice.h"

//==============================================================================
class FMSynthAudioProcessor : public juce::AudioProcessor,
                              private juce::AsyncUpdater
{
public:
    /** `presetDirectory` defaults to the user preset folder; tests pass a
        temporary folder so they never touch real user presets. */
    explicit FMSynthAudioProcessor (juce::File presetDirectory = {});
    ~FMSynthAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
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

    /** True while Smoove has no voices or tails, so a host can park it. */
    bool isIdle() const noexcept { return idle.load(); }

    /** Loads a .wav file into the shared wavetable and stores it in the state
        tree, so presets and host sessions carry it. Message thread only. */
    bool loadWavetable (const juce::File& file, juce::String& error);

    /** Reads the wavetable back from the state tree (preset recall / session load). */
    void reloadWavetableFromState();

    const juce::String& getWavetableName() const noexcept { return wavetableName; }

    juce::AudioProcessorValueTreeState apvts;
    smoove::dsp::Wavetable wavetable;
    juce::MidiKeyboardState keyboardState;
    PresetManager presetManager;

    /** Broadcasts when the current preset (and its name) changes, so the editor
        can refresh its preset combo after a host program change or state load. */
    juce::ChangeBroadcaster presetChangeBroadcaster;

    /** Tells the host and any editor that the current preset name changed. */
    void notifyPresetChanged();

private:
    static     juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    /** Applies a MIDI program change on the message thread, not the audio thread. */
    void handleAsyncUpdate() override;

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
    smoove::dsp::FxChain fxChain;
    smoove::dsp::AutoGain autoGain;

    //== Smart disable and host program changes ==============================
    std::atomic<bool> idle { false };
    std::atomic<int>  pendingProgramChange { -1 };

    juce::String wavetableName;

    // Program index the last loaded session state was saved on. A host sets
    // this program after it restores the state; skip that reload so the
    // restored (possibly edited) patch is not replaced.
    int lastRestoredProgramIndex = -1;
    juce::int64       silentSamples = 0;


    //== Metering / UI message injection ======================================
    std::atomic<float> peakLevel[2];
    std::atomic<double> currentBpm { 120.0 };
    std::atomic<int> pitchWheelUi { 8192 };
    std::atomic<int> modWheelUi   { 0 };
    int lastPitchWheel = 8192;
    int lastModWheel   = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FMSynthAudioProcessor)
};
