#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <vector>

#include "SmooveSine.h"

namespace smoove::dsp
{
    /** Plain-value snapshot of the four-stage FX chain parameters. The
        processor fills this from the APVTS; the offline tests fill it with
        fixed values, so the chain never needs a plug-in host to run.

        Units are the same as the controls, so nothing is silently rescaled:
        percent controls are 0..100, time is milliseconds, tone and gain are
        dB, and the low cut is Hz. */
    struct FxChainParams
    {
        bool  gritOn = false;
        float gritDrive = 25.0f;       // 0..100 %
        float gritTone = 0.0f;         // -12..+12 dB tilt
        float gritLowCut = 80.0f;      // 20..400 Hz

        bool  chorusOn = false;
        float chorusRate = 0.8f;       // 0.1..8 Hz
        float chorusDepth = 35.0f;     // 0..100 %
        float chorusMix = 35.0f;       // 0..100 %

        bool  delayOn = false, delaySync = true, delayPingPong = false;
        int   delayDiv = 1;            // 0 = 1/4, 1 = 1/8, 2 = 1/8D, 3 = 1/16
        float delayTime = 350.0f;      // ms, free mode only
        float delayFeedback = 30.0f;   // 0..85 %
        float delayMix = 30.0f;        // 0..100 %

        float masterGain = -4.0f;      // -24..+12 dB
        int   masterMode = 0;          // 0 = limiter, 1 = soft clip
        float masterCeiling = -1.0f;   // -3..0 dB

        double bpm = 120.0;
    };

    //==========================================================================
    /** Tone & Grit -> Chorus -> Delay -> Master Polish, in that order.

        The voice produces the input; this class only processes audio. Every
        buffer is sized in prepare(), so the audio thread allocates nothing.
        Every level and mix is smoothed, so a knob move never steps the signal.

        The chorus and delay use small, plain ring buffers. That keeps the
        delay-time glide and the two chorus taps simple and cheap, and it makes
        the read position explicit instead of hidden in a delay-line object. */
    class FxChain
    {
    public:
        void prepare (double newSampleRate, int maxBlockSize) noexcept
        {
            sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;

            const int maxBlock = juce::jmax (1, maxBlockSize);
            monoBuffer.setSize (2, maxBlock, false, false, true);

            // 40 ms of ring per channel is enough for the 11 ms centre plus
            // the 3.5 ms of modulation on each tap.
            chorusSize = (int) (sampleRate * 0.04) + 8;
            chorusBufL.assign ((size_t) chorusSize, 0.0f);
            chorusBufR.assign ((size_t) chorusSize, 0.0f);

            // 2 s per channel, as the longest supported delay time.
            delaySize = (int) (sampleRate * 2.0) + 8;
            delayBufL.assign ((size_t) delaySize, 0.0f);
            delayBufR.assign ((size_t) delaySize, 0.0f);

            gritMixSmoothed.reset       (sampleRate, 0.02);
            gritDriveSmoothed.reset     (sampleRate, 0.02);
            gritToneLowSmoothed.reset   (sampleRate, 0.02);
            gritToneHighSmoothed.reset  (sampleRate, 0.02);

            chorusMixSmoothed.reset     (sampleRate, 0.02);
            chorusDepthSmoothed.reset   (sampleRate, 0.02);

            delayMixSmoothed.reset      (sampleRate, 0.02);
            delayFeedbackSmoothed.reset (sampleRate, 0.02);
            delayTimeSmoothed.reset     (sampleRate, 0.08);

            masterGainSmoothed.reset    (sampleRate, 0.02);
            masterCeilingSmoothed.reset (sampleRate, 0.02);
            clipBlendSmoothed.reset     (sampleRate, 0.02);

            reset();
        }

