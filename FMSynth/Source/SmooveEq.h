#pragma once

#include <algorithm>
#include <cmath>

namespace smoove::dsp
{

constexpr double pi = 3.14159265358979323846;

/**
 * Allocation-free RBJ biquad, shared by the master EQ and its response curve.
 * Coefficients are stored normalised by a0; the difference equation keeps the
 * two state variables, so it can be copied coefficient-wise between blocks
 * without resetting the audio.
 */
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
    float a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    float stepB0 = 0.0f, stepB1 = 0.0f, stepB2 = 0.0f;
    float stepA1 = 0.0f, stepA2 = 0.0f;
    int   remaining = 0;

    void reset() noexcept  { z1 = 0.0f; z2 = 0.0f; remaining = 0; }

    void setCoefficients (const Biquad& other) noexcept
    {
        b0 = other.b0; b1 = other.b1; b2 = other.b2;
        a1 = other.a1; a2 = other.a2;
        remaining = 0;
    }

    /** Moves to the new coefficients over numSamples steps. A direct swap can
        ring or click when a band is moved; a short ramp cannot. */
    void setCoefficientsRamped (const Biquad& other, int numSamples) noexcept
    {
        if (numSamples <= 0)
        {
            setCoefficients (other);
            return;
        }

        const float inv = 1.0f / (float) numSamples;
        stepB0 = (other.b0 - b0) * inv;
        stepB1 = (other.b1 - b1) * inv;
        stepB2 = (other.b2 - b2) * inv;
        stepA1 = (other.a1 - a1) * inv;
        stepA2 = (other.a2 - a2) * inv;
        remaining = numSamples;
    }

    float process (float x) noexcept
    {
        if (remaining > 0)
        {
            b0 += stepB0; b1 += stepB1; b2 += stepB2;
            a1 += stepA1; a2 += stepA2;
            --remaining;
        }

        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    static Biquad lowShelf (double sampleRate, double freq, double gainDb, double q = 0.7071)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = twoPiFreq (sampleRate, freq);
        const double cw = std::cos (w);
        const double sw = std::sin (w);
        const double alpha = sw / (2.0 * q);
        const double beta = 2.0 * std::sqrt (A) * alpha;

        Biquad b;
        const double a0 = (A + 1.0) + (A - 1.0) * cw + beta;

        b.b0 = (float) (A * ((A + 1.0) - (A - 1.0) * cw + beta) / a0);
        b.b1 = (float) (2.0 * A * ((A - 1.0) - (A + 1.0) * cw) / a0);
        b.b2 = (float) (A * ((A + 1.0) - (A - 1.0) * cw - beta) / a0);
        b.a1 = (float) (-2.0 * ((A - 1.0) + (A + 1.0) * cw) / a0);
        b.a2 = (float) (((A + 1.0) + (A - 1.0) * cw - beta) / a0);
        return b;
    }

    static Biquad highShelf (double sampleRate, double freq, double gainDb, double q = 0.7071)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = twoPiFreq (sampleRate, freq);
        const double cw = std::cos (w);
        const double sw = std::sin (w);
        const double alpha = sw / (2.0 * q);
        const double beta = 2.0 * std::sqrt (A) * alpha;

        Biquad b;
        const double a0 = (A + 1.0) - (A - 1.0) * cw + beta;

        b.b0 = (float) (A * ((A + 1.0) + (A - 1.0) * cw + beta) / a0);
        b.b1 = (float) (-2.0 * A * ((A - 1.0) + (A + 1.0) * cw) / a0);
        b.b2 = (float) (A * ((A + 1.0) + (A - 1.0) * cw - beta) / a0);
        b.a1 = (float) (2.0 * ((A - 1.0) - (A + 1.0) * cw) / a0);
        b.a2 = (float) (((A + 1.0) - (A - 1.0) * cw - beta) / a0);
        return b;
    }

    static Biquad notch (double sampleRate, double freq, double q)
    {
        const double w = twoPiFreq (sampleRate, freq);
        const double cw = std::cos (w);
        const double sw = std::sin (w);
        const double alpha = sw / (2.0 * std::max (0.05, q));
        const double a0 = 1.0 + alpha;

        Biquad b;
        b.b0 = (float) (1.0 / a0);
        b.b1 = (float) (-2.0 * cw / a0);
        b.b2 = (float) (1.0 / a0);
        b.a1 = (float) (-2.0 * cw / a0);
        b.a2 = (float) ((1.0 - alpha) / a0);
        return b;
    }

    static Biquad peak (double sampleRate, double freq, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = twoPiFreq (sampleRate, freq);
        const double cw = std::cos (w);
        const double sw = std::sin (w);
        const double alpha = sw / (2.0 * std::max (0.05, q));

        Biquad b;
        const double a0 = 1.0 + alpha / A;

        b.b0 = (float) ((1.0 + alpha * A) / a0);
        b.b1 = (float) (-2.0 * cw / a0);
        b.b2 = (float) ((1.0 - alpha * A) / a0);
        b.a1 = (float) (-2.0 * cw / a0);
        b.a2 = (float) ((1.0 - alpha / A) / a0);
        return b;
    }

    /** Magnitude response in dB at one frequency. */
    float magnitudeDb (double sampleRate, double freq) const
    {
        const double w = twoPiFreq (sampleRate, freq);
        const double cw = std::cos (w), sw = std::sin (w);
        const double c2 = std::cos (2.0 * w), s2 = std::sin (2.0 * w);

        const double numR = b0 + b1 * cw + b2 * c2;
        const double numI = -(b1 * sw + b2 * s2);
        const double denR = 1.0 + a1 * cw + a2 * c2;
        const double denI = -(a1 * sw + a2 * s2);

        const double num = std::sqrt (numR * numR + numI * numI);
        const double den = std::sqrt (denR * denR + denI * denI);

        return (float) (20.0 * std::log10 (std::max (1.0e-9, num / den)));
    }

private:
    static double twoPiFreq (double sampleRate, double freq)
    {
        const double sr = sampleRate > 0.0 ? sampleRate : 44100.0;
        return 2.0 * pi * std::clamp (freq, 10.0, sr * 0.45) / sr;
    }
};

} // namespace smoove::dsp
