#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <vector>

namespace SynthPresets
{
    enum class Category
    {
        BAS, // Basses & Sub-Bass
        KEY, // Electric Pianos, Clavinet, Organs
        BEL, // Bells, Mallets & Tuned Percussion
        LED, // Mono & Poly Leads
        BRS, // Brass, Horns & Winds
        PAD, // Pads, Strings & Drones
        SEQ, // Arps, Stabs & Rhythmic Sequences
        PRC, // Drums & Unpitched Percussion
        SFX, // Sound Effects & Transitions
        INI  // Init / Utility Templates
    };

    inline juce::String categoryToString(Category cat)
    {
        switch (cat)
        {
            case Category::BAS: return "BAS";
            case Category::KEY: return "KEY";
            case Category::BEL: return "BEL";
            case Category::LED: return "LED";
            case Category::BRS: return "BRS";
            case Category::PAD: return "PAD";
            case Category::SEQ: return "SEQ";
            case Category::PRC: return "PRC";
            case Category::SFX: return "SFX";
            case Category::INI: return "INI";
            default:            return "INI";
        }
    }

    /** The standard category prefix legend shown when the browser is grouped. */
    inline juce::String categoryLegend(Category cat)
    {
        switch (cat)
        {
            case Category::BAS: return "BAS - Basses & Sub-Bass";
            case Category::KEY: return "KEY - Electric Pianos, Clavinet, Organs";
            case Category::BEL: return "BEL - Bells, Mallets & Tuned Percussion";
            case Category::LED: return "LED - Mono & Poly Leads";
            case Category::BRS: return "BRS - Brass, Horns & Winds";
            case Category::PAD: return "PAD - Pads, Strings & Drones";
            case Category::SEQ: return "SEQ - Arps, Stabs & Rhythmic Sequences";
            case Category::PRC: return "PRC - Drums & Unpitched Percussion";
            case Category::SFX: return "SFX - Sound Effects & Transitions";
            case Category::INI: return "INI - Init / Utility Templates";
            default:            return "INI - Init / Utility Templates";
        }
    }

    /** Display/grouping order for the categories. */
    inline constexpr std::array<Category, 10> kCategoryOrder = {
        Category::BAS, Category::KEY, Category::BEL, Category::LED, Category::BRS,
        Category::PAD, Category::SEQ, Category::PRC, Category::SFX, Category::INI
    };

    struct FMPresetData
    {
        int bankIndex;          // 0 = A, 1 = B, 2 = C, 3 = D
        int slotNumber;         // 1..16
        Category category;
        const char* name;

        // Core 4-Op / Carrier-Modulator FM Parameters (adapt IDs to your APVTS)
        int algorithm;          // 1..8
        float op1Ratio;         // Carrier 1 frequency ratio
        float op2Ratio;         // Modulator 2 frequency ratio
        float op3Ratio;         // Modulator 3 frequency ratio
        float op4Ratio;         // Modulator 4 frequency ratio
        float modIndex1;        // Primary modulation depth (0.0 .. 1.0)
        float modIndex2;        // Secondary modulation depth (0.0 .. 1.0)
        float feedback;         // Self-feedback amount (0.0 .. 1.0)
        float attackSec;        // Amp Attack (seconds)
        float decaySec;         // Amp Decay (seconds)
        float sustainLevel;     // Amp Sustain (0.0 .. 1.0)
        float releaseSec;       // Amp Release (seconds)
        float modDecaySec;      // Modulator Envelope Decay (seconds)
        float filterCutoffHz;   // Post-FM low-pass smoothing (Hz)
        float chorusMix;        // Stereo chorus / width (0.0 .. 1.0)
        float drive;            // Output saturation (0.0 .. 1.0)

        juce::String getFormattedSlot() const
        {
            const char bankChar = static_cast<char>('A' + bankIndex);
            return juce::String::formatted("%c%02d", bankChar, slotNumber);
        }

