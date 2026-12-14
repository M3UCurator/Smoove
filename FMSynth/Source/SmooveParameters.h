#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "FxParameters.h"
#include "EqualizerPanParameters.h"
#include "SmooveModMatrix.h"
#include "SynthVoice.h"

//==============================================================================
namespace smoove::params
{
    /** The complete Smoove parameter set, shared by the processor and the
        offline tests so both always see the same IDs, ranges and defaults. */
    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        const auto pid = [] (const char* text) { return juce::ParameterID { text, 1 }; };

        const auto makeRange = [] (float minV, float maxV, float skewCentre = -1.0f)
        {
            juce::NormalisableRange<float> range (minV, maxV);

            if (skewCentre > 0.0f)
                range.setSkewForCentre (skewCentre);

            return range;
        };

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
            addFloat  ((prefix + "_sub").toRawUTF8(), "Osc " + num + " Sub",
                       makeRange (0.0f, 1.0f), 0.0f);
            addFloat  ((prefix + "_noise").toRawUTF8(), "Osc " + num + " Noise",
                       makeRange (0.0f, 1.0f), 0.0f);
        }

        addBool  ("osc_sync", "Osc Sync", false);
        addFloat ("pulse_width", "Pulse Width", makeRange (0.05f, 0.95f), 0.5f);

        //== FM matrix ============================================================
        addFloat ("fm_2to1", "FM 2 > 1", makeRange (0.0f, 1.0f), 0.0f);
        addFloat ("fm_3to2", "FM 3 > 2", makeRange (0.0f, 1.0f), 0.0f);
        addFloat ("fm_3to1", "FM 3 > 1", makeRange (0.0f, 1.0f), 0.0f);
        addFloat ("fm_env_depth", "FM Env Depth", makeRange (0.0f, 1.0f), 0.0f);

        //== Unison ===============================================================
        layout.add (std::make_unique<juce::AudioParameterChoice> (pid ("unison_voices"), "Unison Voices",
                   juce::StringArray { "Off", "1", "2", "3", "4", "5", "6", "7", "8" }, 1));
        addFloat ("unison_detune", "Unison Detune", makeRange (0.0f, 50.0f), 12.0f, "ct");
        addFloat ("unison_spread", "Unison Spread", makeRange (0.0f, 1.0f), 0.5f);

        //== Filter ===============================================================
        addChoice ("filter_type", "Filter Type", { "LP 12", "LP 24", "BP 12", "HP 12", "NOTCH", "COMB" }, 0);
        addFloat  ("filter_cutoff", "Cutoff", makeRange (20.0f, 20000.0f, 1000.0f), 8000.0f, "Hz");
        addFloat  ("filter_res", "Resonance", makeRange (0.0f, 1.0f), 0.15f);
        addFloat  ("filter_env_amt", "Filter Env", makeRange (-1.0f, 1.0f), 0.0f);
        addFloat  ("filter_key_track", "Key Track", makeRange (0.0f, 1.0f), 0.0f);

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
        // Amp ADSR is stored in the units the controls show: milliseconds and
        // percent. A skew below 1 gives fine control in the 10..400 ms zone
        // where plucks and electric pianos live.
        addFloat ("amp_attack",  "Amp Attack",
                  juce::NormalisableRange<float> (1.0f, 5000.0f, 0.1f, 0.35f), 2.0f, "ms");
        addFloat ("amp_decay",   "Amp Decay",
                  juce::NormalisableRange<float> (1.0f, 5000.0f, 0.1f, 0.35f), 225.0f, "ms");
        addFloat ("amp_sustain", "Amp Sustain",
                  juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 26.0f, "%");
        addFloat ("amp_release", "Amp Release",
                  juce::NormalisableRange<float> (1.0f, 8000.0f, 0.1f, 0.35f), 400.0f, "ms");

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

        addBool  ("auto_gain", "Auto Gain", true);

        // Declick fade-in time for the combined oscillator output. 0 disables it.
        addFloat ("declick_time", "Declick", makeRange (0.0f, 50.0f), 3.0f, "ms");

        //== Four-stage FX chain: tone & grit, chorus, delay, master polish ======
        smoove::params::addFxParameters (layout);

        //== Equalizer / Pan stage ============================================
        smoove::dsp::addEqualizerPanParameters (layout);

        return layout;
    }
    /** Sessions and user presets written before format 3 store the amp
        envelope in seconds and the sustain as 0..1. Convert those values once
        on load so an old project keeps its envelope shape. */
    inline void convertLegacyAdsrUnits (juce::AudioProcessorValueTreeState& apvts,
                                        const juce::ValueTree& tree)
    {
        if ((int) tree.getProperty ("presetFormat", 1) >= 3)
            return;

        static const char* timeIds[] = { "amp_attack", "amp_decay", "amp_release" };

        for (auto* id : timeIds)
        {
            const auto child = tree.getChildWithProperty ("id", id);
            auto* p = apvts.getParameter (id);

            if (! child.isValid() || p == nullptr)
                continue;

            const auto& range = p->getNormalisableRange();
            const float ms = juce::jlimit (range.start, range.end,
                                           (float) child.getProperty ("value") * 1000.0f);
            p->setValueNotifyingHost (range.convertTo0to1 (range.snapToLegalValue (ms)));
        }

        if (const auto child = tree.getChildWithProperty ("id", "amp_sustain"); child.isValid())
        {
            if (auto* p = apvts.getParameter ("amp_sustain"))
            {
                const auto& range = p->getNormalisableRange();
                const float percent = juce::jlimit (0.0f, 100.0f,
                                                    (float) child.getProperty ("value") * 100.0f);
                p->setValueNotifyingHost (range.convertTo0to1 (range.snapToLegalValue (percent)));
            }
        }
    }
} // namespace smoove::params