        /** Clears every filter and delay, so a host can disable and re-enable
            the plug-in without a click or a stale tail. */
        void reset() noexcept
        {
            std::fill (chorusBufL.begin(), chorusBufL.end(), 0.0f);
            std::fill (chorusBufR.begin(), chorusBufR.end(), 0.0f);
            chorusWrite = 0;
            chorusPhase = 0.0f;

            std::fill (delayBufL.begin(), delayBufL.end(), 0.0f);
            std::fill (delayBufR.begin(), delayBufR.end(), 0.0f);
            delayWrite = 0;
            delayDampL = delayDampR = 0.0f;

            gritHpL = gritHpR = 0.0f;
            gritTiltL = gritTiltR = 0.0f;
            gritLpL = gritLpR = 0.0f;

            limiterGain = 1.0f;
            lastPeakL = lastPeakR = 0.0f;

            primed = false;
        }

        /** Processes a stereo buffer in place and records its peak levels. */
        void process (juce::AudioBuffer<float>& buffer, const FxChainParams& p,
                      float fxMixMod) noexcept
        {
            juce::ScopedNoDenormals noDenormals;

            const int numSamples  = buffer.getNumSamples();
            const int numChannels = buffer.getNumChannels();

            if (numSamples <= 0 || numChannels <= 0)
                return;

            if (numChannels >= 2)
            {
                processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1),
                               numSamples, p, fxMixMod);
                return;
            }

            // A mono host still gets the full stereo FX chain: run it on an
            // internal copy, then collapse the result to one channel.
            if (monoBuffer.getNumSamples() < numSamples)
                monoBuffer.setSize (2, numSamples, false, false, true);

            auto* src   = buffer.getWritePointer (0);
            auto* monoL = monoBuffer.getWritePointer (0);
            auto* monoR = monoBuffer.getWritePointer (1);

            for (int i = 0; i < numSamples; ++i)
                monoL[i] = monoR[i] = src[i];

            processStereo (monoL, monoR, numSamples, p, fxMixMod);

