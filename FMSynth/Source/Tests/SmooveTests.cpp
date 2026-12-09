#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <cstdio>

#include "PresetManager.h"
#include "SmooveEq.h"
#include "SmooveFormat.h"
#include "SmooveParameters.h"
#include "SynthVoice.h"

namespace
{
    int failures = 0;

    void check (bool condition, const char* what)
    {
        if (! condition)
        {
            std::printf ("FAIL %s\n", what);
            ++failures;
        }
    }

    void checkText (const juce::String& actual, const juce::String& expected, const char* what)
    {
        if (actual != expected)
        {
            std::printf ("FAIL %s: got \"%s\", expected \"%s\"\n",
                         what, actual.toRawUTF8(), expected.toRawUTF8());
            ++failures;
        }
    }

    bool near (double a, double b, double tolerance = 1.0e-4)
    {
        return std::abs (a - b) <= tolerance;
    }

    //== Offline harness ======================================================
    struct TestProcessor : juce::AudioProcessor
    {
        TestProcessor()
            : AudioProcessor (BusesProperties().withOutput ("Output",
                                                            juce::AudioChannelSet::stereo(), true))
        {
        }

        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}

        juce::AudioProcessorEditor* createEditor() override          { return nullptr; }
        bool hasEditor() const override                              { return false; }
        const juce::String getName() const override                  { return "SmooveTests"; }
        bool acceptsMidi() const override                            { return true; }
        bool producesMidi() const override                           { return false; }
        bool isMidiEffect() const override                           { return false; }
        double getTailLengthSeconds() const override                 { return 0.0; }
        int getNumPrograms() override                                { return 1; }
        int getCurrentProgram() override                             { return 0; }
        void setCurrentProgram (int) override                        {}
        const juce::String getProgramName (int) override             { return {}; }
        void changeProgramName (int, const juce::String&) override   {}
        void getStateInformation (juce::MemoryBlock&) override       {}
        void setStateInformation (const void*, int) override         {}
        bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    };

    void setParameter (juce::AudioProcessorValueTreeState& apvts, const char* id, float plain)
    {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        {
            const auto& range = p->getNormalisableRange();
            p->setValueNotifyingHost (range.convertTo0to1 (range.snapToLegalValue (plain)));
        }
    }

    float parameterValue (juce::AudioProcessorValueTreeState& apvts, const char* id)
    {
        if (auto* p = apvts.getRawParameterValue (id))
            return p->load();

        return -1.0f;
    }

    /** Renders one held sine note and estimates its frequency from rising
        zero crossings, so the test hears the pitch the voice actually plays. */
    double renderedPitchHz (double sampleRate, float a4Hz, int midiNote)
    {
        TestProcessor proc;
        juce::AudioProcessorValueTreeState apvts (proc, nullptr, "PARAMETERS",
                                                  smoove::params::createLayout());

        setParameter (apvts, "a4_tuning", a4Hz);
        setParameter (apvts, "unison_detune", 0.0f);
        setParameter (apvts, "filter_cutoff", 20000.0f);
        setParameter (apvts, "amp_attack", 0.001f);
        setParameter (apvts, "amp_sustain", 1.0f);

        auto* voice = new SynthVoice();
        voice->cacheParameters (apvts);
        voice->prepare (sampleRate, 512);

        juce::Synthesiser synth;
        synth.addVoice (voice);
        synth.addSound (new SynthSound());
        synth.setCurrentPlaybackSampleRate (sampleRate);
        synth.noteOn (1, midiNote, 1.0f);

        const int numSamples  = (int) (sampleRate * 2.0);
        const int skipSamples = (int) (sampleRate * 0.05);

        juce::AudioBuffer<float> buffer (2, numSamples);
        buffer.clear();
        juce::MidiBuffer midi;
        synth.renderNextBlock (buffer, midi, 0, numSamples);

        const auto* data = buffer.getReadPointer (0);
        int crossings = 0;

        for (int i = skipSamples + 1; i < numSamples; ++i)
            if (data[i - 1] <= 0.0f && data[i] > 0.0f)
                ++crossings;

        return (double) crossings * sampleRate / (double) (numSamples - skipSamples);
    }
}

