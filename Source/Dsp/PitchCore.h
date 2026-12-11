#pragma once

// Pitch and rotor building blocks for the modulation / pitch pedals:
//  - Shifter: time-domain WSOLA-style voice (same method as the Pitch block: a read head runs at the
//    shifted speed, the hand-over head starts where the waveform matches best, the two crossfade),
//    mono in / mono out, with its own buffers so several voices can run side by side.
//  - OctaveDivider: the analogue way - a flip-flop square wave locked to the note, divided by 2 and 4,
//    shaped by the playing envelope; tracks single notes only, like vintage octave boxes.
//  - Rotor: horn + drum rotary speaker with independent acceleration, Doppler and amplitude motion.
#include "DspUtils.h"
#include "PedalDsp.h"
#include <array>

namespace vfx::dsp
{

class Shifter
{
public:
    void prepare (double sr)
    {
        fs = sr;
        line.allocate ((int) (0.15 * sr) + 16);
        dMin = (float) (0.005 * sr);
        range = (float) (0.030 * sr);
        search = (float) (0.015 * sr);
        corrLen = (int) (0.0033 * sr);
        reset();
    }
    void reset()
    {
        line.clear();
        headA = dMin + range * 0.5f;
        fadePos = -1;
    }

    float process (float x, float ratio) noexcept
    {
        line.push (x);
        const float drift = 1.0f - ratio;
        const float dMax = dMin + range;
        if (fadePos < 0 && std::abs (drift) > 1.0e-5f
            && ((drift > 0.0f && headA >= dMax) || (drift < 0.0f && headA <= dMin)))
        {
            headB = drift > 0.0f ? bestSplice (dMin, dMin + search, headA) : bestSplice (dMax - search, dMax, headA);
            const float travel = (range - search) / std::abs (drift);
            fadeLen = juce::jlimit (32, (int) (0.010 * fs), (int) (travel * 0.5f));
            fadePos = 0;
        }
        float y = line.readCubic (headA);
        if (fadePos >= 0)
        {
            const float t = (float) fadePos / (float) fadeLen;
            y = y * std::cos (t * 1.5707963f) + line.readCubic (headB) * std::sin (t * 1.5707963f);
        }
        const float hi = (float) (line.capacity() - 8);
        headA = juce::jlimit (2.0f, hi, headA + drift);
        if (fadePos >= 0)
        {
            headB = juce::jlimit (2.0f, hi, headB + drift);
            if (++fadePos >= fadeLen) { headA = headB; fadePos = -1; }
        }
        return y;
    }

private:
    float bestSplice (float from, float to, float current) const
    {
        const int a = juce::roundToInt (current);
        float best = (from + to) * 0.5f;
        double bestScore = -1.0e30;
        for (int c = (int) from; c <= (int) to; c += 2)
        {
            double dot = 0.0, energy = 1.0e-9;
            for (int j = 0; j < corrLen; j += 2)
            {
                const float xb = line.readInt (c - j);
                dot += (double) line.readInt (a - j) * xb;
                energy += (double) xb * xb;
            }
            const double score = dot / std::sqrt (energy);
            if (score > bestScore) { bestScore = score; best = (float) c; }
        }
        return best;
    }

    double fs = 48000.0;
    DelayBuffer line;
    float headA = 0, headB = 0, dMin = 240, range = 1440, search = 720;
    int fadePos = -1, fadeLen = 256, corrLen = 160;
};

// ---------------------------------------------------------------------------
class OctaveDivider
{
public:
    void prepare (double sr)
    {
        fs = (float) sr;
        reset();
    }
    void reset()
    {
        lp1 = lp2 = env = hp = 0.0f;
        state = false; div2 = div4 = 1.0f; last = 0.0f;
    }

