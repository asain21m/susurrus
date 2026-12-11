#pragma once

#include "PedalDsp.h"

// ModCore: one configurable stereo modulation engine shared by the modulation pedals
// (Source/Pedals/ModPedals.cpp). A pedal maps its knobs to Settings once per block; the core
// smooths the values per sample so knob moves never zipper.
//
//   chorus / flanger / vibrato  modulated delay line (BBD flavour optional), feedback for flangers
//   dimension                   two short lines on antiphase triangle LFOs, cross-mixed (Dimension C)
//   phaser                      N first-order allpass stages swept by the LFO, with resonance
//   tremolo                     amplitude LFO, optional photocell lag (optical)
namespace vfx::dsp
{

class ModCore
{
public:
    enum class Type { chorus, flanger, vibrato, dimension, phaser, tremolo };

    struct Settings
    {
        Type type = Type::chorus;
        float rateHz = 1.0f;
        Lfo::Shape shape = Lfo::sine;
        float squareness = 0.0f;   // 0 = shape as is .. 1 = pushed towards square (tremolo Wave)
        float stereoPhase = 0.0f;  // LFO offset of the right channel, in cycles (0 .. 0.5)
        bool antiphaseWet = false; // R = dry - wet (classic stereo chorus output)
        int voices = 1;            // chorus voices, LFO offsets spread over one cycle

        // delay types
        float centreMs = 7.0f, depthMs = 2.0f;
        float feedback = 0.0f;     // -0.95 .. 0.95
        float mix = 0.5f;          // wet amount, dry = 1 - mix for vibrato-like settings (see dryLevel)
        float dryLevel = 1.0f;     // 0 for pure vibrato
        float bbd = 0.0f;          // 0..1: bandlimit, clock noise and soft saturation of a bucket brigade
        float wetLowpassHz = 20000.0f, wetHighpassHz = 0.0f;

        // phaser
        int stages = 4;
        float sweepLoHz = 200.0f, sweepHiHz = 2400.0f;

        // tremolo
        float tremDepth = 0.5f;
        float opticalLagMs = 0.0f;

        float level = 1.0f;        // output gain (after mixing)
    };

    void prepare (double sampleRate, int)
    {
        sr = sampleRate;
        for (auto* b : { &lineL, &lineR, &lineM })
            b->allocate ((int) (0.08 * sr) + 16);
        reset();
        first = true;
    }

    void reset()
    {
        for (auto* b : { &lineL, &lineR, &lineM })
            b->clear();
        for (auto& st : apL) st = {};
        for (auto& st : apR) st = {};
        fbL = fbR = phFbL = phFbR = 0.0f;
        tremL = tremR = 1.0f;
        for (auto* f : { &preL, &preR, &postL, &postR }) f->reset();
        for (auto* f : { &hpL, &hpR }) f->reset();
    }

