#pragma once

#include "DspUtils.h"
#include "FdnReverb.h"

#include <array>
#include <cstdint>

// Building blocks shared by the pedal engines (Source/Pedals): LFOs, filters, spring and plate tanks,
// tape / BBD delay lines, reverse buffers, envelope followers and small character stages.
namespace vfx::dsp
{

constexpr float kPi = 3.14159265358979f;

inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }
inline float clamp01 (float x) noexcept { return std::clamp (x, 0.0f, 1.0f); }
// Exponential knob mapping: t in 0..1 -> lo..hi
inline float expMap (float t, float lo, float hi) noexcept { return lo * std::pow (hi / lo, clamp01 (t)); }

// Fast pseudo random, -1..1
struct Noise
{
    uint32_t s = 22222;
    float next() noexcept { s = s * 1664525u + 1013904223u; return (float) (int32_t) s * (1.0f / 2147483648.0f); }
    float uni() noexcept { return 0.5f * (next() + 1.0f); }
};

// One-pole parameter smoother.
struct Smooth
{
    float v = 0.0f, a = 0.999f;
    void setTime (float ms, double sr) noexcept { a = timeCoef (ms, sr); }
    void snap (float x) noexcept { v = x; }
    float next (float target) noexcept { v = target + a * (v - target); return v; }
};

// LFO with several wave shapes; phase 0..1.
struct Lfo
{
    enum Shape { sine, triangle, square, saw, rampDown, random, smoothRandom };
    float phase = 0.0f, held = 0.0f, prevHeld = 0.0f;
    Noise rng;

    float advance (float hz, double sr) noexcept
    {
        phase += hz / (float) sr;
        bool wrapped = false;
        while (phase >= 1.0f) { phase -= 1.0f; wrapped = true; }
        if (wrapped) { prevHeld = held; held = rng.next(); }
        return phase;
    }

    // -1..1
    float value (Shape s, float ph) const noexcept
    {
        switch (s)
        {
            case sine:      return std::sin (kTwoPi * ph);
            case triangle:  return 1.0f - 4.0f * std::abs (ph - 0.5f) ;
            case square:    return ph < 0.5f ? 1.0f : -1.0f;
            case saw:       return 2.0f * ph - 1.0f;
            case rampDown:  return 1.0f - 2.0f * ph;
            case random:    return held;
            case smoothRandom: { const float t = ph * ph * (3.0f - 2.0f * ph); return prevHeld + (held - prevHeld) * t; }
        }
        return 0.0f;
    }

    float tick (Shape s, float hz, double sr, float offset = 0.0f) noexcept
    {
        advance (hz, sr);
        float ph = phase + offset;
        ph -= std::floor (ph);
        return value (s, ph);
    }
};

// Topology-preserving state variable filter (Simper). Outputs lp/bp/hp at once.
struct Svf
{
    float g = 0.1f, k = 1.4f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    float lp = 0, bp = 0, hp = 0;