            for (int i = 0; i < numSamples; ++i)
                src[i] = monoL[i];
        }

        void processStereo (float* left, float* right, int numSamples,
                            const FxChainParams& p, float fxMixMod) noexcept
        {
            if (! primed)
                prime (p);

            const float sr = (float) sampleRate;

            //== Stage 1: Tone & Grit ==========================================
            // Low cut first, so the drive never works on muddy lows. The tilt
            // then leans the tone dark or bright around 700 Hz.
            {
                const float drive01 = juce::jlimit (0.0f, 1.0f, p.gritDrive * 0.01f);
                const float toneDb  = juce::jlimit (-12.0f, 12.0f, p.gritTone);
                const float lowCut  = juce::jlimit (20.0f, 400.0f, p.gritLowCut);

                gritMixSmoothed.setTargetValue (p.gritOn ? 1.0f : 0.0f);
                gritDriveSmoothed.setTargetValue (drive01);
                gritToneLowSmoothed.setTargetValue (
                    juce::Decibels::decibelsToGain (toneDb * 0.5f));
                gritToneHighSmoothed.setTargetValue (
                    juce::Decibels::decibelsToGain (-toneDb * 0.5f));

                const bool gritActive = p.gritOn
                                        || gritMixSmoothed.isSmoothing()
                                        || gritMixSmoothed.getCurrentValue() > 1.0e-4f;

                if (gritActive)
                {
                    // One-pole low cut on the way in.
                    const float hpCoeff = 1.0f - std::exp (
                        -juce::MathConstants<float>::twoPi * lowCut / sr);

                    // One-pole tilt split at 700 Hz.
                    const float tiltCoeff = 1.0f - std::exp (
                        -juce::MathConstants<float>::twoPi * 700.0f / sr);

                    // Gentle 16 kHz low pass after the shaper, to keep the
                    // upper harmonics soft instead of harsh.
                    const float lpCoeff = 1.0f - std::exp (
                        -juce::MathConstants<float>::twoPi * 16000.0f / sr);

                    for (int i = 0; i < numSamples; ++i)
                    {
                        const float mixNow   = gritMixSmoothed.getNextValue();
                        const float driveNow = gritDriveSmoothed.getNextValue();
                        const float lowGain  = gritToneLowSmoothed.getNextValue();
                        const float highGain = gritToneHighSmoothed.getNextValue();

                        // Drive pre-gain 1..8 on a square curve, so the first
                        // part of the knob stays almost clean. The 1/sqrt(pre)
                        // makeup keeps the small-signal level close to unity.
                        const float preGain = 1.0f + driveNow * driveNow * 7.0f;
                        const float makeup  = 1.0f / std::sqrt (preGain);

                        const float inL = left[i];
                        const float inR = right[i];

                        gritHpL += (inL - gritHpL) * hpCoeff;
                        gritHpR += (inR - gritHpR) * hpCoeff;

                        float wL = inL - gritHpL;
                        float wR = inR - gritHpR;

                        // Blend the tanh curve in with the drive amount. At 0 %
                        // the shaper is a straight wire, so switching the stage
                        // on never adds grit of its own.
                        const float shaperMix = driveNow;
                        const float shapedL = std::tanh (wL * preGain) * makeup;
                        const float shapedR = std::tanh (wR * preGain) * makeup;
                        wL += (shapedL - wL) * shaperMix;
                        wR += (shapedR - wR) * shaperMix;

                        gritTiltL += (wL - gritTiltL) * tiltCoeff;
                        gritTiltR += (wR - gritTiltR) * tiltCoeff;

                        wL = gritTiltL * lowGain + (wL - gritTiltL) * highGain;
                        wR = gritTiltR * lowGain + (wR - gritTiltR) * highGain;

                        gritLpL += (wL - gritLpL) * lpCoeff;
                        gritLpR += (wR - gritLpR) * lpCoeff;
                        wL = gritLpL;
                        wR = gritLpR;

                        left[i]  = inL + (wL - inL) * mixNow;
                        right[i] = inR + (wR - inR) * mixNow;
                    }
                }
            }

            //== Stage 2: Chorus ================================================
            // One short ring buffer per channel and two quadrature taps each.
            // The right taps sit 90 degrees from the left ones, so a mono
            // source opens into a wide, still mono-safe, image.
            {
                const float rate  = juce::jlimit (0.1f, 8.0f, p.chorusRate);
                const float depth = juce::jlimit (0.0f, 1.0f, p.chorusDepth * 0.01f);
                const float mix   = juce::jlimit (0.0f, 1.0f,
                                                  p.chorusMix * 0.01f + fxMixMod);

                chorusMixSmoothed.setTargetValue (p.chorusOn ? mix : 0.0f);
                chorusDepthSmoothed.setTargetValue (depth);

                const bool chorusActive = p.chorusOn
                                          || chorusMixSmoothed.isSmoothing()
                                          || chorusMixSmoothed.getCurrentValue() > 1.0e-4f;

                if (chorusActive)
                {
                    const float phaseInc     = rate / sr;
                    const float centreSamp   = 0.011f * sr;
                    const float maxDepthSamp = 0.0035f * sr;

                    for (int i = 0; i < numSamples; ++i)
                    {
                        const float phaseNow = chorusPhase;
                        chorusPhase += phaseInc;

                        if (chorusPhase >= 1.0f)
                            chorusPhase -= 1.0f;

                        const float depthNow  = chorusDepthSmoothed.getNextValue();
                        const float depthSamp = depthNow * maxDepthSamp;
                        const float mixNow    = chorusMixSmoothed.getNextValue();

                        chorusBufL[(size_t) chorusWrite] = left[i];
                        chorusBufR[(size_t) chorusWrite] = right[i];

                        // Quadrature taps: 0 / 180 on the left, 90 / 270 on the right.
                        const float dL1 = centreSamp + smoove::dsp::fastSin (phaseNow) * depthSamp;
                        const float dL2 = centreSamp + smoove::dsp::fastSin (phaseNow + 0.5f) * depthSamp;
                        const float dR1 = centreSamp + smoove::dsp::fastSin (phaseNow + 0.25f) * depthSamp;
                        const float dR2 = centreSamp + smoove::dsp::fastSin (phaseNow + 0.75f) * depthSamp;

                        const float wetL = 0.5f * (readChorus (chorusBufL, dL1)
                                                   + readChorus (chorusBufL, dL2));
                        const float wetR = 0.5f * (readChorus (chorusBufR, dR1)
                                                   + readChorus (chorusBufR, dR2));

                        chorusWrite = (chorusWrite + 1) % chorusSize;

                        left[i]  += (wetL - left[i])  * mixNow;
                        right[i] += (wetR - right[i]) * mixNow;
                    }
                }
            }

            //== Stage 3: Delay =================================================
            // Tempo-synced or free time, one fixed buffer per channel, gentle
            // damping in the feedback path so the tail never builds up harshness.
            {
                // 1/4, 1/8, 1/8 dotted, 1/16, in beats.
                static const float divisionBeats[] = { 1.0f, 0.5f, 0.75f, 0.25f };
                const int   divIndex = juce::jlimit (0, 3, p.delayDiv);
                const float bpm      = (float) juce::jmax (20.0, p.bpm);

                const float delayMs = p.delaySync
                    ? divisionBeats[divIndex] * 60000.0f / bpm
                    : juce::jlimit (1.0f, 2000.0f, p.delayTime);

                const float delaySamples = juce::jlimit (2.0f, (float) (delaySize - 4),
                                                         delayMs * 0.001f * sr);
                const float mix = juce::jlimit (0.0f, 1.0f, p.delayMix * 0.01f + fxMixMod);
                const float fb  = juce::jlimit (0.0f, 0.85f, p.delayFeedback * 0.01f);

                delayMixSmoothed.setTargetValue (p.delayOn ? mix : 0.0f);
                delayFeedbackSmoothed.setTargetValue (fb);
                delayTimeSmoothed.setTargetValue (delaySamples);

                // The damping moves the feedback low pass between 18 kHz and
                // about 1.8 kHz as the feedback rises.
                const float dampCutoff = 18000.0f * std::pow (0.10f, fb);
                const float dampCoeff = 1.0f - std::exp (
                    -juce::MathConstants<float>::twoPi * dampCutoff / sr);

                const bool delayActive = p.delayOn
                                         || delayMixSmoothed.isSmoothing()
                                         || delayMixSmoothed.getCurrentValue() > 1.0e-4f;

                if (delayActive)
                {
                    for (int i = 0; i < numSamples; ++i)
                    {
                        const float delayNow = delayTimeSmoothed.getNextValue();
                        const float mixNow   = delayMixSmoothed.getNextValue();
                        const float fbNow    = delayFeedbackSmoothed.getNextValue();

                        const float inL = left[i];
                        const float inR = right[i];

                        const float wetL = readDelay (delayBufL, delayNow);
                        const float wetR = readDelay (delayBufR, delayNow);

                        delayDampL += (wetL - delayDampL) * dampCoeff;
                        delayDampR += (wetR - delayDampR) * dampCoeff;

                        // Damping sits only in the feedback path, so the dry
                        // signal and the first repeat stay open.
                        if (p.delayPingPong)
                        {
                            // Cross-fed feedback: the repeats bounce between
                            // the two sides.
                            delayBufL[(size_t) delayWrite] = inL + std::tanh (delayDampR * fbNow);
                            delayBufR[(size_t) delayWrite] = inR + std::tanh (delayDampL * fbNow);
                        }
                        else
                        {
                            delayBufL[(size_t) delayWrite] = inL + std::tanh (delayDampL * fbNow);
                            delayBufR[(size_t) delayWrite] = inR + std::tanh (delayDampR * fbNow);
                        }

                        delayWrite = (delayWrite + 1) % delaySize;

                        left[i]  = inL + (wetL - inL) * mixNow;
                        right[i] = inR + (wetR - inR) * mixNow;
                    }
                }
            }

            //== Stage 4: Master Polish =========================================
            {
                const float gainDb    = juce::jlimit (-24.0f, 12.0f, p.masterGain);
                const float ceilingDb = juce::jlimit (-3.0f, 0.0f, p.masterCeiling);
                const float ceiling   = juce::jmax (0.0001f,
                                                    juce::Decibels::decibelsToGain (ceilingDb));

                masterGainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (gainDb));
                masterCeilingSmoothed.setTargetValue (ceiling);
                clipBlendSmoothed.setTargetValue (p.masterMode == 1 ? 1.0f : 0.0f);

                // Fast attack, smooth release. 80 ms is short enough to catch a
                // big chord and long enough not to pump.
                const float releaseCoeff = std::exp (-1.0f / (0.08f * sr));

                float peakL = 0.0f, peakR = 0.0f;

                for (int i = 0; i < numSamples; ++i)
                {
                    const float gainNow    = masterGainSmoothed.getNextValue();
                    const float ceilingNow = masterCeilingSmoothed.getNextValue();
                    const float clipNow    = clipBlendSmoothed.getNextValue();

                    float l = left[i] * gainNow;
                    float r = right[i] * gainNow;

                    // Limiter path: instant attack, smooth release.
                    const float peak = juce::jmax (std::abs (l), std::abs (r));
                    const float required = (peak > ceilingNow && peak > 0.0f)
                                             ? ceilingNow / peak : 1.0f;

                    if (required < limiterGain)
                        limiterGain = required;
                    else
                        limiterGain = required + (limiterGain - required) * releaseCoeff;

                    const float limitedL = l * limiterGain;
                    const float limitedR = r * limiterGain;

                    // Soft-clip path: a rounded wall at the ceiling instead of
                    // a hard edge.
                    const float clippedL = std::tanh (l / ceilingNow) * ceilingNow;
                    const float clippedR = std::tanh (r / ceilingNow) * ceilingNow;

                    l = limitedL + (clippedL - limitedL) * clipNow;
                    r = limitedR + (clippedR - limitedR) * clipNow;

                    // Final safety net. The ceiling can never let a sample
                    // through above full scale, even with an extreme gain.
                    l = juce::jlimit (-1.0f, 1.0f, l);
                    r = juce::jlimit (-1.0f, 1.0f, r);

                    if (! std::isfinite (l)) l = 0.0f;
                    if (! std::isfinite (r)) r = 0.0f;

                    left[i] = l;
                    right[i] = r;

                    peakL = juce::jmax (peakL, std::abs (l));
                    peakR = juce::jmax (peakR, std::abs (r));
                }

                lastPeakL = peakL;
                lastPeakR = peakR;
            }
        }

        float getPeakLeft()  const noexcept { return lastPeakL; }
        float getPeakRight() const noexcept { return lastPeakR; }

    private:
        /** Linear read from a ring buffer, delay in samples behind the write
            head. The delay is clamped to the buffer, so no read ever wraps
            into a stale slot. */
        float readChorus (const std::vector<float>& buf, float delay) const noexcept
        {
            return readRing (buf, chorusSize, chorusWrite, delay);
        }

        float readDelay (const std::vector<float>& buf, float delay) const noexcept
        {
            return readRing (buf, delaySize, delayWrite, delay);
        }

        static float readRing (const std::vector<float>& buf, int size,
                               int writeIndex, float delay) noexcept
        {
            float pos = (float) writeIndex - juce::jlimit (1.0f, (float) (size - 2), delay);

            while (pos < 0.0f)
                pos += (float) size;

            const int i0 = (int) pos;
            const int i1 = (i0 + 1) % size;
            const float frac = pos - (float) i0;

            return buf[(size_t) i0] + (buf[(size_t) i1] - buf[(size_t) i0]) * frac;
        }

        /** Starts every smoother at the value the first block will hear. */
        void prime (const FxChainParams& p) noexcept
        {
            gritMixSmoothed.setCurrentAndTargetValue (p.gritOn ? 1.0f : 0.0f);
            gritDriveSmoothed.setCurrentAndTargetValue (
                juce::jlimit (0.0f, 1.0f, p.gritDrive * 0.01f));
            gritToneLowSmoothed.setCurrentAndTargetValue (
                juce::Decibels::decibelsToGain (juce::jlimit (-12.0f, 12.0f, p.gritTone) * 0.5f));
            gritToneHighSmoothed.setCurrentAndTargetValue (
                juce::Decibels::decibelsToGain (-juce::jlimit (-12.0f, 12.0f, p.gritTone) * 0.5f));

            chorusMixSmoothed.setCurrentAndTargetValue (
                p.chorusOn ? juce::jlimit (0.0f, 1.0f, p.chorusMix * 0.01f) : 0.0f);
            chorusDepthSmoothed.setCurrentAndTargetValue (
                juce::jlimit (0.0f, 1.0f, p.chorusDepth * 0.01f));

            delayMixSmoothed.setCurrentAndTargetValue (
                p.delayOn ? juce::jlimit (0.0f, 1.0f, p.delayMix * 0.01f) : 0.0f);
            delayFeedbackSmoothed.setCurrentAndTargetValue (
                juce::jlimit (0.0f, 0.85f, p.delayFeedback * 0.01f));

            // Prime with the effective (synced or free) time so the first
            // block does not glide in from a different delay.
            static const float divisionBeats[] = { 1.0f, 0.5f, 0.75f, 0.25f };
            const int   divIndex = juce::jlimit (0, 3, p.delayDiv);
            const float bpm      = (float) juce::jmax (20.0, p.bpm);
            const float delayMs  = p.delaySync
                ? divisionBeats[divIndex] * 60000.0f / bpm
                : juce::jlimit (1.0f, 2000.0f, p.delayTime);

            delayTimeSmoothed.setCurrentAndTargetValue (
                juce::jlimit (2.0f, (float) (delaySize - 4),
                              delayMs * 0.001f * (float) sampleRate));

            masterGainSmoothed.setCurrentAndTargetValue (
                juce::Decibels::decibelsToGain (juce::jlimit (-24.0f, 12.0f, p.masterGain)));
            masterCeilingSmoothed.setCurrentAndTargetValue (
                juce::jmax (0.0001f, juce::Decibels::decibelsToGain (
                                        juce::jlimit (-3.0f, 0.0f, p.masterCeiling))));
            clipBlendSmoothed.setCurrentAndTargetValue (p.masterMode == 1 ? 1.0f : 0.0f);

            limiterGain = 1.0f;
            primed = true;
        }

        double sampleRate = 44100.0;
        bool   primed = false;

        // Chorus ring: 40 ms per channel, two taps per side.
        std::vector<float> chorusBufL, chorusBufR;
        int chorusSize = 0, chorusWrite = 0;
        float chorusPhase = 0.0f;

        // Delay ring: 2 s per channel.
        std::vector<float> delayBufL, delayBufR;
        int delaySize = 0, delayWrite = 0;
        float delayDampL = 0.0f, delayDampR = 0.0f;

        // Tone & Grit state.
        float gritHpL = 0.0f, gritHpR = 0.0f;
        float gritTiltL = 0.0f, gritTiltR = 0.0f;
        float gritLpL = 0.0f, gritLpR = 0.0f;

        float limiterGain = 1.0f;

        juce::SmoothedValue<float> gritMixSmoothed, gritDriveSmoothed;
        juce::SmoothedValue<float> gritToneLowSmoothed, gritToneHighSmoothed;

        juce::SmoothedValue<float> chorusMixSmoothed, chorusDepthSmoothed;

        juce::SmoothedValue<float> delayMixSmoothed, delayFeedbackSmoothed, delayTimeSmoothed;

        juce::SmoothedValue<float> masterGainSmoothed, masterCeilingSmoothed, clipBlendSmoothed;

        // Scratch buffer for a mono host. Sized in prepare().
        juce::AudioBuffer<float> monoBuffer;

        float lastPeakL = 0.0f, lastPeakR = 0.0f;
    };
} // namespace smoove::dsp