    // amount: 1 normally, 0 while bypassed with trails (ModCore has no tails: dry passes through)
    void process (float* L, float* R, int n, const Settings& s, float amount = 1.0f)
    {
        if (first)
        {
            snapAll (s);
            first = false;
        }
        const float a = timeCoef (12.0f, sr); // ~12 ms parameter glide
        cCentre.a = cDepth.a = cMix.a = cDry.a = cLevel.a = cFb.a = cTrem.a = a;

        const float wetLp = s.bbd > 0.0f ? std::min (s.wetLowpassHz, lerp (20000.0f, 6500.0f, s.bbd)) : s.wetLowpassHz;
        preL.setCutoff (wetLp, sr);  preR.setCutoff (wetLp, sr);
        postL.setCutoff (wetLp, sr); postR.setCutoff (wetLp, sr);
        const bool useHp = s.wetHighpassHz > 10.0f;
        if (useHp) { hpL.setCutoff (s.wetHighpassHz, sr); hpR.setCutoff (s.wetHighpassHz, sr); }
        const float lag = s.opticalLagMs > 0.0f ? timeCoef (s.opticalLagMs, sr) : 0.0f;
        const int stages = std::clamp (s.stages, 1, maxStages);
        const int voices = std::clamp (s.voices, 1, 3);

        for (int i = 0; i < n; ++i)
        {
            const float centre = cCentre.next (s.centreMs), depth = cDepth.next (s.depthMs);
            const float mix = cMix.next (s.mix * amount), dry = cDry.next (amount < 1.0f ? 1.0f : s.dryLevel);
            const float level = cLevel.next (amount < 1.0f ? 1.0f : s.level);
            const float fb = cFb.next (s.feedback);

            lfo.advance (s.rateHz, sr);
            auto lfoAt = [&] (float offset)
            {
                float ph = lfo.phase + offset;
                ph -= std::floor (ph);
                float v = lfo.value (s.shape, ph);
                if (s.squareness > 0.0f) // Wave knob: rounder .. squarer
                    v = lerp (v, softClip (v * (1.0f + 10.0f * s.squareness)) / softClip (1.0f + 10.0f * s.squareness), s.squareness);
                return v;
            };
            const float lfoL = lfoAt (0.0f), lfoR = lfoAt (s.stereoPhase);

            const float inL = L[i], inR = R[i];
            float outL = inL, outR = inR;

            switch (s.type)
            {
                case Type::chorus:
                case Type::flanger:
                case Type::vibrato:
                {
                    float xL = inL + softClip (fbL * fb), xR = inR + softClip (fbR * fb);
                    if (s.bbd > 0.0f) { xL = bbdIn (preL.process (xL), s.bbd); xR = bbdIn (preR.process (xR), s.bbd); }
                    lineL.push (xL);
                    lineR.push (xR);
                    float wL = 0.0f, wR = 0.0f;
                    for (int v = 0; v < voices; ++v)
                    {
                        const float off = (float) v / (float) voices;
                        const float mL = voices == 1 ? lfoL : lfoAt (off), mR = voices == 1 ? lfoR : lfoAt (off + s.stereoPhase);
                        wL += lineL.readCubic (delaySamples (centre + depth * mL));
                        wR += lineR.readCubic (delaySamples (centre + depth * mR));
                    }
                    wL /= (float) voices; wR /= (float) voices;
                    // clock hiss of the BBD: follows the signal, so silence stays silent
                    hissEnv = std::max (std::abs (inL) + std::abs (inR), hissEnv * 0.9997f);
                    const float hiss = 0.0004f * s.bbd * std::min (1.0f, hissEnv * 4.0f);
                    fbL = wL; fbR = wR;
                    if (s.bbd > 0.0f) { wL = postL.process (wL) + noise.next() * hiss; wR = postR.process (wR) + noise.next() * hiss; }
                    else if (wetLp < 19000.0f) { wL = postL.process (wL); wR = postR.process (wR); }
                    if (useHp) { wL = hpL.process (wL); wR = hpR.process (wR); }
                    if (s.antiphaseWet)
                    {
                        const float w = 0.5f * (wL + wR);
                        outL = dry * inL + mix * w;
                        outR = dry * inR - mix * w;
                    }
                    else
                    {
                        outL = dry * inL + mix * wL;
                        outR = dry * inR + mix * wR;
                    }
                    break;
                }
                case Type::dimension:
                {
                    // one mono line, two taps swept in antiphase by a triangle; each side gets one
                    // tap and a little of the other inverted: wide, still, no obvious wobble
                    float x = 0.5f * (inL + inR);
                    if (s.bbd > 0.0f) x = bbdIn (preL.process (x), s.bbd);
                    lineM.push (x);
                    const float tri = lfo.value (Lfo::triangle, lfo.phase);
                    float wA = lineM.readCubic (delaySamples (centre + depth * tri));
                    float wB = lineM.readCubic (delaySamples (centre - depth * tri));
                    if (s.bbd > 0.0f) { wA = postL.process (wA); wB = postR.process (wB); }
                    outL = dry * inL + mix * (wA - 0.45f * wB);
                    outR = dry * inR + mix * (wB - 0.45f * wA);
                    break;
                }
                case Type::phaser:
                {
                    const float fL = expMap (0.5f + 0.5f * lfoL, s.sweepLoHz, s.sweepHiHz);
                    const float fR = expMap (0.5f + 0.5f * lfoR, s.sweepLoHz, s.sweepHiHz);
                    const float cL = apCoef (fL), cR = apCoef (fR);
                    float yL = inL + phFbL * fb, yR = inR + phFbR * fb;
                    for (int k = 0; k < stages; ++k)
                    {
                        yL = apL[(size_t) k].process (yL, cL);
                        yR = apR[(size_t) k].process (yR, cR);
                    }
                    phFbL = softClip (yL); phFbR = softClip (yR);
                    outL = dry * inL + mix * yL;
                    outR = dry * inR + mix * yR;
                    break;
                }
                case Type::tremolo:
                {
                    const float depthT = cTrem.next (s.tremDepth * amount);
                    float gL = 1.0f - depthT * (0.5f - 0.5f * lfoL);
                    float gR = 1.0f - depthT * (0.5f - 0.5f * lfoR);
                    if (lag > 0.0f) // photocell: slow rise / fall, rounds the corners of the wave
                    {
                        tremL = gL + lag * (tremL - gL);
                        tremR = gR + lag * (tremR - gR);
                        gL = tremL; gR = tremR;
                    }
                    outL = inL * gL;
                    outR = inR * gR;
                    break;
                }
            }
            L[i] = outL * level;
            R[i] = outR * level;
        }
    }

private:
    static constexpr int maxStages = 12;

    struct Ap1
    {
        float z = 0.0f;
        float process (float x, float c) noexcept { const float y = c * x + z; z = x - c * y; return y; }
    };

    float delaySamples (float ms) const noexcept { return std::clamp (ms * 0.001f * (float) sr, 1.0f, (float) (0.048 * sr)); }
    float apCoef (float hz) const noexcept
    {
        const float t = std::tan (kPi * std::min (hz, 0.45f * (float) sr) / (float) sr);
        return (t - 1.0f) / (t + 1.0f);
    }
    static float bbdIn (float x, float amount) noexcept { return lerp (x, softClip (x * 1.4f) / 1.4f, amount); }

    void snapAll (const Settings& s)
    {
        cCentre.snap (s.centreMs); cDepth.snap (s.depthMs); cMix.snap (s.mix); cDry.snap (s.dryLevel);
        cLevel.snap (s.level); cFb.snap (s.feedback); cTrem.snap (s.tremDepth);
    }

    double sr = 48000.0;
    bool first = true;
    Lfo lfo;
    Noise noise;
    DelayBuffer lineL, lineR, lineM;
    std::array<Ap1, maxStages> apL {}, apR {};
    float fbL = 0, fbR = 0, phFbL = 0, phFbR = 0, tremL = 1, tremR = 1, hissEnv = 0;
    OnePoleLP preL, preR, postL, postR;
    OnePoleHP hpL, hpR;
    Smooth cCentre, cDepth, cMix, cDry, cLevel, cFb, cTrem;
};

} // namespace vfx::dsp
