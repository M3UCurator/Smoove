/*
    Plugin-level checks that need the real FMSynthAudioProcessor and its editor.

    Two areas:
      1. Host order. A host restores the state, then sets the program. It may
         also set the program first. Both orders must keep the saved session.
      2. Editor wave menus. The real editor must show the wave of every factory
         preset, not a blank or a stale entry.
*/

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>
#include <cstdio>
#include <memory>

#include "PluginEditor.h"
#include "PluginProcessor.h"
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

    float parameterValue (FMSynthAudioProcessor& processor, const char* id)
    {
        if (auto* p = processor.apvts.getRawParameterValue (id))
            return p->load();

        return -1.0f;
    }

    void setParameter (FMSynthAudioProcessor& processor, const char* id, float plain)
    {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (processor.apvts.getParameter (id)))
        {
            const auto& range = p->getNormalisableRange();
            p->setValueNotifyingHost (range.convertTo0to1 (range.snapToLegalValue (plain)));
        }
    }

    /** Renders a short note and returns its peak level. Proves the restored
        patch still makes sound, not only that the values match. */
    float renderPeak (FMSynthAudioProcessor& processor)
    {
        processor.setPlayConfigDetails (0, 2, 48000.0, 512);
        processor.prepareToPlay (48000.0, 512);

        float peak = 0.0f;
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);

        for (int block = 0; block < 8; ++block)
        {
            buffer.clear();
            processor.processBlock (buffer, midi);
            midi.clear();

            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                peak = juce::jmax (peak, buffer.getMagnitude (channel, 0, buffer.getNumSamples()));
        }

        processor.releaseResources();
        return peak;
    }

    /** Writes a short single-cycle sine WAV for the wavetable session tests. */
    juce::File writeTestSineWav (const juce::File& file)
    {
        file.deleteFile();

        juce::WavAudioFormat wav;
        auto out = file.createOutputStream();

        if (out == nullptr)
            return {};

        auto* rawWriter = wav.createWriterFor (out.get(), 44100.0, 1, 16, {}, 0);

        if (rawWriter == nullptr)
            return {};

        out.release();
        std::unique_ptr<juce::AudioFormatWriter> writer (rawWriter);

        juce::AudioBuffer<float> buffer (1, 200);

        for (int i = 0; i < 200; ++i)
            buffer.setSample (0, i, 0.5f * std::sin (juce::MathConstants<float>::twoPi
                                                     * (float) i / 200.0f));

        writer->writeFromAudioSampleBuffer (buffer, 0, 200);
        return file;
    }

    juce::Component* findDeep (juce::Component& root, const juce::String& id)
    {
        if (root.getComponentID() == id)
            return &root;

        for (int i = 0; i < root.getNumChildComponents(); ++i)
            if (auto* found = findDeep (*root.getChildComponent (i), id))
                return found;

        return nullptr;
    }

    juce::ComboBox* waveBox (juce::AudioProcessorEditor& editor, int oscillator)
    {
        return dynamic_cast<juce::ComboBox*> (
            findDeep (editor, "osc" + juce::String (oscillator) + "_wave"));
    }

    void checkWaveBoxes (juce::AudioProcessorEditor& editor, const SynthPresets::FMPresetData& patch,
                         const char* what)
    {
        const SynthPresets::Osc* oscillators[3] = { &patch.osc1, &patch.osc2, &patch.osc3 };

        for (int i = 0; i < 3; ++i)
        {
            auto* box = waveBox (editor, i + 1);

            if (box == nullptr)
            {
                std::printf ("FAIL %s: no wave box for osc %d\n", what, i + 1);
                ++failures;
                continue;
            }

            checkText (box->getText(),
                       fm3::waveformNames()[oscillators[i]->wave],
                       what);
        }
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    //== Host order: state first, then the program ==========================
    {
        FMSynthAudioProcessor original;

        const int sessionPreset = 3;
        original.presetManager.loadPreset (sessionPreset);

        const float presetCutoff = parameterValue (original, "filter_cutoff");
        const float editedCutoff = near (presetCutoff, 1234.0) ? 4321.0f : 1234.0f;

        setParameter (original, "filter_cutoff", editedCutoff);
        setParameter (original, "osc1_wave", 2.0f); // saw
        setParameter (original, "osc2_wave", 1.0f); // triangle
        setParameter (original, "osc3_wave", 3.0f); // square

        const int savedIndex = original.getCurrentProgram();
        const juce::String savedName = original.getProgramName (savedIndex);

        juce::MemoryBlock state;
        original.getStateInformation (state);
        check (state.getSize() > 0, "session state is not empty");

        FMSynthAudioProcessor reopened;
        reopened.setStateInformation (state.getData(), (int) state.getSize());

        check (reopened.getCurrentProgram() == savedIndex,
               "reopen restores the program index");
        checkText (reopened.getProgramName (reopened.getCurrentProgram()), savedName,
                   "reopen restores the preset name");
        check (near (parameterValue (reopened, "filter_cutoff"), editedCutoff, 0.5),
               "reopen restores the edited cutoff before the host sets the program");

        // The host sets the saved program after restoring the state.
        reopened.setCurrentProgram (savedIndex);

        check (near (parameterValue (reopened, "filter_cutoff"), editedCutoff, 0.5),
               "host program after state keeps the restored cutoff");
        check (juce::roundToInt (parameterValue (reopened, "osc1_wave")) == 2
                 && juce::roundToInt (parameterValue (reopened, "osc2_wave")) == 1
                 && juce::roundToInt (parameterValue (reopened, "osc3_wave")) == 3,
               "host program after state keeps the restored waves");
        check (juce::roundToInt (parameterValue (reopened, "osc1_wave")) == 2,
               "host program after state does not reload the factory patch");

        check (renderPeak (reopened) > 0.001f,
               "reopened restored patch renders sound");

        // A later program change must still load, so the guard is not sticky.
        const int otherIndex = (savedIndex + 17) % original.getNumPrograms();
        FMSynthAudioProcessor reference;
        reference.presetManager.loadPreset (otherIndex);
        const juce::String otherName = reference.presetManager.getCurrentPresetName();
        const float otherCutoff = parameterValue (reference, "filter_cutoff");

        reopened.setCurrentProgram (otherIndex);

        checkText (reopened.getProgramName (reopened.getCurrentProgram()), otherName,
                   "a later program change still loads the new preset");
        check (near (parameterValue (reopened, "filter_cutoff"), otherCutoff, 0.5),
               "a later program change applies the new preset values");
    }

    //== Host order: program first, then the state ==========================
    {
        FMSynthAudioProcessor original;
        original.presetManager.loadPreset (5);

        const float presetCutoff = parameterValue (original, "filter_cutoff");
        const float editedCutoff = near (presetCutoff, 777.0) ? 888.0f : 777.0f;
        setParameter (original, "filter_cutoff", editedCutoff);

        const int savedIndex = original.getCurrentProgram();
        const juce::String savedName = original.getProgramName (savedIndex);

        juce::MemoryBlock state;
        original.getStateInformation (state);

        FMSynthAudioProcessor reopened;
        reopened.setCurrentProgram (10); // the host picks a program first
        reopened.setStateInformation (state.getData(), (int) state.getSize());

        check (near (parameterValue (reopened, "filter_cutoff"), editedCutoff, 0.5),
               "state after a program keeps the restored cutoff");
        check (reopened.getCurrentProgram() == savedIndex,
               "state after a program restores the saved program index");
        checkText (reopened.getProgramName (reopened.getCurrentProgram()), savedName,
                   "state after a program restores the saved preset name");
        check (renderPeak (reopened) > 0.001f,
               "state after a program renders sound");
    }

    //== Old FX values migrate onto the four-stage chain ====================
    {
        FMSynthAudioProcessor source;

        juce::MemoryBlock current;
        source.getStateInformation (current);

        juce::MemoryBlock oldState;

        if (auto xml = juce::AudioProcessor::getXmlFromBinary (current.getData(),
                                                               (int) current.getSize()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);

            const juce::StringArray newFxIds {
                "chorus_on", "chorus_rate", "chorus_depth", "chorus_mix",
                "delay_on", "delay_sync", "delay_div", "delay_time",
                "delay_feedback", "delay_mix", "delay_ping_pong",
                "master_gain", "master_mode", "master_ceiling"
            };

            for (int i = tree.getNumChildren(); --i >= 0;)
            {
                const auto child = tree.getChild (i);

                if (child.hasType ("PARAM")
                     && newFxIds.contains (child.getProperty ("id").toString()))
                    tree.removeChild (i, nullptr);
            }

            auto addOld = [&tree] (const char* id, float value)
            {
                juce::ValueTree param ("PARAM");
                param.setProperty ("id", id, nullptr);
                param.setProperty ("value", value, nullptr);
                tree.appendChild (param, nullptr);
            };

            // A session with every old FX stage set away from its default.
            addOld ("chorusMix", 0.4f);
            addOld ("chorusVoices", 3.0f);
            addOld ("chorusRate", 1.1f);
            addOld ("chorusDepth", 0.45f);
            addOld ("delayBypass", 0.0f);
            addOld ("delayMix", 0.5f);
            addOld ("delaySync", 1.0f);
            addOld ("delayDiv", 5.0f);      // 1/8 dotted in the old order
            addOld ("delayTime", 0.5f);
            addOld ("delayFeedback", 0.5f);
            addOld ("delayPingPong", 1.0f);
            addOld ("satType", 1.0f);
            addOld ("satDrive", 0.5f);
            addOld ("satTone", 0.25f);
            addOld ("eqBypass", 1.0f);
            addOld ("masterGain", -6.0f);
            addOld ("masterClip", 1.0f);
            addOld ("masterCeiling", -2.0f);

            if (auto oldXml = tree.createXml())
                juce::AudioProcessor::copyXmlToBinary (*oldXml, oldState);
        }

        check (oldState.getSize() > 0, "old session state is built");

        FMSynthAudioProcessor reopened;
        reopened.setStateInformation (oldState.getData(), (int) oldState.getSize());

        check (juce::roundToInt (parameterValue (reopened, "chorus_on")) == 1,
               "old chorus voices switch Chorus on");
        check (near (parameterValue (reopened, "chorus_mix"), 40.0f, 0.2f),
               "old chorus mix maps to percent");
        check (near (parameterValue (reopened, "chorus_rate"), 1.1f, 0.02f),
               "old chorus rate carries over");
        check (near (parameterValue (reopened, "chorus_depth"), 45.0f, 0.2f),
               "old chorus depth maps to percent");

        check (juce::roundToInt (parameterValue (reopened, "delay_on")) == 1,
               "an old active delay switches Delay on");
        check (near (parameterValue (reopened, "delay_mix"), 50.0f, 0.2f),
               "old delay mix maps to percent");
        check (juce::roundToInt (parameterValue (reopened, "delay_div")) == 2,
               "old 1/8 dotted maps to the new division");
        check (near (parameterValue (reopened, "delay_time"), 500.0f, 1.0f),
               "old delay seconds map to milliseconds");
        check (near (parameterValue (reopened, "delay_feedback"), 50.0f, 0.2f),
               "old delay feedback maps to percent");
        check (juce::roundToInt (parameterValue (reopened, "delay_ping_pong")) == 1,
               "old ping-pong carries over");

        check (near (parameterValue (reopened, "master_gain"), -6.0f, 0.1f),
               "old master gain carries over");
        check (juce::roundToInt (parameterValue (reopened, "master_mode")) == 1,
               "old master clip becomes the soft-clip mode");
        check (near (parameterValue (reopened, "master_ceiling"), -2.0f, 0.1f),
               "old master ceiling carries over");

        check (renderPeak (reopened) > 0.001f, "the migrated session renders sound");
    }

    //== A new session keeps its own FX values ==============================
    {
        FMSynthAudioProcessor original;
        setParameter (original, "chorus_mix", 12.0f);
        setParameter (original, "delay_div", 3.0f);
        setParameter (original, "master_ceiling", -2.5f);
        setParameter (original, "amp_attack", 7.0f);

        juce::MemoryBlock state;
        original.getStateInformation (state);

        FMSynthAudioProcessor reopened;
        reopened.setStateInformation (state.getData(), (int) state.getSize());

        check (near (parameterValue (reopened, "chorus_mix"), 12.0f, 0.2f),
               "a new session keeps its chorus mix");
        check (juce::roundToInt (parameterValue (reopened, "delay_div")) == 3,
               "a new session keeps its delay division");
        check (near (parameterValue (reopened, "master_ceiling"), -2.5f, 0.1f),
               "a new session keeps its master ceiling");
        check (near (parameterValue (reopened, "amp_attack"), 7.0f, 0.2f),
               "a new session keeps its amp attack in ms");
    }

    //== Amp envelope units migrate from an old session =====================
    {
        FMSynthAudioProcessor source;

        juce::MemoryBlock current;
        source.getStateInformation (current);

        juce::MemoryBlock legacyState;

        if (auto xml = juce::AudioProcessor::getXmlFromBinary (current.getData(),
                                                               (int) current.getSize()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);

            auto setOldValue = [&tree] (const char* id, float value)
            {
                auto child = tree.getChildWithProperty ("id", id);

                if (child.isValid())
                    child.setProperty ("value", value, nullptr);
            };

            // Format 2 stored seconds and a 0..1 sustain.
            tree.setProperty ("presetFormat", 2, nullptr);
            setOldValue ("amp_attack", 0.002f);
            setOldValue ("amp_decay", 0.2f);
            setOldValue ("amp_sustain", 0.26f);
            setOldValue ("amp_release", 0.5f);

            if (auto oldXml = tree.createXml())
                juce::AudioProcessor::copyXmlToBinary (*oldXml, legacyState);
        }

        check (legacyState.getSize() > 0, "legacy amp envelope state is built");

        FMSynthAudioProcessor reopened;
        reopened.setStateInformation (legacyState.getData(), (int) legacyState.getSize());

        check (near (parameterValue (reopened, "amp_attack"), 2.0f, 0.2f),
               "old attack seconds convert to milliseconds");
        check (near (parameterValue (reopened, "amp_decay"), 200.0f, 0.2f),
               "old decay seconds convert to milliseconds");
        check (near (parameterValue (reopened, "amp_sustain"), 26.0f, 0.2f),
               "old sustain converts to percent");
        check (near (parameterValue (reopened, "amp_release"), 500.0f, 0.2f),
               "old release seconds convert to milliseconds");
    }

    //== The real editor shows the wave of every factory preset =============
    {
        FMSynthAudioProcessor processor;
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());

        check (editor != nullptr, "the editor is created");

        if (editor != nullptr)
        {
            editor->setSize (1100, 780);

            for (size_t i = 0; i < SynthPresets::kFactoryPresets.size(); ++i)
            {
                processor.setCurrentProgram ((int) i);

                const auto& patch = SynthPresets::kFactoryPresets[i];

                if (i == 0)
                {
                    // Name the preset in the first failure only.
                    checkWaveBoxes (*editor, patch, "editor wave boxes show the loaded preset");
                }
                else
                {
                    for (int osc = 0; osc < 3; ++osc)
                    {
                        auto* box = waveBox (*editor, osc + 1);
                        const SynthPresets::Osc* oscillator = osc == 0 ? &patch.osc1
                                                             : osc == 1 ? &patch.osc2
                                                                        : &patch.osc3;

                        if (box == nullptr)
                            continue;

                        const auto expected = fm3::waveformNames()[oscillator->wave];

                        if (box->getText() != expected)
                        {
                            std::printf ("FAIL editor wave box %d for preset %d (%s): "
                                         "got \"%s\", expected \"%s\"\n",
                                         osc + 1, (int) i, patch.name,
                                         box->getText().toRawUTF8(), expected.toRawUTF8());
                            ++failures;
                        }
                    }
                }
            }
        }
    }

    //== Wavetable survives a host session round trip ========================
    {
        const auto wavFile = writeTestSineWav (
            juce::File::getSpecialLocation (juce::File::tempDirectory)
                .getChildFile ("smoove_session_wavetable.wav"));
        check (wavFile.existsAsFile(), "write session test wav");

        FMSynthAudioProcessor original;
        juce::String error;
        check (original.loadWavetable (wavFile, error), "load wavetable into the processor");
        setParameter (original, "osc1_wave", 5.0f);
        setParameter (original, "osc1_level", 1.0f);

        const auto tableBefore = original.wavetable.snapshot();
        check (tableBefore != nullptr, "the processor holds the loaded wavetable");

        const int savedIndex = original.getCurrentProgram();
        const int otherIndex = (savedIndex + 1) % original.getNumPrograms();

        juce::MemoryBlock state;
        original.getStateInformation (state);

        FMSynthAudioProcessor reopened;
        reopened.setStateInformation (state.getData(), (int) state.getSize());

        check (reopened.wavetable.hasTable(), "host state restores the wavetable");

        const auto tableAfter = reopened.wavetable.snapshot();

        if (tableBefore != nullptr && tableAfter != nullptr)
            check (near (tableAfter->sample (0.25f), tableBefore->sample (0.25f), 1.0e-4)
                   && near (tableAfter->sample (0.75f), tableBefore->sample (0.75f), 1.0e-4),
                   "host state restores the wavetable data");

        checkText (reopened.getWavetableName(), wavFile.getFileName(),
                   "host state restores the wavetable name");
        check (juce::roundToInt (parameterValue (reopened, "osc1_wave")) == 5,
               "host state restores the wavetable oscillator choice");
        check (renderPeak (reopened) > 0.001f, "the restored wavetable patch renders sound");

        // A factory program has no wavetable and must clear the loaded one.
        reopened.setCurrentProgram (otherIndex);
        check (! reopened.wavetable.hasTable(), "a factory program clears the wavetable");
        checkText (reopened.getWavetableName(), "", "a factory program clears the wavetable name");

        wavFile.deleteFile();
    }

    //== Wavetable preset: save, host reopen, and preset recall round trip ===
    {
        const auto tempRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                  .getChildFile ("smoove_wavetable_preset_roundtrip");
        tempRoot.deleteRecursively();
        const auto presetDir = tempRoot.getChildFile ("Presets");
        check (presetDir.createDirectory().wasOk(), "create wavetable preset folder");

        const auto wavFile = writeTestSineWav (tempRoot.getChildFile ("custom_wave.wav"));
        check (wavFile.existsAsFile(), "write wavetable preset test wav");

        const juce::String presetName = "Wavetable Custom";
        int savedIndex = -1;
        juce::MemoryBlock state;
        float tableQuarter = 0.0f;
        float tableThreeQuarter = 0.0f;

        {
            FMSynthAudioProcessor original (presetDir);
            juce::String error;
            check (original.loadWavetable (wavFile, error),
                   "load wavetable for the preset");
            setParameter (original, "osc1_wave", 5.0f);
            setParameter (original, "osc1_level", 1.0f);
            setParameter (original, "osc2_wave", 2.0f);
            setParameter (original, "osc2_level", 0.0f);
            setParameter (original, "osc3_wave", 1.0f);
            setParameter (original, "osc3_level", 0.0f);
            setParameter (original, "filter_cutoff", 2345.0f);

            check (original.presetManager.saveUserPreset (presetName),
                   "save the wavetable as a user preset");
            savedIndex = original.getCurrentProgram();
            check (savedIndex >= 64, "wavetable preset is in the user bank");
            checkText (original.presetManager.getCurrentPresetName(), presetName,
                       "saved wavetable preset becomes the current preset");
            check (original.presetManager.isCurrentPresetUser(),
                   "saved wavetable preset is a user preset");

            const auto presetFile = presetDir.getChildFile (presetName + ".xml");
            check (presetFile.existsAsFile(), "wavetable preset file exists");

            if (const auto table = original.wavetable.snapshot())
            {
                tableQuarter = table->sample (0.25f);
                tableThreeQuarter = table->sample (0.75f);
            }

            original.getStateInformation (state);
        }

        // Host reopens the session: state first, then the saved program index.
        {
            FMSynthAudioProcessor reopened (presetDir);
            std::unique_ptr<juce::AudioProcessorEditor> editor (reopened.createEditor());
            check (editor != nullptr, "the editor is created for the wavetable preset reopen");

            reopened.setStateInformation (state.getData(), (int) state.getSize());
            reopened.setCurrentProgram (savedIndex);

            checkText (reopened.presetManager.getCurrentPresetName(), presetName,
                       "host state restores the wavetable preset name");
            checkText (reopened.getProgramName (reopened.getCurrentProgram()), presetName,
                       "host program name is the wavetable preset");
            check (reopened.getCurrentProgram() == savedIndex,
                   "host state restores the wavetable preset slot");
            check (reopened.presetManager.isCurrentPresetUser(),
                   "restored wavetable preset is a user preset");
            check (juce::roundToInt (parameterValue (reopened, "osc1_wave")) == 5,
                   "host state restores osc 1 to Wavetable");
            check (juce::roundToInt (parameterValue (reopened, "osc2_wave")) == 2,
                   "host state restores the osc 2 wave choice");
            check (juce::roundToInt (parameterValue (reopened, "osc3_wave")) == 1,
                   "host state restores the osc 3 wave choice");
            check (near (parameterValue (reopened, "filter_cutoff"), 2345.0, 1.0),
                   "host state restores the wavetable preset parameter");
            check (reopened.wavetable.hasTable(),
                   "host state restores the wavetable held by the preset");
            checkText (reopened.getWavetableName(), wavFile.getFileName(),
                       "host state restores the preset wavetable name");

            if (const auto table = reopened.wavetable.snapshot())
                check (near (table->sample (0.25f), tableQuarter, 1.0e-4)
                       && near (table->sample (0.75f), tableThreeQuarter, 1.0e-4),
                       "host state restores the preset wavetable data");

            check (renderPeak (reopened) > 0.001f,
                   "the restored wavetable preset renders sound");

            if (editor != nullptr)
            {
                auto* wavLabel = dynamic_cast<juce::Label*> (
                    findDeep (*editor, "wav_name_label"));
                check (wavLabel != nullptr, "the reopened editor has the wavetable label");
                reopened.presetChangeBroadcaster.sendSynchronousChangeMessage();

                if (wavLabel != nullptr)
                    checkText (wavLabel->getText(), wavFile.getFileName(),
                               "the reopened editor shows the preset wavetable name");
            }
        }

        // A fresh processor recalls the wavetable preset directly from disk.
        {
            FMSynthAudioProcessor fresh (presetDir);
            check (! fresh.wavetable.hasTable(),
                   "a fresh processor starts without a wavetable");

            fresh.setCurrentProgram (savedIndex);

            checkText (fresh.presetManager.getCurrentPresetName(), presetName,
                       "user preset recall restores the wavetable preset name");
            check (fresh.getCurrentProgram() == savedIndex,
                   "user preset recall selects the wavetable preset slot");
            check (juce::roundToInt (parameterValue (fresh, "osc1_wave")) == 5,
                   "user preset recall selects Wavetable for osc 1");
            check (juce::roundToInt (parameterValue (fresh, "osc2_wave")) == 2,
                   "user preset recall restores the osc 2 wave choice");
            check (juce::roundToInt (parameterValue (fresh, "osc3_wave")) == 1,
                   "user preset recall restores the osc 3 wave choice");
            check (near (parameterValue (fresh, "filter_cutoff"), 2345.0, 1.0),
                   "user preset recall restores the preset parameter");
            check (fresh.wavetable.hasTable(),
                   "user preset recall loads the saved wavetable");
            checkText (fresh.getWavetableName(), wavFile.getFileName(),
                       "user preset recall restores the wavetable name");

            if (const auto table = fresh.wavetable.snapshot())
                check (near (table->sample (0.25f), tableQuarter, 1.0e-4)
                       && near (table->sample (0.75f), tableThreeQuarter, 1.0e-4),
                       "user preset recall restores the wavetable data");

            check (renderPeak (fresh) > 0.001f,
                   "the recalled wavetable preset renders sound");
        }

        tempRoot.deleteRecursively();
    }

    //== Reopen with the editor open shows the edited waves =================
    {
        FMSynthAudioProcessor original;
        original.presetManager.loadPreset (12);
        setParameter (original, "osc1_wave", 3.0f);
        setParameter (original, "osc2_wave", 0.0f);
        setParameter (original, "osc3_wave", 2.0f);

        const int savedIndex = original.getCurrentProgram();

        juce::MemoryBlock state;
        original.getStateInformation (state);

        FMSynthAudioProcessor reopened;
        std::unique_ptr<juce::AudioProcessorEditor> editor (reopened.createEditor());

        check (editor != nullptr, "the editor is created for the reopened session");

        if (editor != nullptr)
        {
            reopened.setStateInformation (state.getData(), (int) state.getSize());
            reopened.setCurrentProgram (savedIndex);

            auto* box1 = waveBox (*editor, 1);
            auto* box2 = waveBox (*editor, 2);
            auto* box3 = waveBox (*editor, 3);

            check (box1 != nullptr && box2 != nullptr && box3 != nullptr,
                   "the reopened editor has all three wave boxes");

            if (box1 != nullptr && box2 != nullptr && box3 != nullptr)
            {
                checkText (box1->getText(), "Square", "reopen shows the osc 1 wave");
                checkText (box2->getText(), "Sine", "reopen shows the osc 2 wave");
                checkText (box3->getText(), "Saw", "reopen shows the osc 3 wave");
            }
        }
    }

    //== Editor shows the Save All Presets button ============================
    {
        FMSynthAudioProcessor processor;
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
        check (editor != nullptr, "the editor is created for the save-all test");

        if (editor != nullptr)
        {
            auto* saveAllButton = dynamic_cast<juce::TextButton*> (
                findDeep (*editor, "save_all_presets_button"));
            check (saveAllButton != nullptr, "the editor has the Save All Presets button");

            if (saveAllButton != nullptr)
            {
                checkText (saveAllButton->getButtonText(), "All",
                           "Save All Presets button text");
                check (saveAllButton->onClick != nullptr,
                       "Save All Presets button has an action");
                check (saveAllButton->isVisible() && ! saveAllButton->getBounds().isEmpty(),
                       "Save All Presets button is visible and laid out");
            }

            auto* importButton = dynamic_cast<juce::TextButton*> (
                findDeep (*editor, "import_presets_button"));
            check (importButton != nullptr, "the editor has the Import Presets button");

            if (importButton != nullptr)
            {
                checkText (importButton->getButtonText(), "Imp",
                           "Import Presets button text");
                check (importButton->onClick != nullptr,
                       "Import Presets button has an action");
                check (importButton->isVisible() && ! importButton->getBounds().isEmpty(),
                       "Import Presets button is visible and laid out");
            }
        }
    }

    //== Editor shows the Load WAV button and the wavetable label ===========
    {
        const auto wavFile = writeTestSineWav (
            juce::File::getSpecialLocation (juce::File::tempDirectory)
                .getChildFile ("smoove_editor_wavetable.wav"));
        check (wavFile.existsAsFile(), "write editor test wav");

        FMSynthAudioProcessor processor;
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
        check (editor != nullptr, "the editor is created for the wavetable test");

        if (editor != nullptr)
        {
            auto* loadButton = dynamic_cast<juce::TextButton*> (
                findDeep (*editor, "load_wav_button"));
            auto* wavLabel = dynamic_cast<juce::Label*> (
                findDeep (*editor, "wav_name_label"));

            check (loadButton != nullptr, "the editor has the Load WAV button");
            check (wavLabel != nullptr, "the editor has the wavetable name label");

            if (loadButton != nullptr)
            {
                checkText (loadButton->getButtonText(), "Load WAV", "Load WAV button text");
                check (loadButton->onClick != nullptr, "Load WAV button has an action");
                check (loadButton->isVisible() && ! loadButton->getBounds().isEmpty(),
                       "Load WAV button is visible and laid out");
            }

            if (wavLabel != nullptr)
            {
                checkText (wavLabel->getText(), "No WAV", "wavetable label starts empty");

                juce::String error;
                check (processor.loadWavetable (wavFile, error),
                       "the editor test loads a wavetable");

                // The button callback sets the label directly; a preset change
                // uses the broadcaster, so deliver that message synchronously.
                processor.presetChangeBroadcaster.sendSynchronousChangeMessage();

                checkText (wavLabel->getText(), wavFile.getFileName(),
                           "wavetable label shows the loaded file name");

                const int other = (processor.getCurrentProgram() + 1) % processor.getNumPrograms();
                processor.setCurrentProgram (other);
                processor.presetChangeBroadcaster.sendSynchronousChangeMessage();

                checkText (wavLabel->getText(), "No WAV",
                           "wavetable label clears after a factory preset");
            }
        }

        wavFile.deleteFile();
    }

    if (failures == 0)
        std::printf ("All Smoove plug-in checks passed.\n");

    return failures == 0 ? 0 : 1;
}
