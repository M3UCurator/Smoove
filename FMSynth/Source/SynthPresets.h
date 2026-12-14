#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cmath>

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

    /** Display/grouping order for the categories. */
    inline constexpr std::array<Category, 10> kCategoryOrder = {
        Category::BAS, Category::KEY, Category::BEL, Category::LED, Category::BRS,
        Category::PAD, Category::SEQ, Category::PRC, Category::SFX, Category::INI
    };

    /** One oscillator: waveform, tuning and level. */
    struct Osc
    {
        int   wave;     // 0 sine, 1 triangle, 2 saw, 3 square, 4 noise
        float ratio;    // multiple of the played note (0.25 .. 8.0)
        float fine;     // cents (-50 .. 50)
        float level;    // 0 .. 1
    };

    /** FM routing. A depth of 0 disables that path, so a patch can mix
        oscillators without any modulation at all. */
    struct FMRouting
    {
        float fm21;     // osc 2 phase-modulates osc 1
        float fm32;     // osc 3 phase-modulates osc 2
        float fm31;     // osc 3 phase-modulates osc 1
        float envDep;   // modulation envelope depth (0 .. 1)
    };

    struct FMPresetData
    {
        int bankIndex;          // 0 = A, 1 = B, 2 = C, 3 = D
        int slotNumber;         // 1..16
        Category category;
        const char* name;

        Osc osc1, osc2, osc3;
        FMRouting fm;

        float pulseWidth;       // square/pulse oscillators
        float sub1;             // osc 1 sub-octave level
        float noise;            // noise level

        int   unisonVoices;     // 0 = single voice, 1..8 = stack
        float unisonDetune;     // cents
        float unisonSpread;     // 0 .. 1

        int   filterType;       // 0 LP12, 1 LP24, 2 BP12, 3 HP12, 4 NOTCH, 5 COMB
        float cutoff;           // Hz
        float resonance;        // 0 .. 1
        float filterEnv;        // -1 .. 1

        float attack, decay, sustain, release; // amp envelope (seconds / 0..1)
        float modDecay;                        // modulation envelope decay
        float chorusMix;
        float drive;                           // output saturation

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
    //
    // Each patch is a real recipe instead of three sines. Sounds that are
    // subtractive by nature (organs, strings, reeds, 808s) layer saw, square,
    // triangle or sine waves and shape them with the filter. Only the FM
    // family (DX-style EPs, bells, metallic basses, percussion) uses the
    // modulation matrix.
    //
    // Fields per patch: osc1 {wave, ratio, fine, level}, osc2, osc3,
    // fm {2>1, 3>2, 3>1, env depth}, pulse width, sub, noise,
    // unison {voices, detune, spread}, filter {type, cutoff, res, env},
    // amp {A, D, S, R}, mod decay, chorus, drive.
    static constexpr std::array<FMPresetData, 64> kFactoryPresets = {{
        // =========================================================================
        // BANK A: Basses (BAS) - A01..A16
        // =========================================================================
        { 0, 1, Category::BAS, "BAS Solid Sub",
          {0, 1.0f, 0.0f, 1.0f}, {0, 1.0f, 0.0f, 0.30f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.60f, 0.0f,
          0, 12.0f, 0.5f,
          0, 220.0f, 0.08f, 0.0f,
          0.004f, 0.50f, 0.90f, 0.15f, 0.40f, 0.00f, 0.05f },

        { 0, 2, Category::BAS, "BAS DX Classic",
          {0, 1.0f, 0.0f, 1.0f}, {0, 2.0f, 0.0f, 0.18f}, {4, 1.0f, 0.0f, 0.0f},
          {0.55f, 0.0f, 0.0f, 0.50f}, 0.5f, 0.35f, 0.0f,
          0, 12.0f, 0.5f,
          0, 4200.0f, 0.10f, 0.0f,
          0.002f, 0.28f, 0.45f, 0.12f, 0.18f, 0.05f, 0.12f },

        { 0, 3, Category::BAS, "BAS Lately",
          {0, 1.0f, 0.0f, 1.0f}, {0, 1.0f, 0.0f, 0.25f}, {0, 2.0f, 0.0f, 0.22f},
          {0.50f, 0.0f, 0.35f, 0.50f}, 0.5f, 0.30f, 0.0f,
          0, 12.0f, 0.5f,
          0, 3600.0f, 0.10f, 0.0f,
          0.002f, 0.30f, 0.35f, 0.12f, 0.22f, 0.10f, 0.15f },

        { 0, 4, Category::BAS, "BAS Rubber Funk",
          {0, 1.0f, 0.0f, 1.0f}, {0, 3.0f, 0.0f, 0.18f}, {4, 1.0f, 0.0f, 0.0f},
          {0.75f, 0.0f, 0.0f, 0.70f}, 0.5f, 0.30f, 0.0f,
          0, 12.0f, 0.5f,
          0, 2600.0f, 0.10f, 0.0f,
          0.003f, 0.30f, 0.40f, 0.10f, 0.15f, 0.00f, 0.20f },

        { 0, 5, Category::BAS, "BAS Log Drum",
          {0, 1.0f, 0.0f, 1.0f}, {0, 1.5f, 0.0f, 0.00f}, {4, 1.0f, 0.0f, 0.0f},
          {0.40f, 0.0f, 0.0f, 0.60f}, 0.5f, 0.50f, 0.0f,
          0, 12.0f, 0.5f,
          0, 1200.0f, 0.10f, 0.0f,
          0.001f, 0.35f, 0.00f, 0.09f, 0.045f, 0.00f, 0.25f },

        { 0, 6, Category::BAS, "BAS Donk Organ",
          {3, 1.0f, 0.0f, 0.90f}, {0, 1.0f, 0.0f, 0.40f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.35f, 0.25f, 0.0f,
          0, 12.0f, 0.5f,
          0, 1600.0f, 0.20f, 0.0f,
          0.002f, 0.20f, 0.05f, 0.06f, 0.20f, 0.15f, 0.18f },

        { 0, 7, Category::BAS, "BAS Dirty Growl",
          {2, 1.0f, 0.0f, 0.85f}, {2, 1.0f, 9.0f, 0.75f}, {3, 0.5f, 0.0f, 0.25f},
          {0.25f, 0.0f, 0.0f, 0.30f}, 0.35f, 0.20f, 0.0f,
          2, 8.0f, 0.5f,
          1, 900.0f, 0.35f, 0.0f,
          0.008f, 0.45f, 0.75f, 0.10f, 0.35f, 0.25f, 0.65f },

        { 0, 8, Category::BAS, "BAS Reese Detune",
          {2, 1.0f, 0.0f, 0.80f}, {2, 1.0f, -14.0f, 0.80f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.20f, 0.0f,
          2, 20.0f, 0.5f,
          0, 1800.0f, 0.25f, 0.0f,
          0.020f, 0.80f, 0.90f, 0.22f, 0.90f, 0.60f, 0.40f },

        { 0, 9, Category::BAS, "BAS Upright Jazz",
          {0, 1.0f, 0.0f, 1.0f}, {1, 1.0f, 4.0f, 0.45f}, {0, 2.0f, 0.0f, 0.10f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.20f, 0.0f,
          0, 12.0f, 0.5f,
          0, 1400.0f, 0.10f, 0.0f,
          0.012f, 0.55f, 0.10f, 0.14f, 0.06f, 0.00f, 0.08f },

        { 0, 10, Category::BAS, "BAS Fretless Sing",
          {2, 1.0f, 0.0f, 0.80f}, {1, 1.0f, 5.0f, 0.50f}, {4, 1.0f, 0.0f, 0.0f},
          {0.12f, 0.0f, 0.0f, 0.20f}, 0.5f, 0.20f, 0.0f,
          0, 12.0f, 0.5f,
          1, 1600.0f, 0.30f, 0.20f,
          0.025f, 0.65f, 0.75f, 0.18f, 0.40f, 0.25f, 0.10f },

        { 0, 11, Category::BAS, "BAS Acid Squelch",
          {2, 1.0f, 0.0f, 0.90f}, {3, 1.0f, 0.0f, 0.20f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.20f, 0.0f,
          0, 12.0f, 0.5f,
          1, 320.0f, 0.82f, 0.65f,
          0.003f, 0.25f, 0.20f, 0.05f, 0.16f, 0.00f, 0.45f },

        { 0, 12, Category::BAS, "BAS Sub Octave",
          {0, 1.0f, 0.0f, 0.90f}, {1, 1.0f, 0.0f, 0.50f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.85f, 0.0f,
          0, 12.0f, 0.5f,
          0, 500.0f, 0.10f, 0.0f,
          0.004f, 0.40f, 0.80f, 0.08f, 0.25f, 0.10f, 0.22f },

        { 0, 13, Category::BAS, "BAS Pluck House",
          {2, 1.0f, 0.0f, 0.85f}, {3, 2.0f, 0.0f, 0.35f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.15f, 0.0f,
          0, 12.0f, 0.5f,
          0, 2200.0f, 0.30f, 0.45f,
          0.001f, 0.18f, 0.00f, 0.04f, 0.08f, 0.12f, 0.18f },

        { 0, 14, Category::BAS, "BAS Metal Industrial",
          {2, 1.0f, 0.0f, 0.80f}, {0, 1.41f, 0.0f, 0.30f}, {0, 2.76f, 0.0f, 0.20f},
          {0.85f, 0.75f, 0.0f, 0.60f}, 0.5f, 0.15f, 0.0f,
          0, 12.0f, 0.5f,
          0, 4000.0f, 0.30f, 0.0f,
          0.005f, 0.35f, 0.65f, 0.08f, 0.22f, 0.15f, 0.70f },

        { 0, 15, Category::BAS, "BAS LoFi Tape",
          {1, 1.0f, 0.0f, 0.90f}, {2, 1.0f, -7.0f, 0.50f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.20f, 0.0f,
          0, 12.0f, 0.5f,
          0, 1500.0f, 0.15f, 0.0f,
          0.010f, 0.45f, 0.70f, 0.12f, 0.20f, 0.30f, 0.28f },

        { 0, 16, Category::BAS, "BAS Glide Drill 808",
          {0, 1.0f, 0.0f, 1.0f}, {0, 1.5f, 0.0f, 0.10f}, {4, 1.0f, 0.0f, 0.0f},
          {0.30f, 0.0f, 0.0f, 0.80f}, 0.5f, 0.90f, 0.0f,
          0, 12.0f, 0.5f,
          0, 700.0f, 0.10f, 0.0f,
          0.003f, 1.20f, 0.55f, 0.30f, 0.05f, 0.00f, 0.50f },

        // =========================================================================
        // BANK B: Keys (KEY) & Bells (BEL) - B01..B16
        // =========================================================================
        { 1, 1, Category::KEY, "KEY Rhodes Tine",
          {0, 1.0f, 0.0f, 1.0f}, {0, 14.0f, 0.0f, 0.12f}, {4, 1.0f, 0.0f, 0.0f},
          {0.35f, 0.0f, 0.0f, 0.70f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 5000.0f, 0.10f, 0.0f,
          0.004f, 1.40f, 0.18f, 0.25f, 0.09f, 0.35f, 0.08f },

        { 1, 2, Category::KEY, "KEY DX7 Ballad EP",
          {0, 1.0f, 0.0f, 1.0f}, {0, 14.0f, 0.0f, 0.15f}, {0, 1.0f, 0.0f, 0.20f},
          {0.45f, 0.0f, 0.10f, 0.60f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 7800.0f, 0.10f, 0.0f,
          0.005f, 1.80f, 0.30f, 0.35f, 0.14f, 0.55f, 0.04f },

        { 1, 3, Category::KEY, "KEY Wurlitzer Bark",
          {0, 1.0f, 0.0f, 1.0f}, {0, 3.0f, 0.0f, 0.18f}, {4, 1.0f, 0.0f, 0.0f},
          {0.50f, 0.0f, 0.0f, 0.60f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 4200.0f, 0.10f, 0.0f,
          0.003f, 1.10f, 0.20f, 0.18f, 0.12f, 0.20f, 0.30f },

        { 1, 4, Category::KEY, "KEY Dyno Bright EP",
          {0, 1.0f, 0.0f, 1.0f}, {0, 14.0f, 0.0f, 0.18f}, {4, 1.0f, 0.0f, 0.0f},
          {0.50f, 0.0f, 0.0f, 0.55f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 9000.0f, 0.10f, 0.0f,
          0.002f, 1.60f, 0.28f, 0.30f, 0.11f, 0.45f, 0.06f },

        { 1, 5, Category::KEY, "KEY Clavinet Snap",
          {3, 1.0f, 0.0f, 0.80f}, {2, 1.0f, 0.0f, 0.25f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.25f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          2, 1800.0f, 0.45f, 0.0f,
          0.001f, 0.45f, 0.12f, 0.06f, 0.15f, 0.05f, 0.25f },

        { 1, 6, Category::KEY, "KEY Harpsichord",
          {3, 1.0f, 0.0f, 0.70f}, {2, 2.0f, 0.0f, 0.40f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.30f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 8000.0f, 0.10f, 0.0f,
          0.001f, 0.65f, 0.05f, 0.08f, 0.25f, 0.10f, 0.08f },

        { 1, 7, Category::KEY, "KEY Drawbar Organ",
          {0, 1.0f, 0.0f, 0.70f}, {0, 2.0f, 0.0f, 0.50f}, {0, 3.0f, 0.0f, 0.40f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 12000.0f, 0.05f, 0.0f,
          0.006f, 0.10f, 1.00f, 0.06f, 0.03f, 0.45f, 0.20f },

        { 1, 8, Category::KEY, "KEY LoFi Felt EP",
          {0, 1.0f, 0.0f, 1.0f}, {0, 7.0f, 0.0f, 0.10f}, {4, 1.0f, 0.0f, 0.0f},
          {0.18f, 0.0f, 0.0f, 0.50f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 2000.0f, 0.10f, 0.0f,
          0.015f, 1.20f, 0.20f, 0.28f, 0.07f, 0.40f, 0.15f },

        { 1, 9, Category::BEL, "BEL Tubular Chime",
          {0, 1.0f, 0.0f, 1.0f}, {0, 1.414f, 0.0f, 0.25f}, {0, 2.828f, 0.0f, 0.18f},
          {0.50f, 0.40f, 0.0f, 0.30f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 10000.0f, 0.05f, 0.0f,
          0.002f, 2.80f, 0.00f, 1.40f, 1.20f, 0.30f, 0.03f },

        { 1, 10, Category::BEL, "BEL Glockenspiel",
          {0, 2.0f, 0.0f, 1.0f}, {0, 5.4f, 0.0f, 0.12f}, {4, 1.0f, 0.0f, 0.0f},
          {0.35f, 0.0f, 0.0f, 0.40f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 12000.0f, 0.05f, 0.0f,
          0.001f, 0.90f, 0.00f, 0.35f, 0.20f, 0.25f, 0.00f },

        { 1, 11, Category::BEL, "BEL Vibraphone",
          {0, 1.0f, 0.0f, 1.0f}, {0, 4.0f, 0.0f, 0.10f}, {4, 1.0f, 0.0f, 0.0f},
          {0.25f, 0.0f, 0.0f, 0.30f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 6000.0f, 0.05f, 0.0f,
          0.005f, 1.90f, 0.15f, 0.45f, 0.30f, 0.40f, 0.02f },

        { 1, 12, Category::BEL, "BEL Marimba Wood",
          {0, 1.0f, 0.0f, 1.0f}, {0, 4.0f, 0.0f, 0.10f}, {4, 1.0f, 0.0f, 0.0f},
          {0.30f, 0.0f, 0.0f, 0.30f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 3800.0f, 0.05f, 0.0f,
          0.001f, 0.32f, 0.00f, 0.12f, 0.04f, 0.15f, 0.05f },

        { 1, 13, Category::BEL, "BEL Kalimba Thumb",
          {0, 1.0f, 0.0f, 1.0f}, {0, 5.75f, 0.0f, 0.10f}, {4, 1.0f, 0.0f, 0.0f},
          {0.30f, 0.0f, 0.0f, 0.30f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 4500.0f, 0.05f, 0.0f,
          0.001f, 0.55f, 0.00f, 0.18f, 0.06f, 0.20f, 0.04f },

        { 1, 14, Category::BEL, "BEL Glass Harmonica",
          {0, 1.0f, 0.0f, 0.80f}, {0, 3.0f, 0.0f, 0.30f}, {0, 5.0f, 0.0f, 0.15f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 11000.0f, 0.05f, 0.0f,
          0.180f, 1.50f, 0.60f, 0.90f, 0.90f, 0.50f, 0.00f },

        { 1, 15, Category::BEL, "BEL Steel Pan",
          {0, 1.0f, 0.0f, 1.0f}, {0, 2.0f, 0.0f, 0.20f}, {0, 2.98f, 0.0f, 0.15f},
          {0.45f, 0.35f, 0.0f, 0.30f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 7400.0f, 0.05f, 0.0f,
          0.002f, 0.75f, 0.05f, 0.18f, 0.22f, 0.25f, 0.10f },

        { 1, 16, Category::BEL, "BEL Music Box",
          {0, 2.0f, 0.0f, 0.90f}, {0, 7.0f, 0.0f, 0.08f}, {4, 1.0f, 0.0f, 0.0f},
          {0.30f, 0.0f, 0.0f, 0.30f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 11500.0f, 0.05f, 0.0f,
          0.001f, 0.70f, 0.00f, 0.28f, 0.12f, 0.20f, 0.00f },

        // =========================================================================
        // BANK C: Leads (LED) & Brass/Winds (BRS) - C01..C16
        // =========================================================================
        { 2, 1, Category::BRS, "BRS FM Synth Brass",
          {2, 1.0f, 0.0f, 0.80f}, {2, 1.0f, 6.0f, 0.70f}, {0, 2.0f, 0.0f, 0.10f},
          {0.22f, 0.0f, 0.0f, 0.35f}, 0.5f, 0.00f, 0.0f,
          2, 9.0f, 0.5f,
          1, 2200.0f, 0.20f, 0.35f,
          0.035f, 0.45f, 0.75f, 0.14f, 0.35f, 0.35f, 0.15f },

        { 2, 2, Category::BRS, "BRS Stadium Fifths",
          {2, 1.0f, 0.0f, 0.80f}, {2, 1.5f, 0.0f, 0.50f}, {2, 1.0f, -8.0f, 0.40f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          3, 10.0f, 0.5f,
          1, 3000.0f, 0.15f, 0.0f,
          0.045f, 0.55f, 0.80f, 0.18f, 0.42f, 0.50f, 0.22f },

        { 2, 3, Category::BRS, "BRS Warm Horns",
          {2, 1.0f, 0.0f, 0.80f}, {1, 1.0f, 7.0f, 0.60f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 1300.0f, 0.20f, 0.20f,
          0.065f, 0.60f, 0.80f, 0.22f, 0.45f, 0.30f, 0.08f },

        { 2, 4, Category::BRS, "BRS Air Flute",
          {0, 1.0f, 0.0f, 0.90f}, {1, 2.0f, 0.0f, 0.20f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.12f,
          0, 12.0f, 0.5f,
          0, 4800.0f, 0.10f, 0.0f,
          0.070f, 0.40f, 0.85f, 0.16f, 0.30f, 0.25f, 0.02f },

        { 2, 5, Category::BRS, "BRS Solo Oboe",
          {3, 1.0f, 0.0f, 0.70f}, {2, 1.0f, 0.0f, 0.35f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.30f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 2200.0f, 0.35f, 0.20f,
          0.040f, 0.35f, 0.85f, 0.12f, 0.25f, 0.15f, 0.06f },

        { 2, 6, Category::LED, "LED Vocal Formant",
          {2, 1.0f, 0.0f, 0.70f}, {3, 1.0f, 0.0f, 0.45f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.40f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          2, 1300.0f, 0.50f, 0.0f,
          0.030f, 0.50f, 0.80f, 0.18f, 0.45f, 0.40f, 0.12f },

        { 2, 7, Category::LED, "LED Screamer Solo",
          {2, 1.0f, 0.0f, 0.85f}, {2, 1.0f, 11.0f, 0.60f}, {4, 1.0f, 0.0f, 0.0f},
          {0.15f, 0.0f, 0.0f, 0.25f}, 0.5f, 0.00f, 0.0f,
          3, 12.0f, 0.5f,
          1, 3000.0f, 0.30f, 0.20f,
          0.015f, 0.40f, 0.90f, 0.15f, 0.50f, 0.30f, 0.45f },

        { 2, 8, Category::LED, "LED Sine Whistle",
          {0, 1.0f, 0.0f, 0.90f}, {0, 1.0f, 4.0f, 0.30f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 4000.0f, 0.10f, 0.0f,
          0.025f, 0.30f, 0.95f, 0.20f, 0.20f, 0.20f, 0.04f },

        { 2, 9, Category::LED, "LED Pluck Trance",
          {2, 1.0f, 0.0f, 0.80f}, {2, 2.0f, 0.0f, 0.40f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          1, 3000.0f, 0.25f, 0.45f,
          0.002f, 0.26f, 0.10f, 0.18f, 0.14f, 0.55f, 0.15f },

        { 2, 10, Category::LED, "LED Metal Guitar",
          {2, 1.0f, 0.0f, 0.80f}, {3, 1.0f, 0.0f, 0.50f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.30f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 6200.0f, 0.25f, 0.0f,
          0.008f, 0.70f, 0.85f, 0.14f, 0.38f, 0.25f, 0.68f },

        { 2, 11, Category::LED, "LED Vox Choir",
          {1, 1.0f, 0.0f, 0.80f}, {1, 2.0f, 0.0f, 0.45f}, {2, 1.0f, -6.0f, 0.25f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 4200.0f, 0.10f, 0.0f,
          0.140f, 0.80f, 0.88f, 0.35f, 0.75f, 0.65f, 0.05f },

        { 2, 12, Category::LED, "LED 8Bit Retro",
          {3, 1.0f, 0.0f, 0.75f}, {3, 2.0f, 0.0f, 0.35f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.50f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 12000.0f, 0.10f, 0.0f,
          0.001f, 0.20f, 0.85f, 0.10f, 0.10f, 0.00f, 0.10f },

        { 2, 13, Category::LED, "LED RingMod Bell",
          {0, 1.0f, 0.0f, 0.90f}, {0, 1.618f, 0.0f, 0.30f}, {0, 2.41f, 0.0f, 0.20f},
          {0.60f, 0.45f, 0.30f, 0.25f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 8400.0f, 0.10f, 0.0f,
          0.012f, 0.85f, 0.50f, 0.60f, 0.40f, 0.45f, 0.18f },

        { 2, 14, Category::LED, "LED Singing Saw",
          {2, 1.0f, 0.0f, 0.85f}, {2, 1.0f, 12.0f, 0.70f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          3, 15.0f, 0.5f,
          1, 3500.0f, 0.20f, 0.0f,
          0.020f, 0.50f, 0.90f, 0.18f, 0.55f, 0.45f, 0.20f },

        { 2, 15, Category::LED, "LED Acid Sweep",
          {2, 1.0f, 0.0f, 0.90f}, {3, 1.0f, 0.0f, 0.15f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          1, 300.0f, 0.80f, 0.60f,
          0.004f, 0.32f, 0.30f, 0.08f, 0.22f, 0.15f, 0.42f },

        { 2, 16, Category::LED, "LED Dub Siren",
          {3, 1.0f, 0.0f, 0.70f}, {2, 1.0f, 8.0f, 0.50f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.40f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 2000.0f, 0.40f, 0.0f,
          0.005f, 0.45f, 0.90f, 0.20f, 0.35f, 0.35f, 0.25f },

        // =========================================================================
        // BANK D: Pads (PAD), Sequences (SEQ), Percussion (PRC), FX (SFX), Init (INI) - D01..D16
        // =========================================================================
        { 3, 1, Category::PAD, "PAD Lush Strings",
          {2, 1.0f, 0.0f, 0.80f}, {2, 1.0f, -12.0f, 0.75f}, {2, 1.0f, 12.0f, 0.50f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          4, 14.0f, 0.5f,
          1, 2600.0f, 0.10f, 0.0f,
          0.450f, 1.40f, 0.88f, 1.20f, 1.20f, 0.75f, 0.05f },

        { 3, 2, Category::PAD, "PAD Shimmer Glass",
          {1, 1.0f, 0.0f, 0.70f}, {0, 3.0f, 0.0f, 0.40f}, {0, 5.0f, 0.0f, 0.25f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          2, 8.0f, 0.5f,
          0, 11000.0f, 0.05f, 0.0f,
          0.550f, 1.80f, 0.82f, 1.50f, 1.50f, 0.80f, 0.00f },

        { 3, 3, Category::PAD, "PAD Dark Drone",
          {2, 1.0f, 0.0f, 0.70f}, {2, 1.0f, -9.0f, 0.70f}, {0, 0.5f, 0.0f, 0.40f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          3, 16.0f, 0.5f,
          1, 700.0f, 0.20f, 0.0f,
          0.800f, 2.50f, 0.92f, 2.00f, 2.00f, 0.65f, 0.35f },

        { 3, 4, Category::PAD, "PAD Warm Analog",
          {2, 1.0f, 0.0f, 0.75f}, {1, 1.0f, 5.0f, 0.60f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          2, 10.0f, 0.5f,
          0, 1800.0f, 0.15f, 0.0f,
          0.320f, 1.10f, 0.85f, 0.95f, 0.95f, 0.60f, 0.10f },

        { 3, 5, Category::PAD, "PAD Evolving Morph",
          {2, 1.0f, 0.0f, 0.70f}, {0, 2.0f, 0.0f, 0.35f}, {0, 3.0f, 0.0f, 0.30f},
          {0.30f, 0.0f, 0.0f, 0.20f}, 0.5f, 0.00f, 0.0f,
          3, 13.0f, 0.5f,
          1, 2200.0f, 0.25f, 0.30f,
          0.650f, 2.20f, 0.80f, 1.80f, 1.80f, 0.70f, 0.08f },

        { 3, 6, Category::SEQ, "SEQ Dub Chord Stab",
          {2, 1.0f, 0.0f, 0.80f}, {3, 1.0f, 0.0f, 0.40f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.40f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          1, 1200.0f, 0.30f, 0.50f,
          0.003f, 0.24f, 0.05f, 0.12f, 0.12f, 0.30f, 0.22f },

        { 3, 7, Category::SEQ, "SEQ Arp Pluck",
          {2, 1.0f, 0.0f, 0.80f}, {2, 2.0f, 0.0f, 0.40f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          1, 3000.0f, 0.30f, 0.45f,
          0.001f, 0.16f, 0.00f, 0.07f, 0.07f, 0.35f, 0.12f },

        { 3, 8, Category::SEQ, "SEQ Metal Pulse",
          {3, 1.0f, 0.0f, 0.70f}, {0, 2.75f, 0.0f, 0.30f}, {0, 5.4f, 0.0f, 0.20f},
          {0.60f, 0.40f, 0.0f, 0.40f}, 0.50f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 9200.0f, 0.10f, 0.0f,
          0.001f, 0.12f, 0.00f, 0.05f, 0.05f, 0.20f, 0.25f },

        { 3, 9, Category::PRC, "PRC FM Kick",
          {0, 1.0f, 0.0f, 1.0f}, {0, 1.5f, 0.0f, 0.00f}, {4, 1.0f, 0.0f, 0.0f},
          {0.55f, 0.0f, 0.0f, 0.90f}, 0.5f, 0.55f, 0.0f,
          0, 12.0f, 0.5f,
          0, 1800.0f, 0.10f, 0.0f,
          0.001f, 0.26f, 0.00f, 0.04f, 0.03f, 0.00f, 0.35f },

        { 3, 10, Category::PRC, "PRC FM Snare",
          {0, 1.0f, 0.0f, 0.70f}, {0, 2.37f, 0.0f, 0.20f}, {4, 1.0f, 0.0f, 0.35f},
          {0.70f, 0.40f, 0.0f, 0.60f}, 0.5f, 0.00f, 0.55f,
          0, 12.0f, 0.5f,
          0, 8500.0f, 0.10f, 0.0f,
          0.001f, 0.22f, 0.00f, 0.06f, 0.08f, 0.10f, 0.30f },

        { 3, 11, Category::PRC, "PRC FM HiHat",
          {0, 4.0f, 0.0f, 0.60f}, {0, 5.73f, 0.0f, 0.20f}, {0, 8.19f, 0.0f, 0.15f},
          {0.50f, 0.40f, 0.0f, 0.40f}, 0.5f, 0.00f, 0.50f,
          0, 12.0f, 0.5f,
          3, 6000.0f, 0.20f, 0.0f,
          0.001f, 0.08f, 0.00f, 0.03f, 0.04f, 0.05f, 0.15f },

        { 3, 12, Category::PRC, "PRC FM Rototom",
          {0, 1.0f, 0.0f, 1.0f}, {0, 1.5f, 0.0f, 0.10f}, {4, 1.0f, 0.0f, 0.0f},
          {0.40f, 0.0f, 0.0f, 0.50f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 3600.0f, 0.10f, 0.0f,
          0.001f, 0.34f, 0.00f, 0.07f, 0.05f, 0.15f, 0.12f },

        { 3, 13, Category::SFX, "SFX Laser Zap",
          {0, 2.0f, 0.0f, 0.80f}, {0, 3.0f, 0.0f, 0.30f}, {0, 5.0f, 0.0f, 0.25f},
          {0.80f, 0.70f, 0.0f, 0.60f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 11000.0f, 0.10f, 0.0f,
          0.001f, 0.30f, 0.00f, 0.15f, 0.05f, 0.20f, 0.20f },

        { 3, 14, Category::SFX, "SFX Riser Sweep",
          {2, 1.0f, 0.0f, 0.70f}, {2, 1.41f, 0.0f, 0.50f}, {0, 2.82f, 0.0f, 0.30f},
          {0.50f, 0.0f, 0.0f, 0.40f}, 0.5f, 0.00f, 0.0f,
          4, 20.0f, 0.5f,
          1, 1200.0f, 0.30f, 0.80f,
          1.800f, 1.00f, 0.85f, 1.60f, 1.60f, 0.65f, 0.25f },

        { 3, 15, Category::SFX, "SFX Alien Glitch",
          {0, 1.0f, 0.0f, 0.80f}, {0, 3.14f, 0.0f, 0.30f}, {0, 6.28f, 0.0f, 0.25f},
          {0.90f, 0.85f, 0.60f, 0.30f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 13000.0f, 0.10f, 0.0f,
          0.005f, 0.60f, 0.30f, 0.45f, 0.20f, 0.50f, 0.40f },

        { 3, 16, Category::INI, "INI Default Sine",
          {0, 1.0f, 0.0f, 1.0f}, {4, 1.0f, 0.0f, 0.0f}, {4, 1.0f, 0.0f, 0.0f},
          {0.0f, 0.0f, 0.0f, 0.0f}, 0.5f, 0.00f, 0.0f,
          0, 12.0f, 0.5f,
          0, 20000.0f, 0.05f, 0.0f,
          0.005f, 0.50f, 1.00f, 0.10f, 0.20f, 0.00f, 0.00f },
    }};

    /** Apply a factory preset to this synth's APVTS. Every field the patch
        defines is written, so no leftover value from the last patch can leak
        into the new sound. */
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

        const Osc oscillators[3] = { p.osc1, p.osc2, p.osc3 };

        for (int i = 0; i < 3; ++i)
        {
            const auto suffix = juce::String (i + 1);

            setParam ("osc" + suffix + "_wave",  (float) oscillators[i].wave);
            setParam ("osc" + suffix + "_ratio", oscillators[i].ratio);
            setParam ("osc" + suffix + "_fine",  oscillators[i].fine);
            setParam ("osc" + suffix + "_level", oscillators[i].level);
        }

        setParam ("osc1_sub",   p.sub1);
        setParam ("osc1_noise", p.noise);
        setParam ("osc2_noise", 0.0f);
        setParam ("osc3_noise", 0.0f);

        setParam ("fm_2to1",      p.fm.fm21);
        setParam ("fm_3to2",      p.fm.fm32);
        setParam ("fm_3to1",      p.fm.fm31);
        setParam ("fm_env_depth", p.fm.envDep);

        setParam ("pulse_width", p.pulseWidth);
        setParam ("osc_sync",    0.0f);

        setParam ("unison_voices", (float) p.unisonVoices);
        setParam ("unison_detune", p.unisonDetune);
        setParam ("unison_spread", p.unisonSpread);

        setParam ("filter_type",     (float) p.filterType);
        setParam ("filter_cutoff",   p.cutoff);
        setParam ("filter_res",      p.resonance);
        setParam ("filter_env_amt",  p.filterEnv);
        setParam ("filter_key_track", 0.0f);

        // Patch fields are in seconds and 0..1; the controls show ms and %.
        setParam ("amp_attack",  p.attack * 1000.0f);
        setParam ("amp_decay",   p.decay * 1000.0f);
        setParam ("amp_sustain", p.sustain * 100.0f);
        setParam ("amp_release", p.release * 1000.0f);

        setParam ("mod_attack",  juce::jmin (0.05f, p.attack));
        setParam ("mod_decay",   p.modDecay);
        setParam ("mod_sustain", 0.0f);
        setParam ("mod_release", p.release);

        // The old matrix and LFO routings must not carry over from the patch
        // that was loaded before this one.
        setParam ("mod_dest_amt", 0.0f);

        for (int i = 1; i <= 4; ++i)
            setParam ("modDepth" + juce::String (i), 0.0f);

        setParam ("lfo_filter_amt", 0.0f);
        setParam ("lfo_pitch_amt",  0.0f);
        setParam ("lfo_fm_amt",     0.0f);

        // The FX controls are in their on-screen units now (percent), so the
        // 0..1 patch fields are scaled here, not inside the DSP.
        setParam ("chorus_mix",  p.chorusMix * 100.0f);
        setParam ("chorus_on",   p.chorusMix > 0.001f ? 1.0f : 0.0f);
        // The shaper uses a square drive curve now. Take the square root of
        // the patch value so a factory patch keeps the grit it had before.
        setParam ("grit_drive",  100.0f * std::sqrt (juce::jlimit (0.0f, 1.0f, p.drive)));
        setParam ("grit_on",     p.drive > 0.001f ? 1.0f : 0.0f);

        // Every stage the patch does not name goes back to its default, so a
        // factory patch sounds the same no matter which patch came before it.
        setParam ("grit_tone",     0.0f);
        setParam ("grit_low_cut",  80.0f);
        setParam ("chorus_rate",   0.8f);
        setParam ("chorus_depth",  35.0f);
        setParam ("delay_on",          0.0f);
        setParam ("delay_sync",        1.0f);
        setParam ("delay_div",         1.0f);
        setParam ("delay_time",        350.0f);
        setParam ("delay_feedback",    30.0f);
        setParam ("delay_mix",         0.0f);
        setParam ("delay_ping_pong",   0.0f);
        setParam ("master_gain",   -4.0f);
        setParam ("master_mode",   0.0f);
        setParam ("master_ceiling", -1.0f);
    }
} // namespace SynthPresets
