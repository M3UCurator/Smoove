#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <cstdio>

#include "SmooveEq.h"
#include "SmooveFormat.h"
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

    if (failures == 0)
        std::printf ("All Smoove DSP checks passed.\n");

    return failures == 0 ? 0 : 1;
}