    void set (float hz, float q, double sr) noexcept
    {
        hz = std::clamp (hz, 10.0f, 0.47f * (float) sr);
        g = std::tan (kPi * hz / (float) sr);
        k = 1.0f / std::max (0.05f, q);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void process (float x) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    float lowpass (float x) noexcept  { process (x); return lp; }
    float highpass (float x) noexcept { process (x); return hp; }
    float bandpass (float x) noexcept { process (x); return bp; }
    void reset() noexcept { ic1 = ic2 = 0; }
};

// Tilt EQ around ~800 Hz: t = -1 dark .. +1 bright (about +-9 dB at the extremes).
struct Tilt
{
    OnePoleLP lp;
    float lowG = 1, highG = 1;
    void set (float t, double sr) noexcept
    {
        lp.setCutoff (800.0f, sr);
        const float db = 9.0f * std::clamp (t, -1.0f, 1.0f);
        lowG = dbToGain (-db * 0.5f);
        highG = dbToGain (db * 0.5f);
    }
    float process (float x) noexcept { const float l = lp.process (x); return l * lowG + (x - l) * highG; }
    void reset() noexcept { lp.reset(); }
};

// Peak envelope follower, 0..~1
struct Envelope
{
    float env = 0.0f, att = 0.0f, rel = 0.0f;
    void set (float attackMs, float releaseMs, double sr) noexcept { att = timeCoef (attackMs, sr); rel = timeCoef (releaseMs, sr); }
    float process (float x) noexcept
    {
        const float a = std::abs (x);
        env = a > env ? a + att * (env - a) : a + rel * (env - a);
        return env;
    }
};

// Asymmetric soft saturation used for tape / tube colour.
inline float warmSat (float x, float drive) noexcept
{
    const float d = 1.0f + drive * 6.0f;
    return softClip ((x + 0.08f * drive) * d) / std::sqrt (d) - softClip (0.08f * drive * d) / std::sqrt (d);
}

// Sample-rate and bit reduction.
struct Crusher
{
    float held = 0, counter = 0;
    float process (float x, float rateRatio, float bits) noexcept
    {
        counter += rateRatio;
        if (counter >= 1.0f) { counter -= std::floor (counter); held = x; }
        const float q = std::pow (2.0f, bits - 1.0f);
        return std::round (held * q) / q;
    }
};

// ---------------------------------------------------------------------------
// Allpass with readable taps (needed by the plate outputs).
class TapAllpass
{
public:
    void allocate (int maxDelay) { buf.allocate (maxDelay + 8); }
    void clear() { buf.clear(); }
    float process (float x, float g, float delay) noexcept
    {
        const float delayed = delay < 1.0f ? buf.readInt (1) : buf.readLinear (delay);
        const float w = x + g * delayed;
        buf.push (w);
        return delayed - g * w;
    }
    float tap (int d) const noexcept { return buf.readInt (std::max (1, d)); }

private:
    DelayBuffer buf;
};

// Dattorro plate (1997), scaled from the 29761 Hz reference.
class PlateTank
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        k = (float) (sr / 29761.0);
        for (int i = 0; i < 4; ++i) inAp[(size_t) i].allocate ((int) (kIn[i] * k * 2) + 8);
        apA.allocate ((int) ((672 + 40) * k * 2)); apB.allocate ((int) ((908 + 40) * k * 2));
        apA2.allocate ((int) (1800 * k * 2)); apB2.allocate ((int) (2656 * k * 2));
        dA.allocate ((int) (4453 * k * 2)); dA2.allocate ((int) (3720 * k * 2));
        dB.allocate ((int) (4217 * k * 2)); dB2.allocate ((int) (3163 * k * 2));
        reset();
    }
    void reset()
    {
        for (auto& a : inAp) a.clear();
        apA.clear(); apB.clear(); apA2.clear(); apB2.clear();
        dA.clear(); dA2.clear(); dB.clear(); dB2.clear();
        bw.reset(); dampA.reset(); dampB.reset();
        lfo = {};
        fbA = fbB = 0.0f;
    }

    // decay 0..0.99 (loop gain), damping Hz, size 0.5..2 scales the tank, mod 0..1, diffusion 0..1
    void set (float loopGain, float dampHz, float size01, float mod01, float diffusion01) noexcept
    {
        decay = std::clamp (loopGain, 0.0f, 0.9995f);
        dampA.setCutoff (dampHz, sr); dampB.setCutoff (dampHz, sr);
        bw.setCutoff (std::min (16000.0f, dampHz * 1.6f), sr);
        sz = 0.6f + 0.8f * clamp01 (size01);
        mod = mod01;
        diff = diffusion01;
    }

    void processSample (float in, float& outL, float& outR) noexcept
    {
        const float s = k * sz;
        float x = bw.process (in);
        const float g1 = 0.55f + 0.2f * diff, g2 = 0.45f + 0.18f * diff;
        x = inAp[0].process (x, g1, kIn[0] * k);
        x = inAp[1].process (x, g1, kIn[1] * k);
        x = inAp[2].process (x, g2, kIn[2] * k);
        x = inAp[3].process (x, g2, kIn[3] * k);

        const float m = mod * 14.0f * k;
        const float l1 = lfo.tick (Lfo::sine, 0.9f, sr), l2 = lfo.value (Lfo::sine, std::fmod (lfo.phase + 0.25f, 1.0f));
        const float dd1 = 0.5f + 0.2f * diff;

        float a = x + fbB;
        a = apA.process (a, -dd1, 672 * s + m * l1);
        dA.push (a);
        a = dampA.process (dA.readLinear (4453 * s)) * decay;
        a = apA2.process (a, 0.5f, 1800 * s);
        dA2.push (a);
        const float toB = dA2.readLinear (3720 * s) * decay;

        float b = x + fbA;
        b = apB.process (b, -dd1, 908 * s + m * l2);
        dB.push (b);
        b = dampB.process (dB.readLinear (4217 * s)) * decay;
        b = apB2.process (b, 0.5f, 2656 * s);
        dB2.push (b);
        const float toA = dB2.readLinear (3163 * s) * decay;

        fbA = toB; // left tank output feeds the right tank and vice versa
        fbB = toA;

        auto t = [s] (float v) { return std::max (1, (int) (v * s)); };
        outL = 0.6f * (dB.readInt (t (266)) + dB.readInt (t (2974)) - apB2.tap (t (1913)) + dB2.readInt (t (1996))
                       - dA.readInt (t (1990)) - apA2.tap (t (187)) - dA2.readInt (t (1066)));
        outR = 0.6f * (dA.readInt (t (353)) + dA.readInt (t (3627)) - apA2.tap (t (1228)) + dA2.readInt (t (2673))
                       - dB.readInt (t (2111)) - apB2.tap (t (335)) - dB2.readInt (t (121)));
    }

