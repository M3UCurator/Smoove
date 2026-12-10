#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>

#include "SmooveAutoGain.h"
#include "SmooveFxChain.h"
#include "SmooveParameters.h"
#include "SynthVoice.h"

#if JUCE_WINDOWS
 #define NOMINMAX
 #include <Windows.h>
 #include <psapi.h>
 #pragma comment (lib, "psapi.lib")
#endif

//==============================================================================
// Offline "lightweight VST" check.
//
// It runs the same engine path as the plug-in (voices -> FX rack -> auto gain)
// with no GUI and no host, then reports:
//   * how much real time one second of audio takes (CPU profile), and
//   * how many bytes the engine holds (RAM profile).
//
// Each stage runs in its own child process, so the RAM delta is measured from
// a clean process start and is not polluted by a previous stage.
//==============================================================================
namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int    blockSize  = 256;

    struct StubProcessor : juce::AudioProcessor
    {
        StubProcessor()
            : AudioProcessor (BusesProperties().withOutput ("Output",
                                                            juce::AudioChannelSet::stereo(), true))
        {
        }

        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}

        juce::AudioProcessorEditor* createEditor() override          { return nullptr; }
        bool hasEditor() const override                              { return false; }
        const juce::String getName() const override                  { return "SmoovePerf"; }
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
    };

    void setParameter (juce::AudioProcessorValueTreeState& apvts, const char* id, float plain)
    {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        {
            const auto& range = p->getNormalisableRange();
            p->setValueNotifyingHost (range.convertTo0to1 (range.snapToLegalValue (plain)));
        }
    }

    std::size_t residentBytes()
    {
      #if JUCE_LINUX || JUCE_ANDROID
        std::FILE* f = std::fopen ("/proc/self/statm", "r");

        if (f == nullptr)
            return 0;

        long totalPages = 0;
        long residentPages = 0;
        const int got = std::fscanf (f, "%ld %ld", &totalPages, &residentPages);
        std::fclose (f);

        if (got != 2)
            return 0;

        const long pageSize = (long) juce::SystemStats::getPageSize();
        return (std::size_t) juce::jmax (0L, residentPages * pageSize);
      #elif JUCE_WINDOWS
        PROCESS_MEMORY_COUNTERS info {};
        info.cb = sizeof (info);

        if (GetProcessMemoryInfo (GetCurrentProcess(), &info, sizeof (info)))
            return (std::size_t) info.WorkingSetSize;

        return 0;
      #else
        return 0;
      #endif
    }

    struct Stage
    {
        const char* name;
        int   voices;
        int   unison;
        bool  fullFx;
        bool  fm;
        double seconds;
        double minRealtimeFactor;
        std::size_t maxEngineBytes;
    };

    const Stage kStages[] =
    {
        { "16 voices, 1 oscillator",                16, 1, false, false, 4.0, 1.2, 8u * 1024u * 1024u },
        { "8 voices, unison 4, full FX",            8, 4, true,  false, 4.0, 0.8, 8u * 1024u * 1024u },
        { "16 voices, unison 8, 3 oscillators + FM", 16, 8, true, true, 3.0, 0.25, 8u * 1024u * 1024u }
    };

    void applyStage (juce::AudioProcessorValueTreeState& apvts, const Stage& stage)
    {
        setParameter (apvts, "osc1_level", 1.0f);
        setParameter (apvts, "osc2_level", stage.fm ? 0.3f : 0.0f);
        setParameter (apvts, "osc3_level", stage.fm ? 0.3f : 0.0f);
        setParameter (apvts, "fm_2to1", stage.fm ? 0.5f : 0.0f);
        setParameter (apvts, "fm_3to1", stage.fm ? 0.3f : 0.0f);
        setParameter (apvts, "unison_voices", (float) juce::jlimit (0, 8, stage.unison));
        setParameter (apvts, "unison_detune", 12.0f);
        setParameter (apvts, "filter_cutoff", 12000.0f);
        setParameter (apvts, "amp_attack", 0.002f);
        setParameter (apvts, "amp_sustain", 1.0f);
        setParameter (apvts, "vel_sens", 0.0f);

        setParameter (apvts, "chorusVoices", stage.fullFx ? 3.0f : 0.0f);
        setParameter (apvts, "chorusMix", stage.fullFx ? 0.35f : 0.0f);
        setParameter (apvts, "eqBypass", stage.fullFx ? 0.0f : 1.0f);
        setParameter (apvts, "delayBypass", stage.fullFx ? 0.0f : 1.0f);
        setParameter (apvts, "delayMix", stage.fullFx ? 0.3f : 0.0f);
        setParameter (apvts, "satType", stage.fullFx ? 1.0f : 0.0f);
        setParameter (apvts, "satDrive", stage.fullFx ? 0.5f : 0.0f);
    }

    smoove::dsp::FxChainParams fxParamsFor (const Stage& stage)
    {
        smoove::dsp::FxChainParams p;
        p.bpm = 120.0;

        if (! stage.fullFx)
        {
            p.chorusVoices = 0;
            p.chorusMix = 0.0f;
            p.eqBypass = true;
            p.delayBypass = true;
            p.satType = 0;
            p.satDrive = 0.0f;
            p.masterGain = -6.0f;
            return p;
        }

        p.chorusVoices = 3;
        p.chorusMix = 0.35f;
        p.eqBypass = false;
        p.eqLowGain = 3.0f;
        p.eqHighGain = 2.0f;
        p.delayBypass = false;
        p.delayMix = 0.3f;
        p.satType = 1;
        p.satDrive = 0.5f;
        p.masterGain = -4.0f;
        return p;
    }

    /** Runs one stage and prints its numbers. Used by the child process. */
    int runOneStage (int index)
    {
        const Stage& stage = kStages[index];

        StubProcessor proc;
        juce::AudioProcessorValueTreeState apvts (proc, nullptr, "PARAMETERS",
                                                  smoove::params::createLayout());
        applyStage (apvts, stage);

        const std::size_t before = residentBytes();

        juce::Synthesiser synth;

        for (int i = 0; i < stage.voices; ++i)
        {
            auto* voice = new SynthVoice();
            voice->cacheParameters (apvts);
            voice->prepare (sampleRate);
            synth.addVoice (voice);
        }

        synth.addSound (new SynthSound());
        synth.setCurrentPlaybackSampleRate (sampleRate);

        smoove::dsp::FxChain fx;
        const auto fxParams = fxParamsFor (stage);
        fx.prepare (sampleRate, blockSize);

        smoove::dsp::AutoGain autoGain;
        autoGain.prepare (sampleRate);

        static const int notes[] = { 36, 40, 43, 48, 52, 55, 60, 64,
                                     67, 72, 76, 79, 84, 88, 91, 96 };

        for (int i = 0; i < stage.voices; ++i)
            synth.noteOn (1, notes[i % (int) std::size (notes)], 0.8f);

        const std::size_t afterPrepare = residentBytes();

        const int blocks = (int) std::ceil (stage.seconds * sampleRate / (double) blockSize);
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        const auto started = std::chrono::steady_clock::now();

        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            synth.renderNextBlock (buffer, midi, 0, blockSize);
            fx.process (buffer, fxParams, 0.0f);
            autoGain.process (buffer, juce::jmax (fx.getPeakLeft(), fx.getPeakRight()), true);
        }

        const auto ended = std::chrono::steady_clock::now();

        const double wallSeconds = std::chrono::duration<double> (ended - started).count();
        const double audioSeconds = (double) blocks * (double) blockSize / sampleRate;
        const double factor = audioSeconds / juce::jmax (1.0e-6, wallSeconds);

        const std::size_t engineBytes = afterPrepare > before ? afterPrepare - before : 0;

        std::printf ("RESULT %d %.6f %llu\n", index, factor,
                     (unsigned long long) engineBytes);

        return 0;
    }
}

