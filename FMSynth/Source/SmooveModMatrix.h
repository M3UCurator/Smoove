#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

namespace smoove::dsp
{
    enum class ModSource : int
    {
        Lfo1 = 0,
        ModEnv,
        ModWheel,
        Velocity,
        Count
    };

    enum class ModDest : int
    {
        Off = 0,
        FilterCutoff,
        FilterRes,
        Osc1Pitch,
        Osc2Pitch,
        Osc3Pitch,
        Fm2to1,
        Detune,
        Drive,
        FxMix,
        AmpLevel,
        Count
    };

    /** The shared source/destination label strings. The APVTS choice order and
        the UI combo boxes must both follow these arrays. */
    inline const juce::StringArray& modSourceNames()
    {
        static const juce::StringArray names { "LFO 1", "MOD ENV", "MOD WHEEL", "VELOCITY" };
        return names;
    }

    inline const juce::StringArray& modDestinationNames()
    {
        static const juce::StringArray names {
            "OFF", "FILTER CUTOFF", "FILTER RES",
            "OSC 1 PITCH", "OSC 2 PITCH", "OSC 3 PITCH",
            "FM 2>1", "DETUNE", "DRIVE", "FX MIX", "AMP LEVEL"
        };
        return names;
    }

    struct ModSources
    {
        float lfo = 0.0f;       // -1 .. +1
        float modEnv = 0.0f;    // 0 .. 1
        float modWheel = 0.0f;  // 0 .. 1
        float velocity = 0.0f;  // 0 .. 1
    };

    struct ModDestinations
    {
        float filterCutoffOct = 0.0f;
        float filterRes = 0.0f;
        float oscPitchSemis[3] { 0.0f, 0.0f, 0.0f };
        float fm21 = 0.0f;
        float detuneCents = 0.0f;
        float drive = 0.0f;
        float fxMix = 0.0f;
        float ampLevel = 0.0f;

        void clear() noexcept
        {
            filterCutoffOct = 0.0f;
            filterRes = 0.0f;
            oscPitchSemis[0] = oscPitchSemis[1] = oscPitchSemis[2] = 0.0f;
            fm21 = 0.0f;
            detuneCents = 0.0f;
            drive = 0.0f;
            fxMix = 0.0f;
            ampLevel = 0.0f;
        }
    };

    /** Four-row, source-agnostic matrix. evaluate() allocates nothing and only
        reads atomics, so it is safe on the audio thread. */
    class ModMatrix
    {
    public:
        static constexpr int numRows = 4;

        void cacheParameters (juce::AudioProcessorValueTreeState& apvts)
        {
            for (int i = 0; i < numRows; ++i)
            {
                const auto suffix = juce::String (i + 1);
                auto& row = rows[(size_t) i];
                row.source = apvts.getRawParameterValue ("modSrc" + suffix);
                row.dest   = apvts.getRawParameterValue ("modDest" + suffix);
                row.depth  = apvts.getRawParameterValue ("modDepth" + suffix);
            }
        }

        void evaluate (const ModSources& sources, ModDestinations& out) const noexcept
        {
            out.clear();

            for (const auto& row : rows)
            {
                if (row.depth == nullptr || row.dest == nullptr || row.source == nullptr)
                    continue;

                const float depth = row.depth->load();

                if (depth == 0.0f)
                    continue;

                const int destIndex = (int) row.dest->load();

                if (destIndex <= (int) ModDest::Off || destIndex >= (int) ModDest::Count)
                    continue;

                const float amount = sourceValue (sources, (int) row.source->load()) * depth;

                switch ((ModDest) destIndex)
                {
                    case ModDest::FilterCutoff: out.filterCutoffOct += amount * 3.0f; break;
                    case ModDest::FilterRes:    out.filterRes += amount; break;
                    case ModDest::Osc1Pitch:    out.oscPitchSemis[0] += amount * 12.0f; break;
                    case ModDest::Osc2Pitch:    out.oscPitchSemis[1] += amount * 12.0f; break;
                    case ModDest::Osc3Pitch:    out.oscPitchSemis[2] += amount * 12.0f; break;
                    case ModDest::Fm2to1:       out.fm21 += amount; break;
                    case ModDest::Detune:       out.detuneCents += amount * 50.0f; break;
                    case ModDest::Drive:        out.drive += amount; break;
                    case ModDest::FxMix:        out.fxMix += amount; break;
                    case ModDest::AmpLevel:     out.ampLevel += amount; break;
                    default: break;
                }
            }
        }

        /** Reads one row for UI/logging without evaluating the whole matrix. */
        bool getRow (int index, int& source, int& dest, float& depth) const noexcept
        {
            if (! juce::isPositiveAndBelow (index, numRows))
                return false;

            const auto& row = rows[(size_t) index];

            if (row.source == nullptr || row.dest == nullptr || row.depth == nullptr)
                return false;

            source = (int) row.source->load();
            dest   = (int) row.dest->load();
            depth  = row.depth->load();
            return true;
        }

    private:
        static float sourceValue (const ModSources& s, int index) noexcept
        {
            switch ((ModSource) index)
            {
                case ModSource::Lfo1:     return s.lfo;
                case ModSource::ModEnv:   return s.modEnv;
                case ModSource::ModWheel: return s.modWheel;
                case ModSource::Velocity: return s.velocity;
                default:                  return 0.0f;
            }
        }

        struct Row
        {
            std::atomic<float>* source = nullptr;
            std::atomic<float>* dest = nullptr;
            std::atomic<float>* depth = nullptr;
        };

        std::array<Row, numRows> rows {};
    };
}