private:
    static constexpr float kIn[4] = { 142, 107, 379, 277 };
    double sr = 48000;
    float k = 1.6f, sz = 1.0f, decay = 0.5f, mod = 0.3f, diff = 0.7f, fbA = 0, fbB = 0;
    std::array<TapAllpass, 4> inAp;
    TapAllpass apA, apB, apA2, apB2;
    DelayBuffer dA, dA2, dB, dB2;
    OnePoleLP bw, dampA, dampB;
    Lfo lfo;
};

// Spring tank: a delay loop around a cascade of stretched first-order allpasses (dispersion = the
// "boing" chirp), band-limited like a real 2-3 spring Accutronics tank. Two tanks for stereo.
class SpringTank
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int c = 0; c < 2; ++c)
        {
            loop[(size_t) c].allocate ((int) (0.12 * sr));
            for (auto& ap : aps[(size_t) c]) ap.allocate (8);
        }
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            loop[(size_t) c].clear();
            for (auto& ap : aps[(size_t) c]) ap.clear();
            lp[(size_t) c].reset(); hp[(size_t) c].reset(); fb[(size_t) c] = 0;
        }
    }

    // decaySeconds, tone Hz (upper band edge), tension 0..1 (shorter, brighter chirp), drip 0..1
    void set (float decaySeconds, float toneHz, float tension, float drip01) noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            const float ms = (c == 0 ? 33.0f : 41.0f) * (1.15f - 0.35f * tension);
            len[(size_t) c] = ms * 0.001f * (float) sr;
            gain[(size_t) c] = std::pow (10.0f, -3.0f * (ms * 0.001f) / std::max (0.2f, decaySeconds));
            lp[(size_t) c].set (toneHz, 0.6f, sr);
            hp[(size_t) c].set (180.0f + 140.0f * tension, 0.6f, sr);
        }
        apCoef = 0.55f + 0.2f * drip01;
        stretch = (int) std::round (2.0 * sr / 48000.0) + (drip01 > 0.6f ? 1 : 0);
    }

    float processChannel (int c, float in) noexcept
    {
        auto& L = loop[(size_t) c];
        float y = L.readLinear (len[(size_t) c]);
        for (auto& ap : aps[(size_t) c])
            y = ap.process (y, apCoef, (float) stretch);
        y = hp[(size_t) c].highpass (lp[(size_t) c].lowpass (y));
        L.push (softClip (in + y * gain[(size_t) c]));
        return y;
    }