//==============================================================================
int main (int argc, char** argv)
{
    if (argc >= 3 && std::strcmp (argv[1], "--stage") == 0)
        return runOneStage (std::atoi (argv[2]));

    int failures = 0;

    const juce::File exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);

    for (int i = 0; i < (int) (sizeof (kStages) / sizeof (kStages[0])); ++i)
    {
        juce::ChildProcess child;
        const juce::String command = exe.getFullPathName().quoted()
                                    + " --stage " + juce::String (i);

        if (! child.start (command))
        {
            std::printf ("FAIL cannot start stage %d\n", i);
            ++failures;
            continue;
        }

        child.waitForProcessToFinish (300000);
        const juce::String output = child.readAllProcessOutput();

        const int resultPos = output.indexOf ("RESULT");
        const juce::String resultLine = (resultPos >= 0)
            ? output.substring (resultPos) : output;

        double factor = 0.0;
        unsigned long long bytes = 0;
        const int parsed = std::sscanf (resultLine.toRawUTF8(), "RESULT %*d %lf %llu",
                                        &factor, &bytes);

        if (parsed != 2)
        {
            std::printf ("FAIL stage %d output: %s\n", i, output.toRawUTF8());
            ++failures;
            continue;
        }

        const double cpuPercent = 100.0 / juce::jmax (0.01, factor);

        std::printf ("%-42s %6.2fx real time  %6.1f%% CPU  %5.2f MB engine RAM\n",
                     kStages[i].name, factor, cpuPercent,
                     (double) bytes / (1024.0 * 1024.0));

        if (factor < kStages[i].minRealtimeFactor)
        {
            std::printf ("FAIL %s: CPU budget\n", kStages[i].name);
            ++failures;
        }

        if (bytes > kStages[i].maxEngineBytes)
        {
            std::printf ("FAIL %s: RAM budget\n", kStages[i].name);
            ++failures;
        }
    }

    if (failures == 0)
        std::printf ("All lightweight profile checks passed.\n");

    return failures == 0 ? 0 : 1;
}