        juce::String getFullDisplayName() const
        {
            return getFormattedSlot() + " - " + juce::String(name);
        }
    };

    // Complete 64-Preset Factory Bank (4 Banks x 16 Slots)
    static constexpr std::array<FMPresetData, 64> kFactoryPresets = {{
        // =========================================================================
        // BANK A: Basses (BAS) - A01..A16
        // =========================================================================
        { 0,  1, Category::BAS, "BAS Solid Sub",        1, 1.0f, 1.0f, 1.0f, 1.0f, 0.08f, 0.00f, 0.05f, 0.004f, 0.35f, 0.85f, 0.08f, 0.15f,   850.0f, 0.00f, 0.15f },
        { 0,  2, Category::BAS, "BAS DX Classic",       1, 1.0f, 2.0f, 1.0f, 3.0f, 0.55f, 0.25f, 0.20f, 0.002f, 0.28f, 0.45f, 0.06f, 0.14f,  4200.0f, 0.05f, 0.12f },
        { 0,  3, Category::BAS, "BAS Lately",           2, 1.0f, 1.0f, 2.0f, 4.0f, 0.62f, 0.30f, 0.35f, 0.002f, 0.24f, 0.35f, 0.05f, 0.11f,  3600.0f, 0.10f, 0.20f },
        { 0,  4, Category::BAS, "BAS Rubber Funk",      2, 1.0f, 1.0f, 3.0f, 1.0f, 0.72f, 0.40f, 0.25f, 0.005f, 0.30f, 0.40f, 0.07f, 0.18f,  5000.0f, 0.08f, 0.15f },
        { 0,  5, Category::BAS, "BAS Log Drum",         3, 0.5f, 1.0f, 4.0f, 7.0f, 0.78f, 0.65f, 0.15f, 0.001f, 0.38f, 0.00f, 0.09f, 0.045f, 2800.0f, 0.00f, 0.25f },
        { 0,  6, Category::BAS, "BAS Donk Organ",       4, 1.0f, 2.0f, 3.0f, 4.0f, 0.50f, 0.45f, 0.10f, 0.002f, 0.20f, 0.05f, 0.05f, 0.09f,  4800.0f, 0.15f, 0.18f },
        { 0,  7, Category::BAS, "BAS Dirty Growl",      5, 1.0f, 1.0f, 2.0f, 1.5f, 0.88f, 0.70f, 0.82f, 0.008f, 0.45f, 0.75f, 0.10f, 0.35f,  6500.0f, 0.25f, 0.65f },
        { 0,  8, Category::BAS, "BAS Reese Detune",     5, 1.0f, 1.01f, 0.99f, 2.0f, 0.65f, 0.55f, 0.50f, 0.020f, 0.80f, 0.90f, 0.22f, 0.90f,  2400.0f, 0.60f, 0.40f },
        { 0,  9, Category::BAS, "BAS Upright Jazz",     1, 1.0f, 2.0f, 5.0f, 1.0f, 0.28f, 0.15f, 0.05f, 0.012f, 0.55f, 0.10f, 0.14f, 0.06f,  1400.0f, 0.00f, 0.08f },
        { 0, 10, Category::BAS, "BAS Fretless Sing",    1, 1.0f, 2.0f, 3.0f, 1.0f, 0.42f, 0.20f, 0.18f, 0.025f, 0.65f, 0.75f, 0.18f, 0.40f,  2900.0f, 0.25f, 0.10f },
        { 0, 11, Category::BAS, "BAS Acid Squelch",     2, 1.0f, 1.0f, 1.0f, 2.0f, 0.85f, 0.60f, 0.75f, 0.003f, 0.25f, 0.20f, 0.05f, 0.16f,  7200.0f, 0.00f, 0.45f },
        { 0, 12, Category::BAS, "BAS Sub Octave",       3, 0.5f, 1.0f, 2.0f, 1.0f, 0.45f, 0.20f, 0.22f, 0.004f, 0.40f, 0.80f, 0.08f, 0.25f,  2200.0f, 0.10f, 0.22f },
        { 0, 13, Category::BAS, "BAS Pluck House",      1, 1.0f, 1.0f, 2.0f, 3.0f, 0.68f, 0.35f, 0.30f, 0.001f, 0.18f, 0.00f, 0.04f, 0.08f,  3900.0f, 0.12f, 0.18f },
        { 0, 14, Category::BAS, "BAS Metal Industrial", 6, 1.0f, 1.41f, 2.76f, 1.0f, 0.90f, 0.75f, 0.85f, 0.005f, 0.35f, 0.65f, 0.08f, 0.22f,  8000.0f, 0.15f, 0.70f },
        { 0, 15, Category::BAS, "BAS LoFi Tape",        1, 1.0f, 1.0f, 2.0f, 1.0f, 0.34f, 0.12f, 0.15f, 0.010f, 0.45f, 0.70f, 0.12f, 0.20f,  1650.0f, 0.30f, 0.28f },
        { 0, 16, Category::BAS, "BAS Glide Drill 808",  1, 0.5f, 1.0f, 1.5f, 1.0f, 0.32f, 0.15f, 0.28f, 0.003f, 0.95f, 0.60f, 0.15f, 0.30f,  1500.0f, 0.00f, 0.55f },

        // =========================================================================
        // BANK B: Keys (KEY) & Bells (BEL) - B01..B16
        // =========================================================================
        { 1,  1, Category::KEY, "KEY Rhodes Tine",      3, 1.0f, 14.0f, 1.0f, 1.0f, 0.35f, 0.25f, 0.08f, 0.004f, 1.40f, 0.25f, 0.25f, 0.09f,  5500.0f, 0.35f, 0.10f },
        { 1,  2, Category::KEY, "KEY DX7 Ballad EP",    3, 1.0f, 14.0f, 1.0f, 2.0f, 0.48f, 0.38f, 0.12f, 0.005f, 1.80f, 0.30f, 0.35f, 0.14f,  7800.0f, 0.55f, 0.05f },
        { 1,  3, Category::KEY, "KEY Wurlitzer Bark",   2, 1.0f, 1.0f, 3.0f, 7.0f, 0.58f, 0.42f, 0.35f, 0.003f, 1.10f, 0.20f, 0.18f, 0.12f,  4600.0f, 0.20f, 0.32f },
        { 1,  4, Category::KEY, "KEY Dyno Bright EP",   3, 1.0f, 14.0f, 7.0f, 1.0f, 0.55f, 0.45f, 0.10f, 0.002f, 1.60f, 0.28f, 0.30f, 0.11f,  9500.0f, 0.45f, 0.06f },
        { 1,  5, Category::KEY, "KEY Clavinet Snap",    4, 1.0f, 1.0f, 2.0f, 4.0f, 0.74f, 0.55f, 0.45f, 0.001f, 0.45f, 0.15f, 0.06f, 0.15f,  6800.0f, 0.05f, 0.22f },
        { 1,  6, Category::KEY, "KEY Harpsichord",      4, 1.0f, 1.0f, 3.0f, 5.0f, 0.70f, 0.60f, 0.40f, 0.001f, 0.65f, 0.10f, 0.08f, 0.25f,  8500.0f, 0.15f, 0.08f },
        { 1,  7, Category::KEY, "KEY Drawbar Organ",    8, 0.5f, 1.0f, 2.0f, 3.0f, 0.30f, 0.25f, 0.15f, 0.006f, 0.10f, 1.00f, 0.08f, 0.03f,  5200.0f, 0.45f, 0.25f },
        { 1,  8, Category::KEY, "KEY LoFi Felt EP",     3, 1.0f, 7.0f, 1.0f, 1.0f, 0.22f, 0.15f, 0.05f, 0.015f, 1.20f, 0.20f, 0.28f, 0.07f,  2100.0f, 0.40f, 0.18f },
        { 1,  9, Category::BEL, "BEL Tubular Chime",    6, 1.0f, 1.414f, 2.828f, 3.5f, 0.68f, 0.52f, 0.15f, 0.002f, 2.80f, 0.00f, 0.65f, 1.40f, 10000.0f, 0.30f, 0.05f },
        { 1, 10, Category::BEL, "BEL Glockenspiel",     6, 2.0f, 5.4f, 8.2f, 1.0f, 0.50f, 0.40f, 0.05f, 0.001f, 0.90f, 0.00f, 0.35f, 0.25f, 12000.0f, 0.25f, 0.00f },
        { 1, 11, Category::BEL, "BEL Vibraphone",       3, 1.0f, 4.0f, 1.0f, 1.0f, 0.38f, 0.20f, 0.05f, 0.005f, 1.90f, 0.15f, 0.45f, 0.30f,  6000.0f, 0.40f, 0.02f },
        { 1, 12, Category::BEL, "BEL Marimba Wood",     3, 1.0f, 4.0f, 10.0f, 1.0f, 0.45f, 0.35f, 0.05f, 0.001f, 0.32f, 0.00f, 0.12f, 0.04f,  3800.0f, 0.15f, 0.05f },
        { 1, 13, Category::BEL, "BEL Kalimba Thumb",    3, 1.0f, 5.75f, 1.0f, 1.0f, 0.42f, 0.25f, 0.08f, 0.002f, 0.55f, 0.00f, 0.18f, 0.06f,  4500.0f, 0.20f, 0.04f },
        { 1, 14, Category::BEL, "BEL Glass Harmonica",  7, 1.0f, 3.0f, 5.0f, 7.0f, 0.30f, 0.28f, 0.00f, 0.180f, 1.50f, 0.70f, 0.60f, 0.90f, 11000.0f, 0.50f, 0.00f },
        { 1, 15, Category::BEL, "BEL Steel Pan",        5, 1.0f, 2.0f, 2.98f, 4.02f, 0.60f, 0.48f, 0.22f, 0.002f, 0.75f, 0.05f, 0.22f, 0.18f,  7400.0f, 0.25f, 0.10f },
        { 1, 16, Category::BEL, "BEL Music Box",        6, 2.0f, 7.0f, 11.0f, 1.0f, 0.44f, 0.30f, 0.00f, 0.001f, 0.70f, 0.00f, 0.28f, 0.12f, 11500.0f, 0.20f, 0.00f },

        // =========================================================================
        // BANK C: Leads (LED) & Brass/Winds (BRS) - C01..C16
        // =========================================================================
        { 2,  1, Category::BRS, "BRS FM Synth Brass",   2, 1.0f, 1.0f, 1.0f, 2.0f, 0.72f, 0.55f, 0.48f, 0.035f, 0.45f, 0.75f, 0.14f, 0.35f,  7500.0f, 0.35f, 0.15f },
        { 2,  2, Category::BRS, "BRS Stadium Fifths",   5, 1.0f, 1.5f, 1.0f, 2.0f, 0.78f, 0.62f, 0.55f, 0.045f, 0.55f, 0.82f, 0.18f, 0.42f,  8200.0f, 0.50f, 0.22f },
        { 2,  3, Category::BRS, "BRS Warm Horns",       2, 1.0f, 1.0f, 2.0f, 1.0f, 0.48f, 0.32f, 0.28f, 0.065f, 0.60f, 0.80f, 0.22f, 0.45f,  3400.0f, 0.30f, 0.08f },
        { 2,  4, Category::BRS, "BRS Air Flute",        7, 1.0f, 2.0f, 1.0f, 3.0f, 0.25f, 0.18f, 0.12f, 0.070f, 0.40f, 0.85f, 0.16f, 0.30f,  4800.0f, 0.25f, 0.02f },
        { 2,  5, Category::BRS, "BRS Solo Oboe",        2, 1.0f, 1.0f, 3.0f, 5.0f, 0.64f, 0.45f, 0.38f, 0.040f, 0.35f, 0.85f, 0.12f, 0.25f,  5600.0f, 0.15f, 0.06f },
        { 2,  6, Category::LED, "LED Vocal Formant",    5, 1.0f, 3.0f, 5.0f, 7.0f, 0.66f, 0.52f, 0.30f, 0.030f, 0.50f, 0.80f, 0.18f, 0.45f,  4400.0f, 0.40f, 0.12f },
        { 2,  7, Category::LED, "LED Screamer Solo",    1, 1.0f, 1.0f, 2.0f, 3.0f, 0.88f, 0.74f, 0.78f, 0.015f, 0.40f, 0.90f, 0.15f, 0.50f,  9800.0f, 0.30f, 0.45f },
        { 2,  8, Category::LED, "LED Sine Whistle",     1, 2.0f, 2.0f, 1.0f, 1.0f, 0.10f, 0.00f, 0.04f, 0.025f, 0.30f, 0.95f, 0.14f, 0.20f,  4000.0f, 0.20f, 0.04f },
        { 2,  9, Category::LED, "LED Pluck Trance",     4, 1.0f, 1.0f, 2.0f, 4.0f, 0.76f, 0.58f, 0.42f, 0.002f, 0.26f, 0.10f, 0.18f, 0.14f,  8800.0f, 0.55f, 0.15f },
        { 2, 10, Category::LED, "LED Metal Guitar",     1, 1.0f, 1.0f, 2.0f, 4.0f, 0.84f, 0.68f, 0.85f, 0.008f, 0.70f, 0.85f, 0.14f, 0.38f,  6200.0f, 0.25f, 0.68f },
        { 2, 11, Category::LED, "LED Vox Choir",        7, 1.0f, 2.0f, 4.0f, 6.0f, 0.46f, 0.38f, 0.20f, 0.140f, 0.80f, 0.88f, 0.35f, 0.75f,  4200.0f, 0.65f, 0.05f },
        { 2, 12, Category::LED, "LED 8Bit Retro",       4, 1.0f, 1.0f, 3.0f, 5.0f, 0.65f, 0.50f, 0.55f, 0.001f, 0.20f, 0.85f, 0.04f, 0.10f, 12000.0f, 0.00f, 0.10f },
        { 2, 13, Category::LED, "LED RingMod Bell",     6, 1.0f, 1.618f, 2.41f, 1.0f, 0.72f, 0.55f, 0.30f, 0.012f, 0.85f, 0.50f, 0.25f, 0.60f,  8400.0f, 0.45f, 0.18f },
        { 2, 14, Category::LED, "LED Singing Saw",      1, 1.0f, 1.0f, 1.0f, 1.0f, 0.75f, 0.60f, 0.72f, 0.020f, 0.50f, 0.90f, 0.18f, 0.55f,  7600.0f, 0.45f, 0.20f },
        { 2, 15, Category::LED, "LED Acid Sweep",       2, 1.0f, 1.0f, 2.0f, 3.0f, 0.86f, 0.64f, 0.76f, 0.004f, 0.32f, 0.30f, 0.08f, 0.22f,  8600.0f, 0.15f, 0.42f },
        { 2, 16, Category::LED, "LED Dub Siren",        1, 1.0f, 2.0f, 3.0f, 1.0f, 0.60f, 0.40f, 0.50f, 0.005f, 0.45f, 0.90f, 0.20f, 0.35f,  5800.0f, 0.35f, 0.25f },

        // =========================================================================
        // BANK D: Pads (PAD), Sequences (SEQ), Percussion (PRC), FX (SFX), Init (INI) - D01..D16
        // =========================================================================
        { 3,  1, Category::PAD, "PAD Lush Strings",     7, 1.0f, 1.003f, 0.997f, 2.0f, 0.45f, 0.35f, 0.32f, 0.450f, 1.40f, 0.88f, 0.75f, 1.20f,  5400.0f, 0.75f, 0.05f },
        { 3,  2, Category::PAD, "PAD Shimmer Glass",    7, 1.0f, 3.0f, 5.0f, 9.0f, 0.42f, 0.36f, 0.10f, 0.550f, 1.80f, 0.82f, 0.90f, 1.50f, 11000.0f, 0.80f, 0.00f },
        { 3,  3, Category::PAD, "PAD Dark Drone",       6, 0.5f, 1.41f, 2.12f, 0.75f, 0.68f, 0.54f, 0.55f, 0.800f, 2.50f, 0.92f, 1.20f, 2.00f,  2200.0f, 0.65f, 0.35f },
        { 3,  4, Category::PAD, "PAD Warm Analog",      7, 1.0f, 1.002f, 1.0f, 2.0f, 0.34f, 0.22f, 0.26f, 0.320f, 1.10f, 0.85f, 0.60f, 0.95f,  3100.0f, 0.60f, 0.10f },
        { 3,  5, Category::PAD, "PAD Evolving Morph",   5, 1.0f, 2.0f, 3.01f, 4.99f, 0.58f, 0.48f, 0.38f, 0.650f, 2.20f, 0.80f, 0.85f, 1.80f,  6800.0f, 0.70f, 0.08f },
        { 3,  6, Category::SEQ, "SEQ Dub Chord Stab",   4, 1.0f, 1.0f, 2.0f, 3.0f, 0.64f, 0.46f, 0.35f, 0.003f, 0.24f, 0.05f, 0.14f, 0.12f,  4600.0f, 0.30f, 0.22f },
        { 3,  7, Category::SEQ, "SEQ Arp Pluck",        4, 1.0f, 2.0f, 3.0f, 4.0f, 0.68f, 0.45f, 0.28f, 0.001f, 0.16f, 0.00f, 0.08f, 0.07f,  7200.0f, 0.35f, 0.12f },
        { 3,  8, Category::SEQ, "SEQ Metal Pulse",      6, 1.0f, 2.75f, 5.40f, 1.0f, 0.75f, 0.55f, 0.40f, 0.001f, 0.12f, 0.00f, 0.05f, 0.05f,  9200.0f, 0.20f, 0.25f },
        { 3,  9, Category::PRC, "PRC FM Kick",          1, 0.5f, 1.0f, 2.0f, 1.0f, 0.65f, 0.30f, 0.15f, 0.001f, 0.26f, 0.00f, 0.04f, 0.03f,  1800.0f, 0.00f, 0.35f },
        { 3, 10, Category::PRC, "PRC FM Snare",         6, 1.0f, 2.37f, 4.81f, 7.13f, 0.85f, 0.78f, 0.65f, 0.001f, 0.22f, 0.00f, 0.06f, 0.08f,  8500.0f, 0.10f, 0.30f },
        { 3, 11, Category::PRC, "PRC FM HiHat",         6, 4.0f, 5.73f, 8.19f, 11.4f, 0.92f, 0.88f, 0.80f, 0.001f, 0.08f, 0.00f, 0.03f, 0.04f, 14000.0f, 0.05f, 0.15f },
        { 3, 12, Category::PRC, "PRC FM Rototom",       2, 1.0f, 1.5f, 3.0f, 1.0f, 0.55f, 0.35f, 0.12f, 0.001f, 0.34f, 0.00f, 0.08f, 0.07f,  3600.0f, 0.15f, 0.12f },
        { 3, 13, Category::SFX, "SFX Laser Zap",        1, 2.0f, 3.0f, 5.0f, 1.0f, 0.85f, 0.70f, 0.60f, 0.001f, 0.30f, 0.00f, 0.05f, 0.15f, 11000.0f, 0.20f, 0.20f },
        { 3, 14, Category::SFX, "SFX Riser Sweep",      5, 1.0f, 1.41f, 2.82f, 4.24f, 0.80f, 0.75f, 0.55f, 1.800f, 1.00f, 0.85f, 0.40f, 1.60f, 12000.0f, 0.65f, 0.25f },
        { 3, 15, Category::SFX, "SFX Alien Glitch",     6, 1.0f, 3.14f, 6.28f, 9.42f, 0.95f, 0.90f, 0.88f, 0.005f, 0.60f, 0.30f, 0.20f, 0.45f, 13000.0f, 0.50f, 0.40f },
        { 3, 16, Category::INI, "INI Default Sine",     1, 1.0f, 1.0f, 1.0f, 1.0f, 0.00f, 0.00f, 0.00f, 0.005f, 0.50f, 1.00f, 0.10f, 0.20f, 20000.0f, 0.00f, 0.00f }
    }};