private:
    double sr = 48000;
    std::array<DelayBuffer, 2> loop;
    std::array<std::array<TapAllpass, 10>, 2> aps;
    std::array<Svf, 2> lp, hp;
    std::array<float, 2> len {}, gain {}, fb {};
    float apCoef = 0.6f;
    int stretch = 2;
};

// Modulated delay line with saturation and filtering in the feedback loop: tape echo, BBD and
// clean digital flavours depending on the settings.
class EchoLine
{
public:
    void prepare (double sampleRate, float maxMs)
    {
        sr = sampleRate;
        buf.allocate ((int) (maxMs * 0.001f * sr) + 16);
        timeSmooth.setTime (120.0f, sr);
        reset();
    }
    void reset() { buf.clear(); lp.reset(); hp.reset(); fbSample = 0; timeSmooth.snap (curMs); }

    struct Settings
    {
        float timeMs = 300, feedback = 0.4f, toneHz = 6000, lowCutHz = 80;
        float wow = 0, flutter = 0, drive = 0, glide = 120; // glide: time smoothing ms (pitch bends on time changes)
        float noise = 0;
    };

    void set (const Settings& s) noexcept
    {
        st = s;
        lp.set (s.toneHz, 0.65f, sr);
        hp.set (s.lowCutHz, 0.6f, sr);
        timeSmooth.setTime (s.glide, sr);
    }

    // returns the delayed signal (wet only)
    float process (float in) noexcept
    {
        curMs = timeSmooth.next (st.timeMs);
        const float w = st.wow * 0.012f * curMs * lfoW.tick (Lfo::smoothRandom, 0.6f, sr) + st.wow * 0.006f * curMs * lfoW2.tick (Lfo::sine, 0.33f, sr);
        const float f = st.flutter * 0.0012f * curMs * lfoF.tick (Lfo::sine, 7.1f, sr);
        const float d = std::max (2.0f, (curMs + w + f) * 0.001f * (float) sr);
        float y = buf.readCubic (d);
        y = hp.highpass (lp.lowpass (y));
        float fbIn = in + y * st.feedback;
        if (st.drive > 0.0f) fbIn = warmSat (fbIn, st.drive);
        else fbIn = softClip (fbIn);
        if (st.noise > 0.0f) fbIn += st.noise * 0.002f * rng.next();
        buf.push (fbIn);
        return y;
    }

    float currentMs() const noexcept { return curMs; }

private:
    double sr = 48000;
    DelayBuffer buf;
    Svf lp, hp;
    Settings st;
    Smooth timeSmooth;
    float curMs = 300, fbSample = 0;
    Lfo lfoW, lfoW2, lfoF;
    Noise rng;
};

// Reverse playback of a signal in windows of `windowMs`, two crossfaded heads.
class Reverser
{
public:
    void prepare (double sampleRate, float maxMs)
    {
        sr = sampleRate;
        buf.allocate ((int) (maxMs * 0.002f * sr) + 16);
        reset();
    }
    void reset() { buf.clear(); pos = 0; }
    float process (float x, float windowMs) noexcept
    {
        buf.push (x);
        const float W = std::max (64.0f, windowMs * 0.001f * (float) sr);
        pos += 1.0f;
        if (pos >= W) pos -= W;
        float out = 0.0f;
        for (int h = 0; h < 2; ++h)
        {
            float ph = pos + (float) h * W * 0.5f;
            if (ph >= W) ph -= W;
            // delay grows 2 samples per sample -> plays backwards at normal speed
            const float d = 2.0f * ph + 2.0f;
            const float env = std::sin (kPi * ph / W);
            out += buf.readLinear (std::min (d, (float) buf.capacity() - 4.0f)) * env * env;
        }
        return out;
    }

private:
    double sr = 48000;
    DelayBuffer buf;
    float pos = 0;
};

// Short modulated delay mixed with its input: chorus / flanger / vibrato voice.
class ModDelay
{
public:
    void prepare (double sampleRate) { sr = sampleRate; buf.allocate ((int) (0.06 * sr) + 8); }
    void reset() { buf.clear(); fb = 0; }
    // returns the delayed (wet) signal; centreMs +- depthMs swing
    float process (float x, float centreMs, float depthMs, float lfoValue, float feedback = 0.0f) noexcept
    {
        const float d = std::max (1.0f, (centreMs + depthMs * lfoValue) * 0.001f * (float) sr);
        const float y = buf.readCubic (d);
        buf.push (x + softClip (y * feedback));
        return y;
    }

private:
    double sr = 48000;
    DelayBuffer buf;
    float fb = 0;
};