    // returns { -1 oct, -2 oct, +1 oct (full-wave) } for one input sample
    std::array<float, 3> process (float x) noexcept
    {
        // isolate the fundamental (two one-pole lowpasses at ~350 Hz), a Schmitt trigger on it
        const float a = 1.0f - std::exp (-2.0f * 3.14159265f * 350.0f / fs);
        lp1 += a * (x - lp1);
        lp2 += a * (lp1 - lp2);
        const float level = std::abs (x);
        env = std::max (level, env * std::exp (-1.0f / (0.08f * fs)));
        const float th = 0.12f * env + 1.0e-4f;
        const bool prev = state;
        if (! state && lp2 > th) state = true;
        if (state && lp2 < -th) state = false;
        if (state && ! prev)
        {
            div2 = -div2;
            if (div2 > 0.0f) div4 = -div4;
        }
        // square waves smoothed a little (the analogue box's output filter), scaled by the envelope
        const float b = 1.0f - std::exp (-2.0f * 3.14159265f * 900.0f / fs);
        sq2 += b * (div2 - sq2);
        sq4 += b * (div4 - sq4);
        const float gate = juce::jlimit (0.0f, 1.0f, env * 40.0f - 0.05f);
        // +1 octave: full-wave rectified signal minus its DC
        const float rect = std::abs (x);
        hp += 0.002f * (rect - hp);
        return { sq2 * env * 0.8f * gate, sq4 * env * 0.7f * gate, (rect - hp) * 1.6f };
    }

private:
    float fs = 48000.0f, lp1 = 0, lp2 = 0, env = 0, hp = 0, sq2 = 0, sq4 = 0, last = 0;
    bool state = false;
    float div2 = 1.0f, div4 = 1.0f;
};

// ---------------------------------------------------------------------------
class Rotor
{
public:
    struct Settings
    {
        bool fast = false;
        float slowHz = 0.8f, fastHz = 6.7f; // horn speeds; the drum runs a little slower
        float riseSec = 1.2f;               // horn spin-up / down time; the drum takes ~4x longer
        float balance = 0.5f;               // 0 drum .. 1 horn
        float drive = 0.0f;                 // preamp grit
        float width = 0.85f;
        float depth = 1.0f;                 // Doppler / amplitude amount
        float mix = 1.0f;
    };

    void prepare (double sr)
    {
        fs = (float) sr;
        xoverA.setCutoff (800.0f, sr);
        xoverB.setCutoff (800.0f, sr);
        horn.allocate ((int) (0.006 * sr) + 16);
        reset();
    }
    void reset()
    {
        xoverA.reset(); xoverB.reset(); horn.clear();
        hornPh = 0.0f; drumPh = 0.25f; hornHz = 0.8f; drumHz = 0.68f;
    }

    void process (float* L, float* R, int n, const Settings& s, float amount = 1.0f) noexcept
    {
        const float hornT = s.fast ? s.fastHz : s.slowHz, drumT = hornT * 0.86f;
        const float hornA = timeCoef (juce::jmax (30.0f, s.riseSec * 1000.0f * 0.45f), fs);
        const float drumA = timeCoef (juce::jmax (120.0f, s.riseSec * 1000.0f * 1.9f), fs);
        const float hornG = 0.45f + s.balance * 1.1f, drumG = 1.55f - s.balance * 1.1f;
        const float dg = 1.0f + s.drive * 7.0f, dn = 1.0f / dg; // unity for quiet playing, grit when hit hard
        const float msToS = 0.001f * fs;
        for (int i = 0; i < n; ++i)
        {
            hornHz = hornT + hornA * (hornHz - hornT);
            drumHz = drumT + drumA * (drumHz - drumT);
            hornPh += hornHz / fs; if (hornPh >= 1.0f) hornPh -= 1.0f;
            drumPh += drumHz / fs; if (drumPh >= 1.0f) drumPh -= 1.0f;

            const float dryL = L[i], dryR = R[i];
            float x = softClip (0.5f * (dryL + dryR) * dg) * dn;
            const float low = xoverB.process (xoverA.process (x)), high = x - low;
            horn.push (high);
            const float hs = std::sin (6.2831853f * hornPh), hc = std::cos (6.2831853f * hornPh);
            const float d = s.depth;
            const float hL = horn.readCubic (2.0f + (1.4f + 0.9f * d * hs) * msToS) * (1.0f - 0.4f * d * (0.5f - 0.5f * hs));
            const float hR = horn.readCubic (2.0f + (1.4f + 0.9f * d * hc * s.width) * msToS) * (1.0f - 0.4f * d * (0.5f - 0.5f * hc * s.width));
            const float ds = std::sin (6.2831853f * drumPh), dc = std::cos (6.2831853f * drumPh);
            const float dL = low * (1.0f - 0.25f * d * (0.5f - 0.5f * ds));
            const float dR = low * (1.0f - 0.25f * d * (0.5f - 0.5f * dc * s.width));
            const float m = s.mix * amount;
            L[i] = dryL + ((hL * hornG + dL * drumG) - dryL) * m;
            R[i] = dryR + ((hR * hornG + dR * drumG) - dryR) * m;
        }
    }

private:
    float fs = 48000.0f, hornPh = 0, drumPh = 0.25f, hornHz = 0.8f, drumHz = 0.68f;
    OnePoleLP xoverA, xoverB;
    DelayBuffer horn;
};

} // namespace vfx::dsp
