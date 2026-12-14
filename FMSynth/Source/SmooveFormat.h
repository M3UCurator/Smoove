#pragma once

#include <juce_core/juce_core.h>
#include <cmath>

namespace smoove::ui
{

/**
 * One formatter for every knob read-out, so no control ever shows a raw
 * 0.28000000 again:
 *   Level / Mix / Depth / Env Amt / FM Matrix  28%      -60%
 *   Filter Cutoff                              1.69 kHz 420 Hz
 *   Attack / Decay / Release / Delay / Glide    225 ms   1.20 s
 *   Osc Ratio                                  1.00
 *   Osc Fine / Detune                          +2.5 ct  -1.2 st
 *   Master Gain                                +3.0 dB
 */
struct ValueFormat
{
    enum class Kind
    {
        percent,       // stored 0..1 or -1..1  -> 28% / -60%
        percent100,    // stored 0..100         -> 40%
        ratio,         // stored 1..8           -> 1.00 / 3.00
        cents,         // stored -50..50         -> +2.5 ct / -1.2 st
        cutoff,        // stored 20..20000 Hz    -> 1.69 kHz / 420 Hz
        rate,          // stored Hz              -> 5.00 Hz
        seconds,       // stored seconds         -> 225 ms / 1.20 s
        milliseconds,  // stored milliseconds    -> 225 ms / 1.20 s
        decibels       // stored dB              -> +3.0 dB
    };

    static Kind kindForParameter (const juce::String& paramId)
    {
        if (paramId.startsWith ("osc") && paramId.endsWith ("_ratio"))
            return Kind::ratio;

        if (paramId.startsWith ("osc") && paramId.endsWith ("_fine"))
            return Kind::cents;

        if (paramId == "filter_cutoff")
            return Kind::cutoff;

        if (paramId == "grit_low_cut")
            return Kind::cutoff;

        if (paramId == "grit_tone" || paramId == "master_gain" || paramId == "master_ceiling")
            return Kind::decibels;

        if (paramId == "lfo_rate" || paramId == "chorus_rate" || paramId == "a4_tuning")
            return Kind::rate;

        // The amp envelope controls store milliseconds; the mod envelope
        // still stores seconds.
        if (paramId == "amp_attack" || paramId == "amp_decay" || paramId == "amp_release")
            return Kind::milliseconds;

        if (paramId.endsWith ("_attack") || paramId.endsWith ("_decay")
             || paramId.endsWith ("_release"))
            return Kind::seconds;

        if (paramId == "delay_time")
            return Kind::milliseconds;

        if (paramId == "glide_time")
            return Kind::milliseconds;

        if (paramId == "declick_time")
            return Kind::milliseconds;

        if (paramId == "unison_detune")
            return Kind::cents;

        // Percent controls that store 0..100, not 0..1.
        if (paramId == "vel_sens" || paramId == "amp_sustain"
             || paramId == "chorus_depth"
             || paramId == "chorus_mix" || paramId == "delay_feedback" || paramId == "delay_mix")
            return Kind::percent100;

        // Every other float parameter is a level, mix, depth or amount.
        return Kind::percent;
    }

    static juce::String signedNumber (double value, int decimals)
    {
        const auto text = juce::String (value, decimals);
        return value > 0.0 ? "+" + text : text;
    }

    static juce::String secondsText (double seconds)
    {
        if (seconds < 1.0)
        {
            const auto ms = seconds * 1000.0;
            return juce::String (ms, ms < 10.0 ? 1 : 0) + " ms";
        }

        return juce::String (seconds, seconds < 10.0 ? 2 : 1) + " s";
    }

    static juce::String text (Kind kind, double value)
    {
        switch (kind)
        {
            case Kind::percent:      return juce::String (juce::roundToInt (value * 100.0)) + "%";
            case Kind::percent100:   return juce::String (juce::roundToInt (value)) + "%";
            case Kind::ratio:        return juce::String (value, 2);

            case Kind::cents:
                if (std::abs (value) >= 100.0)
                    return signedNumber (value / 100.0, 1) + " st";

                return signedNumber (value, 1) + " ct";

            case Kind::cutoff:
                if (value >= 1000.0)
                    return juce::String (value / 1000.0, 2) + " kHz";

                return juce::String (value, value >= 100.0 ? 0 : 1) + " Hz";

            case Kind::rate:         return juce::String (value, value < 10.0 ? 2 : 1) + " Hz";

            case Kind::seconds:      return secondsText (value);
            case Kind::milliseconds: return secondsText (value * 0.001);

            case Kind::decibels:     return signedNumber (value, 1) + " dB";

        }

        return juce::String (value, 2);
    }

    /** Accepts the text back (225 ms, 1.69 kHz, 28%, +3.0 dB, 1.20 s). */
    static double value (Kind kind, const juce::String& textIn)
    {
        const auto t = textIn.trim();
        const bool negative = t.startsWith ("-");
        const double number = t.retainCharacters ("0123456789.").getDoubleValue();
        const double signedNumber = negative ? -number : number;

        switch (kind)
        {
            case Kind::percent:   return signedNumber / 100.0;
            case Kind::cents:     return t.containsIgnoreCase ("st") ? signedNumber * 100.0
                                                                   : signedNumber;
            case Kind::cutoff:    return t.containsIgnoreCase ("khz") ? signedNumber * 1000.0
                                                                    : signedNumber;
            case Kind::seconds:   return t.containsIgnoreCase ("ms") ? signedNumber / 1000.0
                                                                    : signedNumber;

            case Kind::milliseconds:
                if (t.containsIgnoreCase ("ms"))
                    return signedNumber;

                return t.containsIgnoreCase ("s") ? signedNumber * 1000.0 : signedNumber;

            case Kind::percent100:
            case Kind::ratio:
            case Kind::rate:
            case Kind::decibels:
                return signedNumber;
        }

        return signedNumber;
    }
};

} // namespace smoove::ui