// ---------------------------------------------------------------------------
// ReverbCore: one configurable reverb used by the reverb pedals. A pedal maps its knobs to Settings.
class ReverbCore
{
public:
    enum Algo { room, hall, church, plate, spring, mod, tile, lofi, ambient, cave };

    struct Settings
    {
        Algo algo = hall;
        float decay = 2.5f;       // seconds (T60)
        float size = 0.5f;        // 0..1
        float predelayMs = 10;
        float dampHz = 7000;      // high damping inside the tank
        float toneHz = 12000;     // post low pass on the wet
        float lowCutHz = 100;     // wet high pass
        float mod = 0.2f, diffusion = 0.7f;
        float shimmer = 0;        // amount of pitch-shifted feedback, 0..1
        float shimmerRatio = 2.0f, shimmerRatio2 = 0.0f; // second voice ratio (0 = off)
        float flerb = 0;          // flanged wet, 0..1
        float chorus = 0;         // chorused wet, 0..1
        float lofi = 0;           // crush + band limit, 0..1
        float reverse = 0;        // 0..1 wet through the reverser
        float reverseMs = 600;
        float swell = 0;          // auto-swell of the input, 0..1 (time ~ 50..1500 ms)
        float duck = 0;           // wet ducks under the input, 0..1
        float gate = 0;           // gated tail: threshold 0..1
        float preDrive = 0;       // drive into the tank, 0..1
        float echoMs = 0, echoFb = 0, echoMix = 0; // delay before the reverb (+Delay modes)
        bool freeze = false;
        float mix = 0.3f;         // dry/wet law: dry = dryLevel, wet = mix * wetLevel
        float dryLevel = 1.0f, wetLevel = 1.0f;
        bool killDry = false;
        float spread = 1.0f;      // stereo width of the wet
    };

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        fdn.prepare (sr);
        plateT.prepare (sr);
        springT.prepare (sr);
        for (auto& p : pitch) p.prepare (sr);
        for (auto& p : pitch2) p.prepare (sr);
        for (auto& f : flg) f.prepare (sr);
        for (auto& r : rev) r.prepare (sr, 1500);
        pre.allocate ((int) (0.5 * sr) + 8);
        echo[0].prepare (sr, 1200); echo[1].prepare (sr, 1200);
        for (auto* v : { &inL, &inR, &wetL, &wetR, &fbL, &fbR })
            v->assign ((size_t) maxBlock, 0.0f);
        envIn.set (1.0f, 120.0f, sr);
        envSlow.set (40.0f, 400.0f, sr);
        duckEnv.set (5.0f, 250.0f, sr);
        gateEnv.set (2.0f, 60.0f, sr);
        wetGain.setTime (25.0f, sr);
        reset();
    }

    void reset()
    {
        fdn.reset(); plateT.reset(); springT.reset();
        for (auto& p : pitch) p.reset();
        for (auto& p : pitch2) p.reset();
        for (auto& f : flg) f.reset();
        for (auto& r : rev) r.reset();
        pre.clear(); echo[0].reset(); echo[1].reset();
        for (auto* v : { &fbL, &fbR }) std::fill (v->begin(), v->end(), 0.0f);
        for (auto& f : post) f.reset();
        for (auto& f : postHp) f.reset();
        for (auto& f : lofiBp) f.reset();
        swellGain = 1.0f;
        gateOpen = 0.0f;
    }

    // Processes in place. inputGain < 1 feeds less into the tank (0 = tails only, the dry still passes).
    void process (float* L, float* R, int n, const Settings& s, float inputGain = 1.0f) noexcept
    {
        n = std::min (n, (int) inL.size());
        configure (s);

        const float swellMs = 50.0f + 1450.0f * s.swell;
        const float swellInc = 1.0f / (swellMs * 0.001f * (float) sr);
        const float preSamples = std::clamp (s.predelayMs, 0.0f, 480.0f) * 0.001f * (float) sr;

        // ---- input stage
        for (int i = 0; i < n; ++i)
        {
            float x = 0.5f * (L[i] + R[i]) * inputGain;
            if (s.freeze) x = 0.0f;
            if (s.swell > 0.0f)
            {
                const float e = envIn.process (x), slow = envSlow.process (x);
                if (e > 0.015f && e > slow * 2.2f) swellGain = 0.0f; // new note: start the swell
                swellGain = std::min (1.0f, swellGain + swellInc);
                x *= swellGain * swellGain;
            }
            if (s.preDrive > 0.0f) x = warmSat (x, s.preDrive);
            pre.push (x);
            float y = preSamples < 1.0f ? x : pre.readLinear (preSamples);
            float yl = y, yr = y;
            if (s.echoMix > 0.0f)
            {
                yl = y + s.echoMix * echo[0].process (y);
                yr = y + s.echoMix * echo[1].process (y);
            }
            // pitch shifted feedback from the previous block (shimmer)
            inL[(size_t) i] = yl + fbL[(size_t) i];
            inR[(size_t) i] = yr + fbR[(size_t) i];
        }

        // ---- tank
        switch (s.algo)
        {
            case plate:
                for (int i = 0; i < n; ++i)
                    plateT.processSample (0.5f * (inL[(size_t) i] + inR[(size_t) i]), wetL[(size_t) i], wetR[(size_t) i]);
                break;
            case spring:
                for (int i = 0; i < n; ++i)
                {
                    wetL[(size_t) i] = springT.processChannel (0, inL[(size_t) i]) * 0.9f;
                    wetR[(size_t) i] = springT.processChannel (1, inR[(size_t) i]) * 0.9f;
                }
                break;
            default:
                fdn.process (inL.data(), inR.data(), wetL.data(), wetR.data(), n);
                break;
        }

        // ---- shimmer feedback for the next block
        const float shim = s.shimmer * 0.62f;
        for (int i = 0; i < n; ++i)
        {
            float a = 0, b = 0;
            if (shim > 0.0f)
            {
                a = pitch[0].process (wetL[(size_t) i], s.shimmerRatio);
                b = pitch[1].process (wetR[(size_t) i], s.shimmerRatio);
                if (s.shimmerRatio2 > 0.0f)
                {
                    a = 0.6f * a + 0.6f * pitch2[0].process (wetL[(size_t) i], s.shimmerRatio2);
                    b = 0.6f * b + 0.6f * pitch2[1].process (wetR[(size_t) i], s.shimmerRatio2);
                }
            }
            fbL[(size_t) i] = softClip (a * shim);
            fbR[(size_t) i] = softClip (b * shim);
        }

        // ---- wet colour
        for (int i = 0; i < n; ++i)
        {
            float a = wetL[(size_t) i], b = wetR[(size_t) i];
            if (s.flerb > 0.0f || s.chorus > 0.0f)
            {
                const float lv = flLfo.tick (Lfo::triangle, s.flerb > 0 ? 0.18f : 0.8f, sr);
                if (s.flerb > 0.0f)
                {
                    a = lerp (a, 0.7f * (a + flg[0].process (a, 2.6f, 2.2f, lv, 0.55f)), s.flerb);
                    b = lerp (b, 0.7f * (b + flg[1].process (b, 2.6f, 2.2f, -lv, 0.55f)), s.flerb);
                }
                else
                {
                    a = lerp (a, flg[0].process (a, 9.0f, 3.0f, lv), s.chorus * 0.5f);
                    b = lerp (b, flg[1].process (b, 11.0f, 3.0f, -lv), s.chorus * 0.5f);
                }
            }
            if (s.reverse > 0.0f)
            {
                a = lerp (a, rev[0].process (a, s.reverseMs), s.reverse);
                b = lerp (b, rev[1].process (b, s.reverseMs * 1.07f), s.reverse);
            }
            if (s.lofi > 0.0f)
            {
                const float ratio = 1.0f - 0.82f * s.lofi, bits = 12.0f - 6.0f * s.lofi;
                a = lofiBp[0].bandpass (crush[0].process (a, ratio, bits)) * 1.6f;
                b = lofiBp[1].bandpass (crush[1].process (b, ratio, bits)) * 1.6f;
            }
            a = postHp[0].highpass (post[0].lowpass (a));
            b = postHp[1].highpass (post[1].lowpass (b));

            // width
            const float m = 0.5f * (a + b), sd = 0.5f * (a - b) * s.spread;
            a = m + sd; b = m - sd;

            float g = wetGain.next (s.mix * s.wetLevel);
            const float dryIn = 0.5f * (std::abs (L[i]) + std::abs (R[i]));
            if (s.duck > 0.0f)
                g *= 1.0f / (1.0f + s.duck * 14.0f * duckEnv.process (dryIn));
            if (s.gate > 0.0f)
            {
                const float e = gateEnv.process (dryIn);
                const float target = e > 0.02f * s.gate ? 1.0f : 0.0f;
                gateOpen += (target - gateOpen) * (target > gateOpen ? 0.02f : 0.0009f);
                g *= gateOpen;
            }
            const float dry = s.killDry ? 0.0f : s.dryLevel;
            L[i] = L[i] * dry + a * g;
            R[i] = R[i] * dry + b * g;
        }
    }

