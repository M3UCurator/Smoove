#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include <cmath>

#include "SmooveEq.h"

//==============================================================================
namespace smoove::dsp
{
    /** Plain-value snapshot of the FX rack parameters. The processor fills this
        from the APVTS; the offline golden test fills it with fixed values, so
        the chain never needs a plug-in host or a value tree to run. */
    struct FxChainParams
    {
        float chorusRate = 1.4f, chorusDepth = 0.35f, chorusMix = 0.0f;
        float chorusSpread = 0.75f, chorusFeedback = 0.0f, chorusLowCut = 120.0f;
        int   chorusVoices = 0;

        bool  eqBypass = true;
        float eqMix = 1.0f;
        float eqLowFreq = 120.0f, eqLowGain = 0.0f;
        float eqMidFreq = 1200.0f, eqMidGain = 0.0f, eqMidQ = 1.0f;
        float eqHighFreq = 8000.0f, eqHighGain = 0.0f;

        bool  delayBypass = true, delaySync = true, delayPingPong = false;
        int   delayDiv = 2;
        float delayTime = 0.25f, delayFeedback = 0.35f, delayDamping = 0.30f;
        float delayWidth = 0.80f, delayMix = 0.0f;

        int   satType = 0, satPostFilter = 0;
        float satDrive = 0.0f, satTone = 0.5f, satBias = 0.0f, satMix = 1.0f;

        float masterGain = -4.0f, masterCeiling = 0.0f, masterRelease = 0.15f;
        float masterMix = 1.0f, masterTone = 0.0f, masterWidth = 1.0f;
        bool  masterClip = false;

        double bpm = 120.0;
    };

    //==========================================================================
    /** Chorus -> EQ -> delay -> saturation -> width/tone -> limiter, in that
        order. The voice produces the input; this class only processes audio. */
    class FxChain
    {
    public:
        void prepare (double newSampleRate, int maxBlockSize) noexcept
        {
            sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;

            juce::dsp::ProcessSpec spec { sampleRate,
                                          (juce::uint32) juce::jmax (1, maxBlockSize), 2 };

            for (auto& voice : chorusVoices)
            {
                voice.left.prepare (spec);
                voice.left.setMaximumDelayInSamples (juce::jmax (1, (int) (sampleRate * 0.06)));
                voice.left.reset();
                voice.right.prepare (spec);
                voice.right.setMaximumDelayInSamples (juce::jmax (1, (int) (sampleRate * 0.06)));
                voice.right.reset();
            }

            chorusPhase = 0.0f;
            chorusHpState[0] = chorusHpState[1] = 0.0f;

            delayLine.prepare (spec);
            delayLine.setMaximumDelayInSamples (juce::jmax (1, (int) (sampleRate * 2.5)));
            delayLine.reset();

            for (int ch = 0; ch < 2; ++ch)
                satDc[ch] = satToneState[ch] = satPostState[ch] = 0.0f;

            limiterGain = 1.0f;

            toneCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 800.0f
                                             / (float) sampleRate);
            toneL = toneR = 0.0f;

            for (int ch = 0; ch < 2; ++ch)
            {
                eqLow[ch].reset();
                eqMid[ch].reset();
                eqHigh[ch].reset();
            }

            dampedL = dampedR = 0.0f;

            masterGainSmoothed.reset (sampleRate, 0.02);
            masterMixSmoothed.reset (sampleRate, 0.02);
            satMixSmoothed.reset (sampleRate, 0.02);
            delayMixSmoothed.reset (sampleRate, 0.02);
            delayFeedbackSmoothed.reset (sampleRate, 0.02);
            delayTimeSmoothed.reset (sampleRate, 0.05);

            primed = false;
        }

        /** Clears every delay and filter so a host can disable and re-enable
            the plug-in without a click or a stale tail. */
        void reset() noexcept
        {
            for (auto& voice : chorusVoices)
            {
                voice.left.reset();
                voice.right.reset();
            }

            chorusPhase = 0.0f;
            chorusHpState[0] = chorusHpState[1] = 0.0f;
            delayLine.reset();

            for (int ch = 0; ch < 2; ++ch)
            {
                satDc[ch] = satToneState[ch] = satPostState[ch] = 0.0f;
                eqLow[ch].reset();
                eqMid[ch].reset();
                eqHigh[ch].reset();
            }

            limiterGain = 1.0f;
            toneL = toneR = 0.0f;
            dampedL = dampedR = 0.0f;
            lastPeakL = lastPeakR = 0.0f;
            primed = false;
        }

