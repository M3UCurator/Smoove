#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <vector>

#include "PresetManager.h"
#include "SmooveAutoGain.h"
#include "SmooveEq.h"
#include "SmooveFormat.h"
#include "SmooveParameters.h"
#include "SmooveWavetableLoader.h"
#include "SmooveWavetableSerialisation.h"
#include "SynthPresets.h"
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

    /** Renders one held note with clean defaults, then runs an optional setup
        lambda so each test can change only the parameters it cares about. */
    juce::AudioBuffer<float> renderNote (
        double sampleRate, int midiNote, double seconds,
        const std::function<void (juce::AudioProcessorValueTreeState&)>& setup = {})
    {
        TestProcessor proc;
        juce::AudioProcessorValueTreeState apvts (proc, nullptr, "PARAMETERS",
                                                  smoove::params::createLayout());

        setParameter (apvts, "a4_tuning", 441.0f);
        setParameter (apvts, "unison_detune", 0.0f);
        setParameter (apvts, "filter_cutoff", 20000.0f);
        setParameter (apvts, "amp_attack", 1.0f);
        setParameter (apvts, "amp_sustain", 100.0f);
        setParameter (apvts, "vel_sens", 0.0f);

        if (setup)
            setup (apvts);

        auto* voice = new SynthVoice();
        voice->cacheParameters (apvts);
        voice->prepare (sampleRate);

        juce::Synthesiser synth;
        synth.addVoice (voice);
        synth.addSound (new SynthSound());
        synth.setCurrentPlaybackSampleRate (sampleRate);
        synth.noteOn (1, midiNote, 1.0f);

        const int numSamples = (int) (sampleRate * seconds);

        juce::AudioBuffer<float> buffer (2, numSamples);
        buffer.clear();
        juce::MidiBuffer midi;
        synth.renderNextBlock (buffer, midi, 0, numSamples);

        return buffer;
    }

    /** Renders a held note in small blocks and applies a parameter change
        partway through, so a test can listen for a click at that point. */
    juce::AudioBuffer<float> renderNoteChange (
        double sampleRate, int midiNote, double seconds, int blockSize,
        double changeSeconds,
        const std::function<void (juce::AudioProcessorValueTreeState&)>& setup,
        const std::function<void (juce::AudioProcessorValueTreeState&)>& change,
        int* changeSampleOut = nullptr)
    {
        TestProcessor proc;
        juce::AudioProcessorValueTreeState apvts (proc, nullptr, "PARAMETERS",
                                                  smoove::params::createLayout());

        setParameter (apvts, "a4_tuning", 441.0f);
        setParameter (apvts, "unison_detune", 0.0f);
        setParameter (apvts, "filter_cutoff", 20000.0f);
        setParameter (apvts, "amp_attack", 1.0f);
        setParameter (apvts, "amp_sustain", 100.0f);
        setParameter (apvts, "vel_sens", 0.0f);

        if (setup)
            setup (apvts);

        auto* voice = new SynthVoice();
        voice->cacheParameters (apvts);
        voice->prepare (sampleRate);

        juce::Synthesiser synth;
        synth.addVoice (voice);
        synth.addSound (new SynthSound());
        synth.setCurrentPlaybackSampleRate (sampleRate);
        synth.noteOn (1, midiNote, 1.0f);

        const int numSamples = (int) (sampleRate * seconds);
        const int changeAt   = (int) (sampleRate * changeSeconds);

        juce::AudioBuffer<float> buffer (2, numSamples);
        buffer.clear();
        juce::AudioBuffer<float> block (2, blockSize);
        juce::MidiBuffer midi;
        bool changed = false;

        for (int start = 0; start < numSamples; start += blockSize)
        {
            const int n = juce::jmin (blockSize, numSamples - start);

            if (! changed && start + n > changeAt)
            {
                change (apvts);

                if (changeSampleOut != nullptr)
                    *changeSampleOut = start;

                changed = true;
            }

            block.clear();
            synth.renderNextBlock (block, midi, 0, n);

            for (int ch = 0; ch < 2; ++ch)
                buffer.copyFrom (ch, start, block, ch, 0, n);
        }

        return buffer;
    }

    /** True when the sample at the change has no step much larger than the
        steady waveform around it. A parameter jump gives one; a ramp does
        not. */
    bool clickFreeChange (const juce::AudioBuffer<float>& buffer, double sampleRate,
                          int changeSample)
    {
        const int window = (int) (sampleRate * 0.02);
        const int from = juce::jlimit (1, buffer.getNumSamples() - 1, changeSample - window);
        const int to   = juce::jlimit (from, buffer.getNumSamples(), changeSample + window);
        const auto* data = buffer.getReadPointer (0);
        float local = 0.0f;

        // A click is a spike of one or two samples, and its tail must not
        // count as the reference slope.
        for (int i = from; i < to; ++i)
            if (std::abs (i - changeSample) > 2)
                local = juce::jmax (local, std::abs (data[i] - data[i - 1]));

        const float atChange = std::abs (data[changeSample] - data[changeSample - 1]);
        return atChange <= 1.5f * local + 0.002f;
    }

    /** Estimates the frequency from rising zero crossings, so the test hears
        the pitch the voice actually plays. */
    double zeroCrossingPitch (const juce::AudioBuffer<float>& buffer, double sampleRate,
                              double skipSeconds)
    {
        const int numSamples  = buffer.getNumSamples();
        const int skipSamples = juce::jlimit (0, numSamples, (int) (sampleRate * skipSeconds));
        const auto* data = buffer.getReadPointer (0);
        int crossings = 0;

        for (int i = skipSamples + 1; i < numSamples; ++i)
            if (data[i - 1] <= 0.0f && data[i] > 0.0f)
                ++crossings;

        return (double) crossings * sampleRate / (double) juce::jmax (1, numSamples - skipSamples);
    }

    double rmsBetween (const juce::AudioBuffer<float>& buffer, double sampleRate,
                       double fromSeconds, double toSeconds)
    {
        const int start = juce::jlimit (0, buffer.getNumSamples(), (int) (sampleRate * fromSeconds));
        const int end   = juce::jlimit (start, buffer.getNumSamples(), (int) (sampleRate * toSeconds));
        const auto* data = buffer.getReadPointer (0);
        double sum = 0.0;

        for (int i = start; i < end; ++i)
            sum += (double) data[i] * (double) data[i];

        return end > start ? std::sqrt (sum / (double) (end - start)) : 0.0;
    }

    /** Goertzel amplitude of one frequency in a window. A pure sine of that
        frequency gives its peak amplitude; other tones give nearly zero. */
    double toneAmplitude (const juce::AudioBuffer<float>& buffer, double sampleRate,
                          double frequency, double fromSeconds, double toSeconds)
    {
        const int start = juce::jlimit (0, buffer.getNumSamples(), (int) (sampleRate * fromSeconds));
        const int end   = juce::jlimit (start, buffer.getNumSamples(), (int) (sampleRate * toSeconds));
        const int count = end - start;

        if (count <= 1)
            return 0.0;

        const double w = juce::MathConstants<double>::twoPi * frequency / sampleRate;
        const double c = 2.0 * std::cos (w);
        const auto* data = buffer.getReadPointer (0);
        double s1 = 0.0, s2 = 0.0;

        for (int i = start; i < end; ++i)
        {
            const double s0 = (double) data[i] + c * s1 - s2;
            s2 = s1;
            s1 = s0;
        }

        const double power = s1 * s1 + s2 * s2 - c * s1 * s2;
        return 2.0 * std::sqrt (juce::jmax (0.0, power)) / (double) count;
    }

    /** Total power in a set of logarithmically spaced bands. A steady tone
        only lights up its own band; broadband noise raises every band. */
    double toneBandPower (const juce::AudioBuffer<float>& buffer, double sampleRate,
                          double fromSeconds, double toSeconds,
                          double firstHz, double lastHz, int bands)
    {
        double sum = 0.0;

        for (int b = 0; b < bands; ++b)
        {
            const double t = bands > 1 ? (double) b / (double) (bands - 1) : 0.0;
            const double f = firstHz * std::pow (lastHz / firstHz, t);
            const double a = toneAmplitude (buffer, sampleRate, f, fromSeconds, toSeconds);
            sum += a * a;
        }

        return sum;
    }

    /** Energy of the first difference, which rises with high frequencies. A
        low sine stays small; broadband noise gives a large value. */
    double highBandEnergy (const juce::AudioBuffer<float>& buffer, double sampleRate,
                           double fromSeconds, double toSeconds)
    {
        const int start = juce::jlimit (0, buffer.getNumSamples(), (int) (sampleRate * fromSeconds));
        const int end   = juce::jlimit (start, buffer.getNumSamples(), (int) (sampleRate * toSeconds));
        const auto* data = buffer.getReadPointer (0);
        double sum = 0.0;

        for (int i = start + 1; i < end; ++i)
        {
            const double d = (double) data[i] - (double) data[i - 1];
            sum += d * d;
        }

        return end > start + 1 ? std::sqrt (sum / (double) (end - start - 1)) : 0.0;
    }

    double meanBetween (const juce::AudioBuffer<float>& buffer, double sampleRate,
                        double fromSeconds, double toSeconds)
    {
        const int start = juce::jlimit (0, buffer.getNumSamples(), (int) (sampleRate * fromSeconds));
        const int end   = juce::jlimit (start, buffer.getNumSamples(), (int) (sampleRate * toSeconds));
        const auto* data = buffer.getReadPointer (0);
        double sum = 0.0;

        for (int i = start; i < end; ++i)
            sum += (double) data[i];

        return end > start ? sum / (double) (end - start) : 0.0;
    }

    /** Normalised correlation at a fixed lag. A wave that repeats at that lag
        gives about +1; a wave shifted by half a cycle gives about -1. */
    double correlationAtLag (const juce::AudioBuffer<float>& buffer, double sampleRate,
                             int lag, double fromSeconds, double toSeconds)
    {
        const int start = juce::jlimit (0, buffer.getNumSamples() - lag,
                                        (int) (sampleRate * fromSeconds));
        const int end   = juce::jlimit (start, buffer.getNumSamples() - lag,
                                        (int) (sampleRate * toSeconds));
        const auto* data = buffer.getReadPointer (0);
        double xy = 0.0, xx = 0.0, yy = 0.0;

        for (int i = start; i < end; ++i)
        {
            const double x = data[i];
            const double y = data[i + lag];
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }

        return (xx > 0.0 && yy > 0.0) ? xy / std::sqrt (xx * yy) : 0.0;
    }

    /** Interpolated autocorrelation pitch. It resolves small drift far better
        than a zero-crossing count over a short window. */
    double autocorrelationPitchHz (const juce::AudioBuffer<float>& buffer, double sampleRate,
                                   double fromSeconds, double toSeconds, double expectedHz)
    {
        const int start  = juce::jlimit (0, buffer.getNumSamples(), (int) (sampleRate * fromSeconds));
        const int end    = juce::jlimit (start, buffer.getNumSamples(), (int) (sampleRate * toSeconds));
        const int lagMin = (int) std::floor (sampleRate / (expectedHz * 1.05));
        const int lagMax = (int) std::ceil  (sampleRate / (expectedHz * 0.95));
        const auto* data = buffer.getReadPointer (0);
        std::vector<double> corr ((size_t) lagMax + 2, 0.0);

        for (int lag = lagMin - 1; lag <= lagMax + 1; ++lag)
        {
            double xy = 0.0, xx = 0.0, yy = 0.0;

            for (int i = start; i + lag < end; ++i)
            {
                const double x = data[i];
                const double y = data[i + lag];
                xy += x * y;
                xx += x * x;
                yy += y * y;
            }

            corr[(size_t) lag] = (xx > 0.0 && yy > 0.0) ? xy / std::sqrt (xx * yy) : 0.0;
        }

        int best = lagMin;

        for (int lag = lagMin + 1; lag <= lagMax; ++lag)
            if (corr[(size_t) lag] > corr[(size_t) best])
                best = lag;

        const double prev  = corr[(size_t) best - 1];
        const double peak  = corr[(size_t) best];
        const double next  = corr[(size_t) best + 1];
        const double denom = prev - 2.0 * peak + next;
        const double offset = std::abs (denom) > 1.0e-12
                                ? 0.5 * (prev - next) / denom
                                : 0.0;

        return sampleRate / ((double) best + offset);
    }

    bool finiteAndBounded (const juce::AudioBuffer<float>& buffer, float limit)
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            const auto* data = buffer.getReadPointer (ch);

            for (int i = 0; i < buffer.getNumSamples(); ++i)
                if (! std::isfinite (data[i]) || std::abs (data[i]) > limit)
                    return false;
        }

        return true;
    }

    double renderedPitchHz (double sampleRate, float a4Hz, int midiNote)
    {
        const auto buffer = renderNote (sampleRate, midiNote, 2.0,
            [a4Hz] (juce::AudioProcessorValueTreeState& apvts)
            {
                setParameter (apvts, "a4_tuning", a4Hz);
            });

        return zeroCrossingPitch (buffer, sampleRate, 0.05);
    }

    float bufferRms (const juce::AudioBuffer<float>& buffer)
    {
        double sum = 0.0;

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                const double v = (double) buffer.getSample (ch, i);
                sum += v * v;
            }

        const double n = (double) juce::jmax (1, buffer.getNumSamples() * buffer.getNumChannels());
        return (float) std::sqrt (sum / n);
    }

    /** Writes an arbitrary WAV so a test can pick rate, channels and samples. */
    juce::File writeRawWav (const juce::File& file, double sampleRate, int numChannels,
                            int length, const std::function<float (int, int)>& sampleAt)
    {
        file.deleteFile();

        juce::WavAudioFormat wav;
        auto out = file.createOutputStream();

        if (out == nullptr)
            return {};

        auto* rawWriter = wav.createWriterFor (out.get(), sampleRate,
                                               (unsigned int) numChannels, 16, {}, 0);

        if (rawWriter == nullptr)
            return {};

        out.release();
        std::unique_ptr<juce::AudioFormatWriter> writer (rawWriter);

        juce::AudioBuffer<float> buffer (numChannels, length);

        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < length; ++i)
                buffer.setSample (ch, i, sampleAt (ch, i));

        writer->writeFromAudioSampleBuffer (buffer, 0, length);
        return file;
    }

    float bufferPeak (const juce::AudioBuffer<float>& buffer)
    {
        float peak = 0.0f;

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                peak = juce::jmax (peak, std::abs (buffer.getSample (ch, i)));

        return peak;
    }

    /** Applies every factory patch, checks the engine values it writes and
        renders a short note from each, so a broken patch cannot ship. */
    void checkFactoryPatches()
    {
        TestProcessor proc;
        juce::AudioProcessorValueTreeState apvts (proc, nullptr, "PARAMETERS",
                                                  smoove::params::createLayout());

        const int presetCount = (int) SynthPresets::kFactoryPresets.size();
        check (presetCount == 64, "factory bank holds 64 patches");

        juce::StringArray names;

        for (int i = 0; i < presetCount; ++i)
        {
            const auto& preset = SynthPresets::kFactoryPresets[(size_t) i];
            const auto label = preset.getFullDisplayName();

            names.add (label);

            for (auto* p : proc.getParameters())
                p->setValueNotifyingHost (p->getDefaultValue());

            SynthPresets::applyPresetToAPVTS (i, apvts);

            auto between = [&apvts] (const char* id, float low, float high)
            {
                const float v = parameterValue (apvts, id);
                return v >= low - 1.0e-3f && v <= high + 1.0e-3f;
            };

            bool valuesOk = between ("osc1_level", 0.2f, 1.0f);

            // The oscillator wave must be the one the patch names, not the
            // default left over from the patch loaded before it.
            const SynthPresets::Osc expectedOsc[3] = { preset.osc1, preset.osc2, preset.osc3 };

            for (int osc = 1; osc <= 3; ++osc)
            {
                const auto suffix = juce::String (osc);
                const auto waveId = "osc" + suffix + "_wave";
                valuesOk = valuesOk
                           && juce::roundToInt (parameterValue (apvts, waveId.toRawUTF8()))
                                == expectedOsc[osc - 1].wave
                           && between (("osc" + suffix + "_level").toRawUTF8(), 0.0f, 1.0f)
                           && between (("osc" + suffix + "_ratio").toRawUTF8(), 0.25f, 8.0f)
                           && between (("osc" + suffix + "_fine").toRawUTF8(), -50.0f, 50.0f);
            }

            // The engine sums the three levels, so keep the patch inside a
            // range the master limiter can handle.
            const float levelSum = parameterValue (apvts, "osc1_level")
                                     + parameterValue (apvts, "osc2_level")
                                     + parameterValue (apvts, "osc3_level")
                                     + parameterValue (apvts, "osc1_sub");

            valuesOk = valuesOk && levelSum >= 0.2f && levelSum <= 3.0f
                       && between ("osc1_sub", 0.0f, 1.0f)
                       && between ("osc1_noise", 0.0f, 1.0f)
                       && between ("fm_2to1", 0.0f, 1.0f)
                       && between ("fm_3to2", 0.0f, 1.0f)
                       && between ("fm_3to1", 0.0f, 1.0f)
                       && between ("fm_env_depth", 0.0f, 1.0f)
                       && between ("pulse_width", 0.05f, 0.95f)
                       && between ("unison_voices", 0.0f, 8.0f)
                       && between ("unison_detune", 0.0f, 50.0f)
                       && between ("unison_spread", 0.0f, 1.0f)
                       && between ("filter_type", 0.0f, 5.0f)
                       && between ("filter_cutoff", 20.0f, 20000.0f)
                       && between ("filter_res", 0.0f, 1.0f)
                       && between ("filter_env_amt", -1.0f, 1.0f)
                       && between ("amp_attack", 1.0f, 5000.0f)
                       && between ("amp_decay", 1.0f, 5000.0f)
                       && between ("amp_sustain", 0.0f, 100.0f)
                       && between ("amp_release", 1.0f, 8000.0f)
                       && between ("chorus_mix", 0.0f, 100.0f)
                       && between ("chorus_depth", 0.0f, 100.0f);

            const auto valueMessage = juce::String ("preset values in range: ") + label;
            check (valuesOk, valueMessage.toRawUTF8());

            // Render a low and a high note from the patch itself.
            for (int note : { 45, 69 })
            {
                const auto buffer = renderNote (44100.0, note, 1.0,
                    [i] (juce::AudioProcessorValueTreeState& state)
                    {
                        SynthPresets::applyPresetToAPVTS (i, state);
                    });

                const float rms  = bufferRms (buffer);
                const float peak = bufferPeak (buffer);

                const auto renderMessage = juce::String ("preset makes sound: ") + label
                                             + " note " + juce::String (note);
                const auto levelMessage  = juce::String ("preset level is sane: ") + label
                                             + " note " + juce::String (note);

                check (rms > 0.004f, renderMessage.toRawUTF8());
                check (finiteAndBounded (buffer, 8.0f) && peak < 3.0f, levelMessage.toRawUTF8());
            }
        }

        check (names.size() == presetCount, "every factory patch reports a name");

        auto sorted = names;
        sorted.sort (true);

        bool unique = true;

        for (int i = 1; i < sorted.size(); ++i)
            if (sorted[i] == sorted[i - 1])
                unique = false;

        check (unique, "factory patch names are unique");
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
    check (Format::kindForParameter ("amp_attack") == Kind::milliseconds, "kind attack");
    check (Format::kindForParameter ("amp_sustain") == Kind::percent100, "kind sustain");
    check (Format::kindForParameter ("mod_attack") == Kind::seconds, "kind mod attack");
    check (Format::kindForParameter ("osc2_fine") == Kind::cents, "kind fine");
    check (Format::kindForParameter ("master_gain") == Kind::decibels, "kind gain");
    check (Format::kindForParameter ("delay_time") == Kind::milliseconds, "kind delay time");
    check (Format::kindForParameter ("chorus_rate") == Kind::rate, "kind chorus rate");
    check (Format::kindForParameter ("chorus_depth") == Kind::percent100, "kind chorus depth");
    check (Format::kindForParameter ("delay_feedback") == Kind::percent100, "kind delay feedback");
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

    //== Wavetable loader, playback and serialisation ========================
    {
        check (fm3::waveformNames().contains ("Wavetable"), "wavetable waveform is offered");
        check (fm3::waveformNames().indexOf ("Wavetable") == 5,
               "wavetable is appended after the existing waves");
        check (near (fm3::oscillatorSample (5, 0.25f, dt, random, 0.5f, nullptr), 0.0),
               "wavetable without a loaded table is silent");

        smoove::dsp::Wavetable::Table ramp;
        ramp.data.fill (0.0f);
        ramp.data[0] = 0.0f;
        ramp.data[1] = 1.0f;
        ramp.data[2] = 0.0f;
        const float halfStep = 0.5f / (float) smoove::dsp::Wavetable::tableSize;
        check (near (ramp.sample (halfStep), 0.5, 1.0e-3), "wavetable interpolates between points");
        check (near (ramp.sample (halfStep + 1.0f), 0.5, 1.0e-3), "wavetable wraps phase");

        const auto tempDir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                 .getChildFile ("SmooveWavetableTests");
        tempDir.deleteRecursively();
        check (tempDir.createDirectory().wasOk(), "create wavetable test folder");

        const auto sineFile = writeRawWav (tempDir.getChildFile ("sine.wav"),
            44100.0, 1, 200, [] (int, int i)
            {
                return 0.5f * std::sin (juce::MathConstants<float>::twoPi
                                        * (float) i / 200.0f);
            });
        check (sineFile.existsAsFile(), "write test sine wav");

        smoove::dsp::Wavetable loaded;
        juce::String error;
        check (smoove::dsp::loadWavetableFromFile (sineFile, loaded, error),
               "wav file loads into a wavetable");

        const auto table = loaded.snapshot();
        check (table != nullptr, "the loaded wavetable exists");

        if (table != nullptr)
        {
            check (near (table->sample (0.25f), 1.0, 0.03), "loaded sine peaks at 1/4 cycle");
            check (near (table->sample (0.75f), -1.0, 0.03), "loaded sine troughs at 3/4 cycle");
            check (near (table->sample (0.0f), 0.0, 0.03), "loaded sine starts at zero");
            check (near (fm3::oscillatorSample (5, 0.25f, dt, random, 0.5f, table.get()), 1.0, 0.03),
                   "wavetable oscillator plays the loaded wave");

            float tablePeak = 0.0f;
            for (const float v : table->data)
                tablePeak = juce::jmax (tablePeak, std::abs (v));
            check (near (tablePeak, 1.0, 1.0e-3), "loaded wavetable is peak-normalised");

            const auto text = smoove::dsp::encodeWavetable (*table);
            auto decoded = smoove::dsp::decodeWavetable (text);
            check (decoded != nullptr, "encoded wavetable text decodes");

            if (decoded != nullptr)
                check (near (decoded->sample (0.37f), table->sample (0.37f), 1.0e-5),
                       "decoded wavetable matches the original");

            check (smoove::dsp::decodeWavetable ("not valid base64 !!") == nullptr,
                   "bad wavetable text is rejected");
            check (smoove::dsp::decodeWavetable ({}) == nullptr,
                   "empty wavetable text is rejected");
        }

        juce::String missingError;
        check (! smoove::dsp::loadWavetableFromFile (tempDir.getChildFile ("missing.wav"),
                                                     loaded, missingError)
               && missingError.isNotEmpty(),
               "missing wav file is rejected");

        const auto silentFile = writeRawWav (tempDir.getChildFile ("silent.wav"),
            44100.0, 1, 200, [] (int, int) { return 0.0f; });
        juce::String silentError;
        check (! smoove::dsp::loadWavetableFromFile (silentFile, loaded, silentError)
               && silentError.isNotEmpty(),
               "silent wav file is rejected");

        const auto badFile = tempDir.getChildFile ("not_a_wav.wav");
        badFile.replaceWithText ("this is not a wav file");
        juce::String badContentError;
        check (! smoove::dsp::loadWavetableFromFile (badFile, loaded, badContentError)
               && badContentError.isNotEmpty(),
               "invalid wav file is rejected");

        // The loop seam must be continuous. A falling ramp has opposite values
        // at the start and end, so the taper must bring both ends to zero.
        const auto seamFile = writeRawWav (tempDir.getChildFile ("ramp.wav"),
            44100.0, 1, 200, [] (int, int i)
            {
                return 0.8f - 1.6f * (float) i / 199.0f;
            });
        smoove::dsp::Wavetable seamTable;
        juce::String seamError;
        check (smoove::dsp::loadWavetableFromFile (seamFile, seamTable, seamError),
               "non-periodic wav loads");

        if (const auto seam = seamTable.snapshot())
        {
            const float lastStep = 1.0f / (float) smoove::dsp::Wavetable::tableSize;
            const float startValue = seam->sample (0.0f);
            const float endValue = seam->sample (1.0f - lastStep);
            check (near (startValue, 0.0, 1.0e-4) && near (endValue, 0.0, 1.0e-4),
                   "loop seam is tapered to zero");
            check (std::abs (startValue - endValue) < 1.0e-3f,
                   "loop seam has no step");
        }

        // A file with only DC offset becomes silent after DC removal.
        const auto dcFile = writeRawWav (tempDir.getChildFile ("dc.wav"),
            44100.0, 1, 200, [] (int, int) { return 0.5f; });
        juce::String dcError;
        check (! smoove::dsp::loadWavetableFromFile (dcFile, loaded, dcError)
               && dcError.isNotEmpty(),
               "constant DC wav file is rejected as silent");

        // Very short files: one sample is rejected, two samples load safely.
        const auto oneSampleFile = writeRawWav (tempDir.getChildFile ("one.wav"),
            44100.0, 1, 1, [] (int, int) { return 0.5f; });
        juce::String oneSampleError;
        check (! smoove::dsp::loadWavetableFromFile (oneSampleFile, loaded, oneSampleError)
               && oneSampleError.isNotEmpty(),
               "one-sample wav file is rejected");

        const auto twoSampleFile = writeRawWav (tempDir.getChildFile ("two.wav"),
            44100.0, 1, 2, [] (int, int i) { return i == 0 ? 0.5f : -0.5f; });
        smoove::dsp::Wavetable twoSampleTable;
        juce::String twoSampleError;
        check (smoove::dsp::loadWavetableFromFile (twoSampleFile, twoSampleTable, twoSampleError),
               "two-sample wav file loads safely");

        if (const auto tiny = twoSampleTable.snapshot())
        {
            bool bounded = true;
            float tinyPeak = 0.0f;

            for (const float v : tiny->data)
            {
                bounded = bounded && std::isfinite (v) && std::abs (v) <= 1.0001f;
                tinyPeak = juce::jmax (tinyPeak, std::abs (v));
            }

            check (bounded && near (tinyPeak, 1.0, 1.0e-3),
                   "very short wavetable stays finite and bounded");
        }

        // Stereo files average left and right. Anti-phase stereo cancels, which
        // proves both channels take part in the mono mix.
        const auto outOfPhaseFile = writeRawWav (tempDir.getChildFile ("stereo.wav"),
            44100.0, 2, 200, [] (int ch, int i)
            {
                const float s = 0.5f * std::sin (juce::MathConstants<float>::twoPi
                                                 * (float) i / 200.0f);
                return ch == 0 ? s : -s;
            });
        juce::String stereoError;
        check (! smoove::dsp::loadWavetableFromFile (outOfPhaseFile, loaded, stereoError)
               && stereoError.isNotEmpty(),
               "anti-phase stereo mix is rejected as silent");

        const auto stereoFile = writeRawWav (tempDir.getChildFile ("stereo_same.wav"),
            44100.0, 2, 200, [] (int, int i)
            {
                return 0.5f * std::sin (juce::MathConstants<float>::twoPi
                                        * (float) i / 200.0f);
            });
        smoove::dsp::Wavetable stereoTable;
        juce::String stereoOkError;
        check (smoove::dsp::loadWavetableFromFile (stereoFile, stereoTable, stereoOkError),
               "stereo wav loads");

        // The loader keeps only the first five seconds. At 100 Hz, a 10 s file
        // holds 1000 samples; only the first 500 (one sine cycle) must load.
        const auto longFile = writeRawWav (tempDir.getChildFile ("long.wav"),
            100.0, 1, 1000, [] (int, int i)
            {
                return i < 500 ? 0.5f * std::sin (juce::MathConstants<float>::twoPi
                                                   * (float) i / 500.0f) : 0.0f;
            });
        smoove::dsp::Wavetable cappedTable;
        juce::String longError;
        check (smoove::dsp::loadWavetableFromFile (longFile, cappedTable, longError),
               "long wav loads");

        if (const auto capped = cappedTable.snapshot())
            check (near (capped->sample (0.25f), 1.0, 0.05)
                   && near (capped->sample (0.75f), -1.0, 0.05),
                   "loader reads only the first five seconds of a long wav");

        tempDir.deleteRecursively();
    }

    //== Wavetable persists in user presets ==================================
    {
        TestProcessor proc;
        juce::AudioProcessorValueTreeState apvts (proc, nullptr, "PARAMETERS",
                                                  smoove::params::createLayout());

        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getChildFile ("SmooveWavetablePresetTests");
        dir.deleteRecursively();
        check (dir.createDirectory().wasOk(), "create wavetable preset folder");

        auto table = std::make_shared<smoove::dsp::Wavetable::Table>();
        table->data[100] = 0.75f;
        table->data[500] = -0.25f;

        {
            PresetManager presets (apvts, dir);
            bool callbackFired = false;
            presets.onStateReplaced = [&callbackFired] { callbackFired = true; };

            apvts.state.setProperty ("wavetableData",
                                     smoove::dsp::encodeWavetable (*table), nullptr);
            apvts.state.setProperty ("wavetableName", "saved.wav", nullptr);
            setParameter (apvts, "osc1_wave", 5.0f);

            check (presets.saveUserPreset ("Wavetable Patch"), "save wavetable user preset");

            const auto xml = juce::XmlDocument::parse (dir.getChildFile ("Wavetable Patch.xml"));
            check (xml != nullptr, "saved wavetable preset parses");

            if (xml != nullptr)
            {
                const auto tree = juce::ValueTree::fromXml (*xml);
                auto saved = smoove::dsp::decodeWavetable (
                    tree.getProperty ("wavetableData").toString());
                check (saved != nullptr && near (saved->data[100], 0.75, 1.0e-4),
                       "saved preset holds the wavetable data");
                checkText (tree.getProperty ("wavetableName").toString(), "saved.wav",
                           "saved preset holds the wavetable name");
            }

            callbackFired = false;
            presets.loadPreset (1);
            check (callbackFired, "factory preset recall notifies the wavetable reload");
            check (! apvts.state.hasProperty ("wavetableData"),
                   "factory preset recall clears the wavetable");

            const int userIndex = presets.getPresetNames().indexOf ("Wavetable Patch");
            check (userIndex >= 0, "wavetable user preset is listed");

            callbackFired = false;
            presets.loadPreset (userIndex);
            check (callbackFired, "user preset recall notifies the wavetable reload");
            checkText (apvts.state.getProperty ("wavetableName").toString(), "saved.wav",
                       "user preset restores the wavetable name");

            auto restored = smoove::dsp::decodeWavetable (
                apvts.state.getProperty ("wavetableData").toString());
            check (restored != nullptr && near (restored->data[100], 0.75, 1.0e-4)
                   && near (restored->data[500], -0.25, 1.0e-4),
                   "user preset restores the wavetable data");
            check (juce::roundToInt (parameterValue (apvts, "osc1_wave")) == 5,
                   "user preset restores the wavetable wave choice");
        }

        dir.deleteRecursively();
    }

    //== Save all presets to a local folder ==================================
    {
        TestProcessor proc;
        juce::AudioProcessorValueTreeState apvts (proc, nullptr, "PARAMETERS",
                                                  smoove::params::createLayout());

        const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("SmooveAllPresetsTests");
        root.deleteRecursively();
        const auto sourceDir = root.getChildFile ("Source");
        const auto targetDir = root.getChildFile ("Saved");
        check (sourceDir.createDirectory().wasOk(), "create all-presets source folder");

        auto table = std::make_shared<smoove::dsp::Wavetable::Table>();
        table->data[10] = 0.6f;

        {
            PresetManager presets (apvts, sourceDir);
            apvts.state.setProperty (smoove::dsp::wavetableDataProperty,
                                     smoove::dsp::encodeWavetable (*table), nullptr);
            apvts.state.setProperty (smoove::dsp::wavetableNameProperty, "all.wav", nullptr);
            setParameter (apvts, "osc1_wave", 5.0f);
            check (presets.saveUserPreset ("All Test"), "save user preset for all-presets test");
        }

        {
            PresetManager presets (apvts, sourceDir);
            juce::String error;
            check (presets.saveAllPresets (targetDir, error),
                   "save all presets to a local folder");
            check (error.isEmpty(), "save all presets reports no error");

            auto files = targetDir.findChildFiles (juce::File::findFiles, false, "*.xml");
            check (files.size() == 65, "save all presets writes every factory and user preset");

            check (targetDir.getChildFile ("A01 - BAS Solid Sub.xml").existsAsFile(),
                   "saved folder holds the first factory preset");

            const auto factoryXml = juce::XmlDocument::parse (
                targetDir.getChildFile ("A02 - BAS DX Classic.xml"));
            check (factoryXml != nullptr, "saved factory preset parses");

            if (factoryXml != nullptr)
            {
                const auto tree = juce::ValueTree::fromXml (*factoryXml);
                checkText (tree.getProperty ("presetName").toString(), "A02 - BAS DX Classic",
                           "factory preset XML holds its preset name");
                check ((int) tree.getProperty ("presetFormat", 0)
                           == PresetManager::presetFormatVersion,
                       "factory preset XML holds the format version");

                bool foundWave = false;
                bool foundAttack = false;
                bool foundTuning = false;

                for (int c = 0; c < tree.getNumChildren(); ++c)
                {
                    const auto child = tree.getChild (c);
                    const auto id = child.getProperty ("id").toString();
                    const double value = child.getProperty ("value").toString().getDoubleValue();

                    if (id == "a4_tuning")
                        foundTuning = true;
                    else if (id == "osc1_wave")
                    {
                        foundWave = true;
                        check (juce::roundToInt (value) == 0,
                               "saved factory preset holds the osc 1 wave");
                    }
                    else if (id == "amp_attack")
                    {
                        foundAttack = true;
                        check (near (value, 2.0, 0.1),
                               "saved factory preset holds the amp attack value");
                    }
                }

                check (foundWave && foundAttack, "saved factory preset holds its parameters");
                check (! foundTuning, "saved factory preset does not store A4 tuning");
            }

            const auto userXml = juce::XmlDocument::parse (
                targetDir.getChildFile ("All Test.xml"));
            check (userXml != nullptr, "user preset is copied to the local folder");

            if (userXml != nullptr)
            {
                const auto tree = juce::ValueTree::fromXml (*userXml);
                checkText (tree.getProperty ("presetName").toString(), "All Test",
                           "copied user preset keeps its name");
                auto saved = smoove::dsp::decodeWavetable (
                    tree.getProperty (smoove::dsp::wavetableDataProperty).toString());
                check (saved != nullptr && near (saved->data[10], 0.6, 1.0e-4),
                       "copied user preset keeps its wavetable");
            }

            check (presets.saveAllPresets (targetDir, error),
                   "save all presets again to the same folder");
            files = targetDir.findChildFiles (juce::File::findFiles, false, "*.xml");
            check (files.size() == 65, "saving all presets again does not add duplicate files");

            //== Import the exported preset XML files back =================
            {
                TestProcessor importedProc;
                juce::AudioProcessorValueTreeState importedApvts (
                    importedProc, nullptr, "PARAMETERS", smoove::params::createLayout());
                const auto importDir = root.getChildFile ("Imported");
                PresetManager imported (importedApvts, importDir);

                juce::String importError;
                check (imported.importPresets (targetDir, importError) == 65,
                       "import every exported preset XML file");
                check (importError.isEmpty(), "import reports no error");
                check (imported.getNumPresets() == 64 + 65,
                       "imported presets are listed as user presets");

                auto findUserIndex = [] (const PresetManager& manager, const juce::String& name)
                {
                    for (int i = 64; i < manager.getNumPresets(); ++i)
                        if (manager.getPresetName (i) == name)
                            return i;

                    return -1;
                };

                const int factoryIndex = findUserIndex (imported, "A02 - BAS DX Classic");
                check (factoryIndex >= 64, "imported factory preset is in the user bank");
                imported.loadPreset (factoryIndex);
                check (near (parameterValue (importedApvts, "osc2_ratio"), 2.0, 0.01)
                       && near (parameterValue (importedApvts, "amp_attack"), 2.0, 0.1),
                       "imported factory preset restores its parameters");

                const int userIndex = findUserIndex (imported, "All Test");
                check (userIndex >= 64, "imported user preset is listed");
                imported.loadPreset (userIndex);
                check (juce::roundToInt (parameterValue (importedApvts, "osc1_wave")) == 5,
                       "imported user preset restores the wavetable wave choice");
                checkText (importedApvts.state.getProperty (
                               smoove::dsp::wavetableNameProperty).toString(),
                           "all.wav", "imported user preset restores the wavetable name");
                auto importedTable = smoove::dsp::decodeWavetable (
                    importedApvts.state.getProperty (
                        smoove::dsp::wavetableDataProperty).toString());
                check (importedTable != nullptr && near (importedTable->data[10], 0.6, 1.0e-4),
                       "imported user preset restores the wavetable data");

                // One XML file can be imported on its own too.
                TestProcessor singleProc;
                juce::AudioProcessorValueTreeState singleApvts (
                    singleProc, nullptr, "PARAMETERS", smoove::params::createLayout());
                PresetManager single (singleApvts, root.getChildFile ("SingleImport"));
                importError.clear();
                check (single.importPresets (
                           targetDir.getChildFile ("A02 - BAS DX Classic.xml"), importError) == 1,
                       "import one preset XML file");
                check (single.getNumPresets() == 65,
                       "single imported preset is listed");
                const int singleIndex = findUserIndex (single, "A02 - BAS DX Classic");
                check (singleIndex >= 64, "single imported preset is in the user bank");
                single.loadPreset (singleIndex);
                check (near (parameterValue (singleApvts, "amp_attack"), 2.0, 0.1),
                       "single imported preset restores its parameters");

                importError.clear();
                check (imported.importPresets (root.getChildFile ("missing_folder"), importError) == 0
                       && importError.isNotEmpty(),
                       "import reports a missing folder");

                const auto emptyDir = root.getChildFile ("Empty");
                emptyDir.createDirectory();
                importError.clear();
                check (imported.importPresets (emptyDir, importError) == 0
                       && importError.isNotEmpty(),
                       "import reports an empty folder");

                const auto mixedDir = root.getChildFile ("Mixed");
                mixedDir.createDirectory();
                check (targetDir.getChildFile ("A02 - BAS DX Classic.xml")
                           .copyFileTo (mixedDir.getChildFile ("A02 - BAS DX Classic.xml")),
                       "copy a valid preset into the mixed folder");
                mixedDir.getChildFile ("broken.xml").replaceWithText ("not a preset");
                TestProcessor mixedProc;
                juce::AudioProcessorValueTreeState mixedApvts (
                    mixedProc, nullptr, "PARAMETERS", smoove::params::createLayout());
                PresetManager mixed (mixedApvts, root.getChildFile ("MixedImport"));
                importError.clear();
                check (mixed.importPresets (mixedDir, importError) == 1
                       && mixed.getNumPresets() == 65,
                       "import skips invalid XML files");
            }

            const auto blocker = root.getChildFile ("not_a_folder");
            blocker.replaceWithText ("x");
            error.clear();
            check (! presets.saveAllPresets (blocker.getChildFile ("sub"), error)
                   && error.isNotEmpty(),
                   "save all presets reports a folder it cannot create");
        }

        root.deleteRecursively();
    }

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

    //== Notch and comb filters ==============================================
    // A notch far above the note must pass it and keep its pitch.
    const auto notchAway = renderNote (44100.0, 69, 1.0, [] (auto& a)
    {
        setParameter (a, "filter_type", 4.0f);
        setParameter (a, "filter_cutoff", 8000.0f);
    });
    const double notchAwayRms = rmsBetween (notchAway, 44100.0, 0.2, 0.9);
    check (notchAwayRms > 0.1, "notch filter is not silent");
    check (near (zeroCrossingPitch (notchAway, 44100.0, 0.2), 441.0, 2.0),
           "notch filter keeps the pitch");

    // A notch set to the note frequency must remove that note.
    const auto notchAtNote = renderNote (44100.0, 69, 1.0, [] (auto& a)
    {
        setParameter (a, "filter_type", 4.0f);
        setParameter (a, "filter_cutoff", 441.0f);
    });
    check (rmsBetween (notchAtNote, 44100.0, 0.2, 0.9) < notchAwayRms * 0.2,
           "notch at the note frequency removes it");

    // Full resonance must stay finite and bounded.
    const auto notchHot = renderNote (44100.0, 69, 2.0, [] (auto& a)
    {
        setParameter (a, "filter_type", 4.0f);
        setParameter (a, "filter_cutoff", 7000.0f);
        setParameter (a, "filter_res", 1.0f);
    });
    check (finiteAndBounded (notchHot, 4.0f), "notch stays finite and bounded at full resonance");

    // A comb tuned to the note period adds in phase and must stay audible.
    const auto combInTune = renderNote (44100.0, 69, 1.0, [] (auto& a)
    {
        setParameter (a, "filter_type", 5.0f);
        setParameter (a, "filter_cutoff", 441.0f);
    });
    const double combInTuneRms = rmsBetween (combInTune, 44100.0, 0.2, 0.9);
    check (combInTuneRms > 0.1, "comb filter is not silent");
    check (near (zeroCrossingPitch (combInTune, 44100.0, 0.2), 441.0, 2.0),
           "comb filter keeps the pitch");

    // A comb tuned to twice the note frequency delays by half a period, so it
    // must cancel the note.
    const auto combCancelled = renderNote (44100.0, 69, 1.0, [] (auto& a)
    {
        setParameter (a, "filter_type", 5.0f);
        setParameter (a, "filter_cutoff", 882.0f);
    });
    check (rmsBetween (combCancelled, 44100.0, 0.2, 0.9) < combInTuneRms * 0.3,
           "comb at half the note period cancels it");

    const auto combHot = renderNote (44100.0, 69, 3.0, [] (auto& a)
    {
        setParameter (a, "filter_type", 5.0f);
        setParameter (a, "filter_cutoff", 441.0f);
        setParameter (a, "filter_res", 1.0f);
    });
    check (finiteAndBounded (combHot, 4.0f), "comb stays finite and bounded at full resonance");

    //== Oscillator sync ======================================================
    // A4 at 441 Hz has a period of exactly 100 samples at 44.1 kHz. Oscillator
    // 2 runs at 1.5 times that rate, so a free-running square is inverted after
    // 100 samples, while a synced square repeats.
    auto syncBuffer = [] (bool enabled)
    {
        return renderNote (44100.0, 69, 0.5, [enabled] (auto& a)
        {
            setParameter (a, "osc1_level", 0.0f);
            setParameter (a, "osc2_wave", 3.0f);
            setParameter (a, "osc2_ratio", 1.5f);
            setParameter (a, "osc2_level", 1.0f);
            setParameter (a, "osc_sync", enabled ? 1.0f : 0.0f);
        });
    };

    const double syncOn  = correlationAtLag (syncBuffer (true),  44100.0, 100, 0.1, 0.15);
    const double syncOff = correlationAtLag (syncBuffer (false), 44100.0, 100, 0.1, 0.15);
    check (syncOn > 0.7, "osc sync locks oscillator 2 to oscillator 1");
    check (syncOff < -0.4, "a free-running oscillator 2 is not locked");
    check (syncOn - syncOff > 1.0, "sync and free-run differ clearly");

    //== Pulse width ==========================================================
    auto pulseBuffer = [] (float width)
    {
        return renderNote (44100.0, 69, 1.0, [width] (auto& a)
        {
            setParameter (a, "osc1_wave", 3.0f);
            setParameter (a, "pulse_width", width);
        });
    };

    const auto widePulse   = pulseBuffer (0.9f);
    const auto narrowPulse = pulseBuffer (0.1f);
    check (rmsBetween (widePulse, 44100.0, 0.1, 0.9) > 0.2, "pulse width is not silent");
    check (meanBetween (widePulse, 44100.0, 0.1, 0.9) > 0.4,
           "90% pulse width gives a positive square");
    check (meanBetween (narrowPulse, 44100.0, 0.1, 0.9) < -0.4,
           "10% pulse width gives a negative square");

    //== SUB and NOISE ========================================================
    // A4 = 441 Hz. Each oscillator is put at ratio 1.0 and played alone, so
    // every SUB must add a 220.5 Hz tone one octave down and every NOISE must
    // add broadband energy. At 0% both dials must add nothing.
    auto subNoiseBuffer = [] (int osc, float subLevel, float noiseLevel, bool sync = false)
    {
        return renderNote (44100.0, 69, 1.0, [osc, subLevel, noiseLevel, sync] (auto& a)
        {
            for (int i = 1; i <= 3; ++i)
            {
                const auto id = juce::String ("osc") + juce::String (i);
                setParameter (a, (id + "_level").toRawUTF8(), i == osc ? 1.0f : 0.0f);
                setParameter (a, (id + "_sub").toRawUTF8(), 0.0f);
                setParameter (a, (id + "_noise").toRawUTF8(), 0.0f);
            }

            const auto id = juce::String ("osc") + juce::String (osc);
            setParameter (a, (id + "_wave").toRawUTF8(), 0.0f);
            setParameter (a, (id + "_ratio").toRawUTF8(), 1.0f);
            setParameter (a, (id + "_sub").toRawUTF8(), subLevel);
            setParameter (a, (id + "_noise").toRawUTF8(), noiseLevel);
            setParameter (a, "osc_sync", sync ? 1.0f : 0.0f);
        });
    };

    double osc1SubOnTone = 0.0;

    for (int osc = 1; osc <= 3; ++osc)
    {
        const auto name = juce::String ("osc ") + juce::String (osc);

        const auto off     = subNoiseBuffer (osc, 0.0f, 0.0f);
        const auto subOn   = subNoiseBuffer (osc, 1.0f, 0.0f);
        const auto noiseOn = subNoiseBuffer (osc, 0.0f, 1.0f);

        const double subOffTone = toneAmplitude (off, 44100.0, 220.5, 0.05, 0.95);
        const double subOnTone  = toneAmplitude (subOn,  44100.0, 220.5, 0.05, 0.95);
        check (subOffTone < 0.02, (name + " SUB at 0% adds no octave-down tone").toRawUTF8());
        check (subOnTone > 0.3, (name + " SUB adds a tone one octave down").toRawUTF8());
        check (subOnTone > subOffTone * 10.0, (name + " SUB is clearly above the 0% case").toRawUTF8());

        if (osc == 1)
            osc1SubOnTone = subOnTone;

        const double noiseOffHigh = highBandEnergy (off, 44100.0, 0.05, 0.95);
        const double noiseOnHigh  = highBandEnergy (noiseOn,  44100.0, 0.05, 0.95);
        const double noiseOffBand = toneBandPower (off, 44100.0, 0.05, 0.95, 1000.0, 10000.0, 20);
        const double noiseOnBand  = toneBandPower (noiseOn,  44100.0, 0.05, 0.95, 1000.0, 10000.0, 20);
        const double noiseLow     = toneAmplitude (noiseOn, 44100.0, 220.5, 0.05, 0.95);
        check (noiseOffHigh < 0.08, (name + " NOISE at 0% adds no high-band energy").toRawUTF8());
        check (noiseOnHigh > 0.3, (name + " NOISE raises the high band").toRawUTF8());
        check (noiseOnHigh > noiseOffHigh * 5.0, (name + " NOISE high band is clearly above 0%").toRawUTF8());
        check (noiseOffBand < 2.0e-5, (name + " NOISE at 0% is silent across the spectrum").toRawUTF8());
        check (noiseOnBand > 1.0e-4, (name + " NOISE fills many bands far above the note").toRawUTF8());
        check (noiseLow < 0.05, (name + " NOISE alone adds no octave-down tone").toRawUTF8());
    }

    // SYNC must not pull the sub up to the master pitch. Resetting the sub
    // phase at every master cycle would move the tone from 220.5 Hz to 441 Hz.
    const auto syncSub = subNoiseBuffer (1, 1.0f, 0.0f, true);
    const double syncSubTone = toneAmplitude (syncSub, 44100.0, 220.5, 0.05, 0.95);
    check (syncSubTone > 0.3, "sync keeps the sub one octave down");
    check (near (syncSubTone, osc1SubOnTone, 0.1), "sync does not move the sub pitch");

    //== No clicks while turning the controls ================================
    // Each change below is a step in the old code and a ramp in the new one.
    // The check compares the sample step at the change with the steady signal
    // on both sides of it.
    {
        const int blockSize = 64;

        // Runs the same change at several times. A hard jump can happen to
        // land near a zero crossing and hide; four or five times catch it.
        auto allClickFree = [blockSize] (
            int midiNote,
            const std::function<void (juce::AudioProcessorValueTreeState&)>& setup,
            const std::function<void (juce::AudioProcessorValueTreeState&)>& change,
            std::initializer_list<double> times)
        {
            for (const double t : times)
            {
                int changeSample = 0;
                const auto buffer = renderNoteChange (44100.0, midiNote, 1.0, blockSize, t,
                                                      setup, change, &changeSample);

                if (! clickFreeChange (buffer, 44100.0, changeSample))
                    return false;
            }

            return true;
        };

        int levelSample = 0;
        auto levelClick = renderNoteChange (44100.0, 69, 1.0, blockSize, 0.5,
            [] (auto& a) { setParameter (a, "osc1_wave", 0.0f); },
            [] (auto& a) { setParameter (a, "osc1_level", 0.0f); }, &levelSample);
        check (clickFreeChange (levelClick, 44100.0, levelSample),
               "oscillator level change is click-free");

        int subSample = 0;
        auto subClick = renderNoteChange (44100.0, 69, 1.0, blockSize, 0.5,
            [] (auto& a) { setParameter (a, "osc1_wave", 0.0f); },
            [] (auto& a) { setParameter (a, "osc1_sub", 1.0f); }, &subSample);
        check (clickFreeChange (subClick, 44100.0, subSample),
               "sub level change is click-free");

        // A low note has a small steady slope, so a hard jump stands out even
        // when the new setting makes the waveform steeper.
        const int lowNote = 33;   // A1, about 55 Hz

        check (allClickFree (lowNote,
            [] (auto& a)
            {
                setParameter (a, "osc1_wave", 0.0f);
                setParameter (a, "unison_spread", 0.0f);
            },
            [] (auto& a) { setParameter (a, "unison_voices", 8.0f); },
            { 0.500, 0.503, 0.506, 0.509, 0.512, 0.515, 0.518 }),
            "unison count change is click-free");

        check (allClickFree (lowNote,
            [] (auto& a)
            {
                setParameter (a, "osc1_wave", 0.0f);
                setParameter (a, "osc2_wave", 0.0f);
                setParameter (a, "osc2_ratio", 1.0f);
            },
            [] (auto& a) { setParameter (a, "fm_2to1", 0.25f); },
            { 0.500, 0.503, 0.506, 0.509, 0.512, 0.515, 0.518 }),
            "FM depth change is click-free");

        check (allClickFree (69,
            [] (auto& a) { setParameter (a, "osc1_wave", 0.0f); },
            [] (auto& a) { setParameter (a, "filter_type", 3.0f); },
            { 0.500, 0.503, 0.506 }),
            "filter type change is click-free");

        check (allClickFree (69,
            [] (auto& a)
            {
                setParameter (a, "osc1_wave", 0.0f);
                setParameter (a, "filter_cutoff", 800.0f);
            },
            [] (auto& a) { setParameter (a, "filter_type", 5.0f); },
            { 0.500, 0.503, 0.506, 0.509 }),
            "entering the comb filter is click-free");

        // The checks above must not pass just because the voice went quiet.
        check (rmsBetween (levelClick, 44100.0, 0.02, 0.45) > 0.1,
               "level test is audible before the change");
        check (rmsBetween (subClick, 44100.0, 0.02, 0.45) > 0.1,
               "sub test is audible before the change");
    }

    //== Auto-gain ramp ======================================================
    {
        smoove::dsp::AutoGain autoGain;
        autoGain.prepare (44100.0);

        check (near (autoGain.getGain(), 1.0, 1.0e-6), "auto gain starts at unity");

        juce::AudioBuffer<float> one (2, 1);
        one.clear();
        one.setSample (0, 0, 1.5f);
        one.setSample (1, 0, 1.5f);

        // One loud sample may move the gain only a little. A gain that steps
        // once per block jumps by 5% here, which is an audible click.
        autoGain.process (one, 1.5f, true);
        check (autoGain.getGain() < 0.9999f && autoGain.getGain() > 0.999f,
               "auto gain ramps at sample rate");

        // It still reaches the safe gain for a loud signal.
        for (int i = 0; i < 22050; ++i)
        {
            one.setSample (0, 0, 1.5f);
            one.setSample (1, 0, 1.5f);
            autoGain.process (one, 1.5f, true);
        }

        check (near (autoGain.getGain(), 0.9 / 1.5, 0.01), "auto gain reaches the safe gain");

        // Switching it off must fade back, not jump.
        const float beforeOff = autoGain.getGain();
        autoGain.process (one, 1.5f, false);
        check (autoGain.getGain() < beforeOff + 0.01f, "auto gain fades back when switched off");
    }

    {
        // A loud held tone through small blocks: the joins must stay as smooth
        // as the waveform itself.
        smoove::dsp::AutoGain autoGain;
        autoGain.prepare (44100.0);

        const int blockSize = 64;
        const int numSamples = 44100;

        juce::AudioBuffer<float> tone (2, numSamples);
        juce::AudioBuffer<float> processed (2, numSamples);

        for (int i = 0; i < numSamples; ++i)
        {
            const double t = (double) i / 44100.0;
            const float v = 1.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * t);

            tone.setSample (0, i, v);
            tone.setSample (1, i, v);
        }

        juce::AudioBuffer<float> block (2, blockSize);

        for (int start = 0; start < numSamples; start += blockSize)
        {
            const int n = juce::jmin (blockSize, numSamples - start);
            float peak = 0.0f;

            for (int ch = 0; ch < 2; ++ch)
            {
                block.copyFrom (ch, 0, tone, ch, start, n);

                for (int i = 0; i < n; ++i)
                    peak = juce::jmax (peak, std::abs (block.getSample (ch, i)));
            }

            autoGain.process (block, peak, true);

            for (int ch = 0; ch < 2; ++ch)
                processed.copyFrom (ch, start, block, ch, 0, n);
        }

        float joinStep = 0.0f;
        float steadyStep = 0.0f;

        for (int i = 1; i < numSamples; ++i)
        {
            const float step = std::abs (processed.getSample (0, i) - processed.getSample (0, i - 1));

            if (i % blockSize == 0)
                joinStep = juce::jmax (joinStep, step);
            else
                steadyStep = juce::jmax (steadyStep, step);
        }

        check (joinStep <= 1.2f * steadyStep + 0.002f,
               "auto gain keeps the block joins smooth");
    }

    //== Heavy modulation stays finite and audible ==========================
    {
        const auto buffer = renderNoteChange (44100.0, 57, 1.5, 64, 0.4,
            [] (auto& a)
            {
                setParameter (a, "osc1_wave", 2.0f);
                setParameter (a, "osc2_level", 0.4f);
                setParameter (a, "osc3_level", 0.3f);
                setParameter (a, "osc1_sub", 0.3f);
                setParameter (a, "osc2_noise", 0.1f);
                setParameter (a, "fm_2to1", 0.5f);
                setParameter (a, "unison_voices", 3.0f);
                setParameter (a, "unison_detune", 12.0f);
                setParameter (a, "filter_type", 1.0f);
                setParameter (a, "filter_cutoff", 1200.0f);
                setParameter (a, "filter_env_amt", 0.8f);
                setParameter (a, "lfo_filter_amt", 0.5f);
                setParameter (a, "modSrc1", 0.0f);
                setParameter (a, "modDest1", 1.0f);
                setParameter (a, "modDepth1", 0.6f);
                setParameter (a, "modSrc2", 1.0f);
                setParameter (a, "modDest2", 5.0f);
                setParameter (a, "modDepth2", 0.2f);
            },
            [] (auto& a)
            {
                setParameter (a, "filter_type", 4.0f);
                setParameter (a, "filter_cutoff", 3000.0f);
                setParameter (a, "unison_voices", 7.0f);
                setParameter (a, "osc1_sub", 0.9f);
                setParameter (a, "osc3_noise", 0.5f);
            });

        check (finiteAndBounded (buffer, 4.0f), "heavy modulation stays finite and bounded");
        check (rmsBetween (buffer, 44100.0, 0.1, 1.4) > 0.05, "heavy modulation stays audible");
    }

    //== Per-voice analog drift ===============================================
    // A held A4 must stay in tune, but its pitch must move a little over time.
    const auto driftBuffer = renderNote (44100.0, 69, 9.0);
    check (rmsBetween (driftBuffer, 44100.0, 0.5, 8.5) > 0.1, "drift render is not silent");

    double driftMinPitch = 1.0e9;
    double driftMaxPitch = 0.0;

    for (int w = 0; w < 8; ++w)
    {
        const double pitch = autocorrelationPitchHz (driftBuffer, 44100.0,
                                                     0.5 + w, 1.5 + w, 441.0);
        driftMinPitch = juce::jmin (driftMinPitch, pitch);
        driftMaxPitch = juce::jmax (driftMaxPitch, pitch);
        check (near (pitch, 441.0, 1.5), "drift keeps A4 in tune");
    }

    check (driftMaxPitch - driftMinPitch > 0.05, "drift moves a held note");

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

    //== Session state round-trip (host project reopen) ======================
    // A host saves the whole plug-in state, then on reopen replaces the state
    // and restores the program. The edited patch and its preset identity must
    // both survive, or project reopening pulls the wrong instrument.
    {
        TestProcessor proc;
        juce::AudioProcessorValueTreeState apvts (proc, nullptr, "PARAMETERS",
                                                  smoove::params::createLayout());

        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                       .getChildFile ("SmooveStateRoundTripTests");
        dir.deleteRecursively();
        check (dir.createDirectory().wasOk(), "create state round-trip folder");

        int savedIndex = -1;
        juce::String savedName;
        juce::ValueTree savedTree;

        {
            PresetManager presets (apvts, dir);
            presets.loadPreset (3);
            setParameter (apvts, "filter_cutoff", 1234.0f);

            savedIndex = presets.getCurrentPresetIndex();
            savedName  = presets.getCurrentPresetName();

            // Mirror FMSynthAudioProcessor::getStateInformation().
            savedTree = apvts.copyState();
            savedTree.setProperty ("presetName", savedName, nullptr);
            savedTree.setProperty ("presetIndex", savedIndex, nullptr);
            savedTree.setProperty ("presetIsUser", presets.isCurrentPresetUser(), nullptr);
            savedTree.setProperty ("presetFormat", PresetManager::presetFormatVersion, nullptr);
        }

        // A fresh instance starts on Init. The host then restores the state.
        {
            PresetManager presets (apvts, dir);

            apvts.replaceState (savedTree);
            presets.restoreFromState (savedTree);

            check (presets.getCurrentPresetIndex() == savedIndex,
                   "reopen keeps the preset slot");
            check (presets.getCurrentPresetName() == savedName,
                   "reopen keeps the preset name");
            check (near (parameterValue (apvts, "filter_cutoff"), 1234.0, 0.5),
                   "reopen keeps the edited parameter");
        }

        dir.deleteRecursively();
    }

    //== Factory patch bank ==================================================
    checkFactoryPatches();

    //== Wave dropdowns show the loaded preset ===============================
    // The editor builds each wave box by filling its item list and then
    // attaching it to the parameter. If the order is reversed, the box keeps
    // an empty selection and shows no wave. This checks the order the editor
    // now uses.
    {
        juce::ScopedJuceInitialiser_GUI gui;

        TestProcessor proc;
        juce::AudioProcessorValueTreeState apvts (proc, nullptr, "PARAMETERS",
                                                  smoove::params::createLayout());

        setParameter (apvts, "osc1_wave", 2.0f);

        juce::ComboBox box;

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (
                apvts.getParameter ("osc1_wave")))
            box.addItemList (choice->choices, 1);

        auto attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            apvts, "osc1_wave", box);

        check (box.getSelectedItemIndex() == 2, "wave dropdown starts on the preset wave");
        check (box.getText() == "Saw", "wave dropdown shows the preset wave name");

        // Every factory patch must reach the box, not only the DSP parameter.
        SynthPresets::applyPresetToAPVTS (5, apvts);

        const auto& patch = SynthPresets::kFactoryPresets[5];
        check (juce::roundToInt (parameterValue (apvts, "osc1_wave")) == patch.osc1.wave,
               "new preset sets the osc 1 wave parameter");
    }

    if (failures == 0)
        std::printf ("All Smoove DSP checks passed.\n");

    return failures == 0 ? 0 : 1;
}