private:
    void configure (const Settings& s) noexcept
    {
        float size = s.size, diff = s.diffusion, modAmt = s.mod, lowCut = s.lowCutHz;
        switch (s.algo)
        {
            case room:   size = 0.12f + 0.25f * size; break;
            case hall:   size = 0.45f + 0.4f * size; break;
            case church: size = 0.8f + 0.2f * size; diff = std::max (diff, 0.8f); break;
            case mod:    size = 0.4f + 0.4f * size; modAmt = std::max (modAmt, 0.75f); break;
            case tile:   size = 0.08f + 0.15f * size; diff = std::min (diff, 0.35f); break;
            case lofi:   size = 0.3f + 0.3f * size; break;
            case ambient:size = 0.6f + 0.4f * size; modAmt = std::max (modAmt, 0.5f); diff = 1.0f; break;
            case cave:   size = 0.9f + 0.1f * size; diff = 0.4f; break;
            default: break;
        }
        const float decay = s.freeze ? 120.0f : s.decay;
        if (s.algo == plate)
        {
            // loop gain for the requested T60 with a ~ 0.2 s round trip
            const float loopSec = 0.13f * (0.6f + 0.8f * s.size);
            plateT.set (s.freeze ? 0.9995f : std::pow (10.0f, -3.0f * loopSec / std::max (0.2f, decay)), s.dampHz, s.size, modAmt, diff);
        }
        else if (s.algo == spring)
            springT.set (s.freeze ? 60.0f : decay, s.dampHz, s.size, diff);
        else
            fdn.setParameters (decay, size, 0.0f, s.dampHz, modAmt, 20.0f, diff);

        for (auto& f : post) f.set (s.toneHz, 0.6f, sr);
        for (auto& f : postHp) f.set (lowCut, 0.6f, sr);
        for (auto& f : lofiBp) f.set (1400.0f, 0.5f, sr);
        EchoLine::Settings es;
        es.timeMs = std::max (20.0f, s.echoMs); es.feedback = s.echoFb; es.toneHz = 4500; es.lowCutHz = 120;
        echo[0].set (es);
        es.timeMs *= 1.5f;
        echo[1].set (es);
    }

    double sr = 48000;
    FdnReverb fdn;
    PlateTank plateT;
    SpringTank springT;
    std::array<PitchShifter, 2> pitch, pitch2;
    std::array<ModDelay, 2> flg;
    std::array<Reverser, 2> rev;
    std::array<Crusher, 2> crush;
    std::array<Svf, 2> post, postHp, lofiBp;
    EchoLine echo[2];
    DelayBuffer pre;
    Lfo flLfo;
    Envelope envIn, envSlow, duckEnv, gateEnv;
    Smooth wetGain;
    std::vector<float> inL, inR, wetL, wetR, fbL, fbR;
    float swellGain = 1.0f, gateOpen = 0.0f;
};

} // namespace vfx::dsp