int main()
{
    using Format = smoove::ui::ValueFormat;
    using Kind   = smoove::ui::ValueFormat::Kind;

    //== Shared read-out formatter ===========================================
    checkText (Format::text (Kind::percent, 0.28), "28%", "percent");
    checkText (Format::text (Kind::percent, -0.6), "-60%", "negative percent");
    checkText (Format::text (Kind::percent100, 40.0), "40%", "velocity percent");
    checkText (Format::text (Kind::ratio, 3.0), "3.00", "ratio");
    checkText (Format::text (Kind::cutoff, 1688.3461914), "1.69 kHz", "cutoff in kHz");
    checkText (Format::text (Kind::cutoff, 420.0), "420 Hz", "cutoff in Hz");
    checkText (Format::text (Kind::seconds, 0.0015), "1.5 ms", "short envelope time");
    checkText (Format::text (Kind::seconds, 0.225), "225 ms", "envelope in ms");
    checkText (Format::text (Kind::seconds, 1.2), "1.20 s", "envelope in s");
    checkText (Format::text (Kind::milliseconds, 1200.0), "1.20 s", "delay in s");
    checkText (Format::text (Kind::cents, 2.5), "+2.5 ct", "osc fine");
    checkText (Format::text (Kind::cents, -120.0), "-1.2 st", "detune in semitones");
    checkText (Format::text (Kind::decibels, -3.0), "-3.0 dB", "master gain");

    check (near (Format::value (Kind::percent, "-60%"), -0.6), "parse percent");
    check (near (Format::value (Kind::cutoff, "1.69 kHz"), 1690.0), "parse kHz");
    check (near (Format::value (Kind::seconds, "225 ms"), 0.225), "parse ms");
    check (near (Format::value (Kind::milliseconds, "1.20 s"), 1200.0), "parse delay s");
    check (near (Format::value (Kind::cents, "+1.2 st"), 120.0), "parse st");

    check (Format::kindForParameter ("filter_cutoff") == Kind::cutoff, "kind cutoff");
    check (Format::kindForParameter ("filter_key_track") == Kind::percent, "kind key track");
    check (Format::kindForParameter ("amp_attack") == Kind::seconds, "kind attack");
    check (Format::kindForParameter ("osc2_fine") == Kind::cents, "kind fine");
    check (Format::kindForParameter ("masterGain") == Kind::decibels, "kind gain");
    check (Format::kindForParameter ("eqHighGain") == Kind::decibels, "kind eq gain");
    check (Format::kindForParameter ("eqLowFreq") == Kind::cutoff, "kind eq freq");
    check (Format::kindForParameter ("delayTime") == Kind::seconds, "kind delay time");
    check (Format::kindForParameter ("chorusRate") == Kind::rate, "kind chorus rate");
    check (Format::kindForParameter ("osc1_level") == Kind::percent, "kind level");
    check (Format::kindForParameter ("mod_dest_amt") == Kind::percent, "kind mod amount");

    //== Band-limited oscillator helpers =====================================
    const float dt = 0.01f;
    juce::Random random;

    check (near (fm3::oscillatorSample (0, 0.25f, dt, random), 1.0), "sine quarter cycle");
    check (near (fm3::oscillatorSample (1, 0.25f, dt, random), 0.0), "triangle quarter cycle");
    check (near (fm3::oscillatorSample (2, 0.5f, dt, random), 0.0), "saw midpoint");
    check (near (fm3::oscillatorSample (3, 0.25f, dt, random), 1.0), "square high");
    check (near (fm3::wrapPhase (1.25f), 0.25), "phase wrap");
    check (fm3::waveformNames().contains ("Noise"), "noise waveform is offered");

    // Noise must stay in range and average to zero like the other waveforms.
    float noiseSum = 0.0f;
    float noisePeak = 0.0f;

    for (int i = 0; i < 4000; ++i)
    {
        const float v = fm3::oscillatorSample (4, 0.0f, dt, random);

        noiseSum += v;
        noisePeak = juce::jmax (noisePeak, std::abs (v));
    }

    check (noisePeak <= 1.0f, "noise bounded");
    check (std::abs (noiseSum / 4000.0f) < 0.1f, "noise is zero-mean");

    // The band-limited saw must stay bounded and average to zero.
    float sum = 0.0f;
    float peak = 0.0f;

    for (int i = 0; i < 1000; ++i)
    {
        const float v = fm3::oscillatorSample (2, (float) i / 1000.0f, dt, random);

        sum += v;
        peak = juce::jmax (peak, std::abs (v));
    }

    check (peak < 1.5f, "saw peak bounded");
    check (std::abs (sum / 1000.0f) < 0.05f, "saw is zero-mean");

    //== 3-band EQ response ==================================================
    const auto low  = smoove::dsp::Biquad::lowShelf (48000.0, 120.0, 1.5);
    const auto mid  = smoove::dsp::Biquad::peak (48000.0, 1200.0, 1.0, -1.0);
    const auto high = smoove::dsp::Biquad::highShelf (48000.0, 8000.0, 2.0);

    check (near (low.magnitudeDb (48000.0, 20.0), 1.5, 0.6), "eq low shelf lift");
    check (near (mid.magnitudeDb (48000.0, 1200.0), -1.0, 0.2), "eq mid cut");
    check (near (high.magnitudeDb (48000.0, 19000.0), 2.0, 0.6), "eq high shelf lift");
    check (near (mid.magnitudeDb (48000.0, 20.0), 0.0, 0.5), "eq bands stay local");

    //== A4 reference tuning and sample-rate sweep ===========================
    const double a4_441 = renderedPitchHz (44100.0, 440.0f, 69);
    const double c4_441 = renderedPitchHz (44100.0, 440.0f, 60);
    check (near (a4_441, 440.0, 2.0), "44.1 kHz: A4 renders 440 Hz");
    check (near (c4_441, 261.6255653, 1.5), "44.1 kHz: middle C");

    const double a4_48 = renderedPitchHz (48000.0, 440.0f, 69);
    const double c4_48 = renderedPitchHz (48000.0, 440.0f, 60);
    const double a4_48_466 = renderedPitchHz (48000.0, 466.0f, 69);
    check (near (a4_48, 440.0, 2.0), "48 kHz: A4 renders 440 Hz");
    check (near (c4_48, 261.6255653, 1.5), "48 kHz: middle C");
    check (near (a4_48_466 / a4_48, 466.0 / 440.0, 0.005), "48 kHz: pitch scales with A4/440");

    const double a4_96 = renderedPitchHz (96000.0, 440.0f, 69);
    const double c4_96 = renderedPitchHz (96000.0, 440.0f, 60);
    const double a4_96_466 = renderedPitchHz (96000.0, 466.0f, 69);
    check (near (a4_96, 440.0, 2.0), "96 kHz: A4 renders 440 Hz");
    check (near (c4_96, 261.6255653, 1.5), "96 kHz: middle C");
    check (near (a4_96_466 / a4_96, 466.0 / 440.0, 0.005), "96 kHz: pitch scales with A4/440");

    //== A4 stays global across presets ======================================
    {
        TestProcessor proc;
        juce::AudioProcessorValueTreeState apvts (proc, nullptr, "PARAMETERS",
                                                  smoove::params::createLayout());

        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("SmoovePresetTuningTests");
        dir.deleteRecursively();
        check (dir.createDirectory().wasOk(), "create preset test folder");

        {
            PresetManager presets (apvts, dir);

            const int programCount = presets.getNumPresets();
            check (programCount > 1, "preset bank has programs");
            check (presets.presetIndexForProgramChange (0) == 0,
                   "MIDI PC 0 maps to the first preset");
            check (presets.presetIndexForProgramChange (programCount - 1) == programCount - 1,
                   "MIDI PC maps to the last preset");
            check (presets.presetIndexForProgramChange (programCount) == -1,
                   "MIDI PC past the bank is ignored");
            check (presets.presetIndexForProgramChange (-1) == -1,
                   "negative MIDI PC is ignored");

            setParameter (apvts, "a4_tuning", 432.0f);
            presets.loadPreset (1);
            check (near (parameterValue (apvts, "a4_tuning"), 432.0, 0.05),
                   "factory preset recall keeps session A4");

            setParameter (apvts, "a4_tuning", 432.0f);
            setParameter (apvts, "filter_cutoff", 1234.0f);
            check (presets.saveUserPreset ("Tuning Regression"), "save user preset");

            auto xml = juce::XmlDocument::parse (dir.getChildFile ("Tuning Regression.xml"));
            check (xml != nullptr, "saved user preset parses");

            if (xml != nullptr)
            {
                const auto tree = juce::ValueTree::fromXml (*xml);
                check (! tree.getChildWithProperty ("id", "a4_tuning").isValid(),
                       "saved user preset omits A4");
                check (tree.getChildWithProperty ("id", "filter_cutoff").isValid(),
                       "saved user preset keeps patch parameters");
            }

            setParameter (apvts, "a4_tuning", 444.0f);
            const int userIndex = presets.getPresetNames().indexOf ("Tuning Regression");
            check (userIndex >= 0, "saved user preset is listed");
            check (presets.presetIndexForProgramChange (userIndex) == userIndex,
                   "MIDI PC reaches the user preset");
            presets.loadPreset (userIndex);
            check (near (parameterValue (apvts, "a4_tuning"), 444.0, 0.05),
                   "user preset recall keeps session A4");
            check (near (parameterValue (apvts, "filter_cutoff"), 1234.0, 0.5),
                   "user preset recall applies the patch");
        }

        // A preset written with an A4 field must not override the session value.
        {
            juce::ValueTree legacy ("PARAMETERS");
            legacy.setProperty ("presetName", "Legacy Tuning", nullptr);
            legacy.setProperty ("presetFormat", 2, nullptr);

            auto addParam = [&legacy] (const char* id, double value)
            {
                juce::ValueTree child ("PARAM");
                child.setProperty ("id", id, nullptr);
                child.setProperty ("value", value, nullptr);
                legacy.appendChild (child, nullptr);
            };

            addParam ("a4_tuning", 430.0);
            addParam ("filter_cutoff", 2000.0);

            auto xml = legacy.createXml();
            check (xml != nullptr && xml->writeTo (dir.getChildFile ("Legacy Tuning.xml")),
                   "write legacy preset with A4");

            PresetManager presets (apvts, dir);
            setParameter (apvts, "a4_tuning", 444.0f);

            const int legacyIndex = presets.getPresetNames().indexOf ("Legacy Tuning");
            check (legacyIndex >= 0, "legacy preset is listed");
            presets.loadPreset (legacyIndex);
            check (near (parameterValue (apvts, "a4_tuning"), 444.0, 0.05),
                   "legacy preset A4 is ignored");
            check (near (parameterValue (apvts, "filter_cutoff"), 2000.0, 0.5),
                   "legacy preset still applies its patch");
        }

        dir.deleteRecursively();
    }

    if (failures == 0)
        std::printf ("All Smoove DSP checks passed.\n");

    return failures == 0 ? 0 : 1;
}