        /** Processes a stereo buffer in place and records its peak levels. */
        void process (juce::AudioBuffer<float>& buffer, const FxChainParams& p,
                      float fxMixMod) noexcept
        {
            const int numSamples = buffer.getNumSamples();

            if (numSamples <= 0 || buffer.getNumChannels() < 2)
                return;

            if (! primed)
                prime (p);

            const double sr = sampleRate;
            auto* left  = buffer.getWritePointer (0);
            auto* right = buffer.getWritePointer (1);

            //== Chorus (multi-voice, low-cut wet path) ==========================
            {
                const float rate   = p.chorusRate;
                const float depth  = p.chorusDepth;
                const float mix    = juce::jlimit (0.0f, 1.0f, p.chorusMix + fxMixMod);
                const int voicesIndex = juce::jlimit (0, 3, p.chorusVoices);
                const int voices = (voicesIndex == 0) ? 0 : (voicesIndex + 1);
                const float spread = p.chorusSpread;
                const float feedback = juce::jlimit (0.0f, 0.35f, p.chorusFeedback);
                const float lowCut = p.chorusLowCut;

                if (voices > 0 && mix > 0.0001f)
                {
                    chorusHpCoeff = 1.0f
                        - std::exp (-juce::MathConstants<float>::twoPi * lowCut / (float) sr);

                    const float centreSamples = 0.012f * (float) sr;
                    const float depthSamples  = depth * 0.0045f * (float) sr;
                    const float norm = 1.0f / (float) voices;
                    const float phaseInc = rate / (float) sr;

                    for (int i = 0; i < numSamples; ++i)
                    {
                        chorusPhase += phaseInc;
                        if (chorusPhase >= 1.0f)
                            chorusPhase -= 1.0f;

                        float wetL = 0.0f, wetR = 0.0f;

                        for (int v = 0; v < voices; ++v)
                        {
                            const float phase  = chorusPhase + (float) v / (float) voices;
                            const float angleL = juce::MathConstants<float>::twoPi * phase;
                            const float angleR = angleL + spread * juce::MathConstants<float>::halfPi;

                            auto& vl = chorusVoices[v].left;
                            auto& vr = chorusVoices[v].right;

                            const float dL = juce::jlimit (1.0f,
                                                           (float) vl.getMaximumDelayInSamples() - 1.0f,
                                                           centreSamples + std::sin (angleL) * depthSamples);
                            const float dR = juce::jlimit (1.0f,
                                                           (float) vr.getMaximumDelayInSamples() - 1.0f,
                                                           centreSamples + std::sin (angleR) * depthSamples);
                            vl.setDelay (dL);
                            vr.setDelay (dR);

                            wetL += vl.popSample (0);
                            wetR += vr.popSample (1);
                        }

                        wetL *= norm;
                        wetR *= norm;

                        // Low cut on the wet path only, so the dry signal stays intact.
                        chorusHpState[0] += (wetL - chorusHpState[0]) * chorusHpCoeff;
                        chorusHpState[1] += (wetR - chorusHpState[1]) * chorusHpCoeff;
                        wetL -= chorusHpState[0];
                        wetR -= chorusHpState[1];

                        for (int v = 0; v < voices; ++v)
                        {
                            chorusVoices[v].left.pushSample (0, left[i] + std::tanh (wetL * feedback));
                            chorusVoices[v].right.pushSample (1, right[i] + std::tanh (wetR * feedback));
                        }

                        left[i]  += (wetL - left[i])  * mix;
                        right[i] += (wetR - right[i]) * mix;
                    }
                }
            }

            //== Tempo-synced delay ==============================================
            {
                const float delayMix = juce::jlimit (0.0f, 1.0f, p.delayMix + fxMixMod);
                const bool  sync     = p.delaySync;
                const float feedback = p.delayFeedback;
                const float damping  = p.delayDamping;
                const bool  pingPong = p.delayPingPong;
                const float width    = p.delayWidth;
                const bool  bypass   = p.delayBypass;

                // "1/1", "1/2", "1/4", "1/4D", "1/8", "1/8D", "1/8T", "1/16" in beats.
                static const float divisionBeats[] = { 4.0f, 2.0f, 1.0f, 1.5f,
                                                       0.5f, 0.75f, 1.0f / 3.0f, 0.25f };
                const int divIndex = juce::jlimit (0, 7, p.delayDiv);

                const float delaySeconds = sync
                    ? divisionBeats[divIndex] * 60.0f / (float) juce::jmax (1.0, p.bpm)
                    : p.delayTime;

                delayTimeSmoothed.setTargetValue (
                    juce::jlimit (1.0f, (float) sr * 2.4f, delaySeconds * (float) sr));
                delayMixSmoothed.setTargetValue (delayMix);
                delayFeedbackSmoothed.setTargetValue (juce::jlimit (0.0f, 0.7f, feedback));

                const float dampCutoff = 18000.0f * std::pow (0.015f, damping);
                delayDampingCoeff = 1.0f
                    - std::exp (-juce::MathConstants<float>::twoPi * dampCutoff / (float) sr);

                if (! bypass && (delayMix > 0.0001f || delayMixSmoothed.isSmoothing()))
                {
                    for (int i = 0; i < numSamples; ++i)
                    {
                        delayLine.setDelay (delayTimeSmoothed.getNextValue());

                        const float inL = left[i];
                        const float inR = right[i];

                        const float wetL = delayLine.popSample (0);
                        const float wetR = delayLine.popSample (1);

                        dampedL += (wetL - dampedL) * delayDampingCoeff;
                        dampedR += (wetR - dampedR) * delayDampingCoeff;

                        const float fb = delayFeedbackSmoothed.getNextValue();

                        if (pingPong)
                        {
                            // Each tap feeds the other side, so the repeats bounce.
                            delayLine.pushSample (0, inL + std::tanh (dampedR * fb));
                            delayLine.pushSample (1, inR + std::tanh (dampedL * fb));
                        }
                        else
                        {
                            delayLine.pushSample (0, inL + std::tanh (dampedL * fb));
                            delayLine.pushSample (1, inR + std::tanh (dampedR * fb));
                        }

                        const float midWet  = (dampedL + dampedR) * 0.5f;
                        const float sideWet = (dampedL - dampedR) * 0.5f * width;

                        const float outL = midWet + sideWet;
                        const float outR = midWet - sideWet;

                        const float mix = delayMixSmoothed.getNextValue();
                        left[i]  = inL * (1.0f - mix) + outL * mix;
                        right[i] = inR * (1.0f - mix) + outR * mix;
                    }
                }
            }

            //== Saturation stage coefficients ===================================
            // 0 = Off, 1 = Soft Tube, 2 = Warm Tape, 3 = Hard Clip.
            const int   satType     = juce::jlimit (0, 3, p.satType);
            const float satDrive    = p.satDrive;
            const float satTone     = p.satTone;
            const float satBias     = p.satBias;
            const int   postFilter  = juce::jlimit (0, 3, p.satPostFilter);
            const float satPreGain  = 1.0f + satDrive * 3.0f;
            const float satBiasAmt  = satBias * satDrive;
            const bool  satActive   = satType > 0 && satDrive > 0.0005f;

            satDcCoeff   = 1.0f
                - std::exp (-juce::MathConstants<float>::twoPi * 12.0f / (float) sr);
            satToneCoeff = 1.0f
                - std::exp (-juce::MathConstants<float>::twoPi * 1200.0f / (float) sr);

            static const float postCutoffs[] = { 20000.0f, 16000.0f, 12000.0f, 8000.0f };
            satPostCoeff = 1.0f
                - std::exp (-juce::MathConstants<float>::twoPi * postCutoffs[postFilter]
                                / (float) sr);

            satMixSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, p.satMix + fxMixMod));

            //== Master output ===================================================
            const float gainDb     = p.masterGain;
            const bool  clipOn     = p.masterClip;
            const float ceilingLin = juce::Decibels::decibelsToGain (p.masterCeiling);
            const float releaseSec = juce::jmax (0.01f, p.masterRelease);
            const float masterMix  = p.masterMix;
            const float tone       = p.masterTone;
            const float width      = p.masterWidth;

            masterGainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (gainDb));
            masterMixSmoothed.setTargetValue (masterMix);

            const float limiterReleaseCoeff = std::exp (-1.0f / (releaseSec * (float) sr));

            //== 3-band EQ coefficients (block rate, no allocation) ==============
            const bool  eqActive = ! p.eqBypass;
            const float eqMix    = p.eqMix;

            if (eqActive)
            {
                const double eqRate = sr;

                const auto low  = smoove::dsp::Biquad::lowShelf (eqRate, p.eqLowFreq, p.eqLowGain);
                const auto mid  = smoove::dsp::Biquad::peak (eqRate, p.eqMidFreq,
                                                             p.eqMidQ, p.eqMidGain);
                const auto high = smoove::dsp::Biquad::highShelf (eqRate, p.eqHighFreq,
                                                                  p.eqHighGain);

                for (int ch = 0; ch < 2; ++ch)
                {
                    eqLow[ch].setCoefficients (low);
                    eqMid[ch].setCoefficients (mid);
                    eqHigh[ch].setCoefficients (high);
                }
            }
            else
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    eqLow[ch].reset();
                    eqMid[ch].reset();
                    eqHigh[ch].reset();
                }
            }

            float peakL = 0.0f, peakR = 0.0f;

            for (int i = 0; i < numSamples; ++i)
            {
                const float gain  = masterGainSmoothed.getNextValue();
                const float mix   = masterMixSmoothed.getNextValue();
                const float blend = satMixSmoothed.getNextValue();

                const float dryL = left[i];
                const float dryR = right[i];

                float l = dryL;
                float r = dryR;

                //== Saturation (bypassed at zero drive) =========================
                if (satActive)
                {
                    float sl  = l * satPreGain + satBiasAmt;
                    float sr2 = r * satPreGain + satBiasAmt;

                    if (satType == 1)
                    {
                        sl  = std::tanh (sl * 1.4f);
                        sr2 = std::tanh (sr2 * 1.4f);
                    }
                    else if (satType == 2)
                    {
                        sl  = sl  / (1.0f + std::abs (sl));
                        sr2 = sr2 / (1.0f + std::abs (sr2));
                    }
                    else
                    {
                        sl  = juce::jlimit (-1.0f, 1.0f, sl);
                        sr2 = juce::jlimit (-1.0f, 1.0f, sr2);
                    }

                    // Remove the DC the bias offset introduced.
                    satDc[0] += (sl  - satDc[0]) * satDcCoeff;
                    satDc[1] += (sr2 - satDc[1]) * satDcCoeff;
                    sl  -= satDc[0];
                    sr2 -= satDc[1];

                    // Tilt: 0 = dark, 1 = bright.
                    satToneState[0] += (sl  - satToneState[0]) * satToneCoeff;
                    satToneState[1] += (sr2 - satToneState[1]) * satToneCoeff;

                    sl  = satToneState[0] * (1.0f - satTone) + (sl  - satToneState[0]) * satTone;
                    sr2 = satToneState[1] * (1.0f - satTone) + (sr2 - satToneState[1]) * satTone;

                    satPostState[0] += (sl  - satPostState[0]) * satPostCoeff;
                    satPostState[1] += (sr2 - satPostState[1]) * satPostCoeff;

                    l += (satPostState[0] - l) * blend;
                    r += (satPostState[1] - r) * blend;
                }
                else
                {
                    // Keep the saturation state from drifting while the stage is off.
                    satDc[0] = satDc[1] = 0.0f;
                    satToneState[0] = satToneState[1] = 0.0f;
                    satPostState[0] = satPostState[1] = 0.0f;
                }

                //== 3-band EQ ===================================================
                if (eqActive)
                {
                    const float wetL = eqHigh[0].process (eqMid[0].process (eqLow[0].process (l)));
                    const float wetR = eqHigh[1].process (eqMid[1].process (eqLow[1].process (r)));

                    l += (wetL - l) * eqMix;
                    r += (wetR - r) * eqMix;
                }

                //== Stereo width (M/S) then tilt tone ===========================
                const float mid  = (l + r) * 0.5f;
                const float side = (l - r) * 0.5f * width;

                l = mid + side;
                r = mid - side;

                toneL += (l - toneL) * toneCoeff;
                toneR += (r - toneR) * toneCoeff;

                l = toneL * (1.0f - tone) + (l - toneL) * (1.0f + tone);
                r = toneR * (1.0f - tone) + (r - toneR) * (1.0f + tone);

                //== Master gain, limiter and clip ================================
                const float masterDryL = l;
                const float masterDryR = r;
                float mixL = l * gain;
                float mixR = r * gain;

                const float peak = juce::jmax (std::abs (mixL), std::abs (mixR));
                const float required = (peak > ceilingLin && peak > 0.0f)
                                         ? ceilingLin / peak : 1.0f;

                if (required < limiterGain)
                    limiterGain = required;                      // instant attack
                else
                    limiterGain = required + (limiterGain - required) * limiterReleaseCoeff;

                mixL *= limiterGain;
                mixR *= limiterGain;

                if (clipOn)
                {
                    // Soft clip instead of a hard wall, to avoid the harsh edge.
                    mixL = std::tanh (mixL / juce::jmax (0.0001f, ceilingLin)) * ceilingLin;
                    mixR = std::tanh (mixR / juce::jmax (0.0001f, ceilingLin)) * ceilingLin;
                }

                // Master dry/wet, so the limiter can be blended in.
                mixL = masterDryL + (mixL - masterDryL) * mix;
                mixR = masterDryR + (mixR - masterDryR) * mix;

                // Final safety soft clip so nothing downstream ever clips hard.
                mixL = std::tanh (mixL);
                mixR = std::tanh (mixR);

                if (! std::isfinite (mixL)) mixL = 0.0f;
                if (! std::isfinite (mixR)) mixR = 0.0f;

                left[i] = mixL;
                right[i] = mixR;

                peakL = juce::jmax (peakL, std::abs (mixL));
                peakR = juce::jmax (peakR, std::abs (mixR));
            }

            lastPeakL = peakL;
            lastPeakR = peakR;
        }

        float getPeakLeft()  const noexcept { return lastPeakL; }
        float getPeakRight() const noexcept { return lastPeakR; }

    private:
        struct ChorusVoiceLines
        {
            juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> left  { 9600 };
            juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> right { 9600 };
        };

        /** Starts every smoother at the value the first block will hear, so the
            chain matches the processor's old prepare-to-play priming. */
        void prime (const FxChainParams& p) noexcept
        {
            masterGainSmoothed.setCurrentAndTargetValue (
                juce::Decibels::decibelsToGain (p.masterGain));
            masterMixSmoothed.setCurrentAndTargetValue (p.masterMix);
            satMixSmoothed.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, p.satMix));
            delayMixSmoothed.setCurrentAndTargetValue (p.delayMix);
            delayFeedbackSmoothed.setCurrentAndTargetValue (juce::jlimit (0.0f, 0.7f, p.delayFeedback));
            delayTimeSmoothed.setCurrentAndTargetValue ((float) (sampleRate * 0.25));
            primed = true;
        }

        double sampleRate = 44100.0;
        bool   primed = false;

        ChorusVoiceLines chorusVoices[4];
        float chorusPhase = 0.0f;
        float chorusHpCoeff = 0.0f;
        float chorusHpState[2] { 0.0f, 0.0f };

        juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delayLine { 192000 };

        float satDcCoeff = 0.0f, satToneCoeff = 0.0f, satPostCoeff = 0.0f;
        float satDc[2] { 0.0f, 0.0f };
        float satToneState[2] { 0.0f, 0.0f };
        float satPostState[2] { 0.0f, 0.0f };

        float limiterGain = 1.0f;

        juce::SmoothedValue<float> masterGainSmoothed;
        juce::SmoothedValue<float> masterMixSmoothed;
        juce::SmoothedValue<float> satMixSmoothed;
        juce::SmoothedValue<float> delayMixSmoothed;
        juce::SmoothedValue<float> delayFeedbackSmoothed;
        juce::SmoothedValue<float> delayTimeSmoothed;

        float delayDampingCoeff = 0.0f;
        float dampedL = 0.0f, dampedR = 0.0f;

        float toneCoeff = 0.0f;
        float toneL = 0.0f, toneR = 0.0f;

        smoove::dsp::Biquad eqLow[2], eqMid[2], eqHigh[2];

        float lastPeakL = 0.0f, lastPeakR = 0.0f;
    };
} // namespace smoove::dsp