    /** Apply a factory preset to this synth's APVTS. The four-operator fields
        are mapped onto the three-oscillator FM engine and its matrix, so only
        parameters that exist in this plug-in are written. */
    inline void applyPresetToAPVTS (int presetIndex, juce::AudioProcessorValueTreeState& apvts)
    {
        if (presetIndex < 0 || presetIndex >= static_cast<int> (kFactoryPresets.size()))
            return;

        const auto& p = kFactoryPresets[static_cast<size_t> (presetIndex)];

        auto setParam = [&apvts] (const juce::String& paramID, float plainValue)
        {
            if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (paramID)))
            {
                const auto& range = param->getNormalisableRange();
                param->setValueNotifyingHost (range.convertTo0to1 (range.snapToLegalValue (plainValue)));
            }
        };

        // Operator ratios drive the three oscillators; modulation indices drive
        // the FM matrix (2>1, 3>2) and feedback maps to 3>1.
        setParam ("osc1_ratio",  p.op1Ratio);
        setParam ("osc2_ratio",  p.op2Ratio);
        setParam ("osc3_ratio",  p.op3Ratio);

        const bool needsOsc2 = p.modIndex1 > 0.0f || p.op2Ratio > 1.001f || p.op2Ratio < 0.999f;
        const bool needsOsc3 = p.modIndex2 > 0.0f || p.op3Ratio > 1.001f || p.op3Ratio < 0.999f;

        setParam ("osc1_level", 1.0f);
        setParam ("osc2_level", needsOsc2 ? juce::jlimit (0.0f, 1.0f, 0.35f + p.modIndex1 * 0.65f) : 0.0f);
        setParam ("osc3_level", needsOsc3 ? juce::jlimit (0.0f, 1.0f, 0.30f + p.modIndex2 * 0.60f) : 0.0f);

        setParam ("fm_2to1",     p.modIndex1);
        setParam ("fm_3to2",     p.modIndex2);
        setParam ("fm_3to1",     p.feedback);
        setParam ("fm_env_depth", juce::jmax (p.modIndex1, p.modIndex2) * 0.5f);

        setParam ("filter_cutoff", p.filterCutoffHz);
        setParam ("amp_attack",    p.attackSec);
        setParam ("amp_decay",     p.decaySec);
        setParam ("amp_sustain",   p.sustainLevel);
        setParam ("amp_release",   p.releaseSec);

        setParam ("mod_attack",    juce::jmin (0.05f, p.attackSec));
        setParam ("mod_decay",     p.modDecaySec);
        setParam ("mod_sustain",   juce::jmax (0.0f, p.modIndex2 * 0.2f));
        setParam ("mod_release",   p.releaseSec);

        setParam ("chorusMix", p.chorusMix);
        setParam ("satDrive",  p.drive);
    }

    /** Preset indices in one category, in bank/slot order. */
    inline std::vector<int> getPresetIndicesByCategory (Category cat)
    {
        std::vector<int> indices;

        for (int i = 0; i < static_cast<int> (kFactoryPresets.size()); ++i)
            if (kFactoryPresets[static_cast<size_t> (i)].category == cat)
                indices.push_back (i);

        return indices;
    }
} // namespace SynthPresets
