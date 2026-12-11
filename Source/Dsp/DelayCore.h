#pragma once

#include "PedalDsp.h"

// DelayCore: one configurable stereo delay used by the delay pedals. A pedal maps its knobs to
// Settings: clean digital, BBD, tape (multi-head), lo-fi; ping-pong, dual times, modulation,
// diffusion and pitch in the loop, reverse, ducking, hold, a spring tank for tape echo units.
namespace vfx::dsp
{

class DelayCore
{
public:
    enum Character { digital, analog, tape, lofi };

    struct Head { float ratio = 1.0f, gain = 1.0f, pan = 0.0f; bool feedsBack = true; };

    struct Settings
    {
        float timeL = 300, timeR = 300;    // ms (heads scale these)
        float fbL = 0.4f, fbR = 0.4f;      // 0..1.1 (above 1 runs away, softly limited)
        bool pingpong = false;
        Character character = digital;
        float toneHz = 9000, lowCutHz = 60;
        float modDepthMs = 0, modRate = 0.5f;
        Lfo::Shape modShape = Lfo::sine;
        float wow = 0, flutter = 0, drive = 0, noise = 0;
        float grit = 0;                    // 0..1: sample / bit reduction in the loop
        float diffusion = 0;               // 0..1: allpass smear in the loop
        float bandHz = 0, bandQ = 0.7f;    // > 0: band-pass repeats (resonant)
        float pitchRatio = 0, pitchMix = 0;// pitch shifter in the loop
        float reverse = 0;                 // 0..1 wet through the reverser
        float duck = 0;                    // 0..1
        bool freeze = false;               // hold what is in the line
        float glideMs = 160;               // time smoothing: tape-style pitch bends
        std::vector<Head> heads;           // empty = one head at ratio 1
        float springMix = 0, springDecay = 2.0f; // tape echo units' spring reverb
        float mix = 0.35f, dry = 1.0f;     // wet gain, dry gain
        float width = 1.0f;
    };

    void prepare (double sampleRate, int /*maxBlock*/, float maxMs = 4000.0f)
    {
        sr = sampleRate;
        for (int c = 0; c < 2; ++c)
        {
            buf[(size_t) c].allocate ((int) (maxMs * 0.001 * sr) + 64);
            for (auto& ap : diff[(size_t) c]) ap.allocate ((int) (0.04 * sr));
            rev[(size_t) c].prepare (sr, 2000);
            pitch[(size_t) c].prepare (sr);
            time[(size_t) c].setTime (160.0f, sr);
        }
        spring.prepare (sr);
        duckEnv.set (5.0f, 220.0f, sr);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            buf[(size_t) c].clear();
            for (auto& ap : diff[(size_t) c]) ap.clear();
            rev[(size_t) c].reset(); pitch[(size_t) c].reset();
            lp[(size_t) c].reset(); hp[(size_t) c].reset(); bbd[(size_t) c].reset(); band[(size_t) c].reset();
            last[(size_t) c] = 0;
        }
        spring.reset();
        first = true;
    }

    void process (float* L, float* R, int n, const Settings& s, float inputGain = 1.0f) noexcept
    {
        configure (s);
        if (first)
        {
            time[0].snap (s.timeL); time[1].snap (s.timeR);
            first = false;
        }
        static const std::vector<Head> single { Head {} };
        const auto& heads = s.heads.empty() ? single : s.heads;
        float gainSum = 0.0f, fbGainSum = 0.0f;
        for (auto& h : heads) { gainSum += h.gain; if (h.feedsBack) fbGainSum += h.gain; }
        const float fbNorm = fbGainSum > 0.0f ? 1.0f / std::max (1.0f, fbGainSum) : 0.0f;
        const float maxD = (float) buf[0].capacity() - 8.0f;
        const float freezeIn = s.freeze ? 0.0f : 1.0f;

        for (int i = 0; i < n; ++i)
        {
            const float in[2] = { L[i] * inputGain, R[i] * inputGain };
            const float lfo = s.modDepthMs > 0.0f ? modLfo.tick (s.modShape, s.modRate, sr) : 0.0f;
            const float w = s.wow > 0.0f ? s.wow * (0.9f * wowLfo.tick (Lfo::smoothRandom, 0.7f, sr) + 0.6f * wowLfo2.tick (Lfo::sine, 0.31f, sr)) : 0.0f;
            const float fl = s.flutter > 0.0f ? s.flutter * flutLfo.tick (Lfo::sine, 6.7f, sr) : 0.0f;

            float wet[2] = { 0, 0 }, loop[2] = { 0, 0 };
            for (int c = 0; c < 2; ++c)
            {
                const float t = time[(size_t) c].next (c == 0 ? s.timeL : s.timeR);
                const float modMs = s.modDepthMs * (c == 0 ? lfo : -lfo) + t * (0.006f * w + 0.0009f * fl);
                for (auto& h : heads)
                {
                    const float d = std::clamp ((t * h.ratio + modMs) * 0.001f * (float) sr, 2.0f, maxD);
                    const float y = buf[(size_t) c].readCubic (d) * h.gain;
                    const float panG = c == 0 ? std::min (1.0f, 1.0f - h.pan) : std::min (1.0f, 1.0f + h.pan);
                    wet[c] += y * panG;
                    if (h.feedsBack) loop[c] += y;
                }
            }

            // feedback path colour
            for (int c = 0; c < 2; ++c)
            {
                float x = loop[c] * fbNorm;
                if (! s.freeze)
                {
                    x = hp[(size_t) c].highpass (lp[(size_t) c].lowpass (x));
                    if (s.character == analog) x = bbd[(size_t) c].lowpass (softClip (x * 1.15f) * 0.87f);
                    else if (s.character == tape) x = warmSat (x, 0.25f + s.drive);
                    else if (s.drive > 0.0f) x = warmSat (x, s.drive);
                    if (s.bandHz > 0.0f) x = band[(size_t) c].bandpass (x) * (1.0f + s.bandQ);
                    if (s.grit > 0.0f) x = crush[(size_t) c].process (x, 1.0f - 0.75f * s.grit, 14.0f - 7.0f * s.grit);
                    if (s.diffusion > 0.0f)
                        for (int k = 0; k < 3; ++k)
                            x = diff[(size_t) c][(size_t) k].process (x, 0.62f * s.diffusion, kDiff[k] * (c == 0 ? 1.0f : 1.11f) * 0.001f * (float) sr);
                    if (s.pitchMix > 0.0f && s.pitchRatio > 0.0f)
                        x = lerp (x, pitch[(size_t) c].process (x, s.pitchRatio), s.pitchMix);
                    if (s.noise > 0.0f) x += s.noise * 0.0015f * rng.next();
                }
                last[(size_t) c] = x;
            }

            const float fbA = s.freeze ? 1.0f : s.fbL, fbB = s.freeze ? 1.0f : s.fbR;
            float toL, toR;
            if (s.pingpong)
            {
                toL = 0.5f * (in[0] + in[1]) * freezeIn + last[1] * fbB;
                toR = last[0] * fbA;
            }
            else
            {
                toL = in[0] * freezeIn + last[0] * fbA;
                toR = in[1] * freezeIn + last[1] * fbB;
            }
            buf[0].push (s.freeze ? toL : softClip (toL));
            buf[1].push (s.freeze ? toR : softClip (toR));

            for (int c = 0; c < 2; ++c)
                if (s.reverse > 0.0f)
                    wet[c] = lerp (wet[c], rev[(size_t) c].process (wet[c], std::max (s.timeL, 80.0f) * (c == 0 ? 1.0f : 1.05f)), s.reverse);

            float g = s.mix / std::max (1.0f, 0.7f * gainSum);
            if (s.duck > 0.0f)
                g /= 1.0f + s.duck * 16.0f * duckEnv.process (0.5f * (std::abs (L[i]) + std::abs (R[i])) * inputGain);

            float a = wet[0] * g, b = wet[1] * g;
            const float m = 0.5f * (a + b), sd = 0.5f * (a - b) * s.width;
            a = m + sd; b = m - sd;

            if (s.springMix > 0.0f)
            {
                const float send = 0.5f * (in[0] + in[1]) + 0.5f * (a + b);
                a += spring.processChannel (0, send) * s.springMix;
                b += spring.processChannel (1, send) * s.springMix;
            }
            L[i] = L[i] * s.dry + a;
            R[i] = R[i] * s.dry + b;
        }
    }

private:
    void configure (const Settings& s) noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            lp[(size_t) c].set (s.toneHz, 0.6f, sr);
            hp[(size_t) c].set (s.lowCutHz, 0.6f, sr);
            // BBD: the longer the delay, the lower the clock and the darker the repeats
            const float t = c == 0 ? s.timeL : s.timeR;
            bbd[(size_t) c].set (std::clamp (5200.0f * std::pow (200.0f / std::max (20.0f, t), 0.35f), 1800.0f, 9000.0f), 0.55f, sr);
            if (s.bandHz > 0.0f) band[(size_t) c].set (s.bandHz, 0.7f + 6.0f * s.bandQ, sr);
            time[(size_t) c].setTime (s.glideMs, sr);
        }
        if (s.springMix > 0.0f) spring.set (s.springDecay, 4200.0f, 0.4f, 0.6f);
    }

    static constexpr float kDiff[3] = { 7.3f, 11.9f, 17.7f };
    double sr = 48000;
    std::array<DelayBuffer, 2> buf;
    std::array<std::array<TapAllpass, 3>, 2> diff;
    std::array<Reverser, 2> rev;
    std::array<PitchShifter, 2> pitch;
    std::array<Svf, 2> lp, hp, bbd, band;
    std::array<Crusher, 2> crush;
    std::array<Smooth, 2> time;
    std::array<float, 2> last {};
    SpringTank spring;
    Lfo modLfo, wowLfo, wowLfo2, flutLfo;
    Envelope duckEnv;
    Noise rng;
    bool first = true;
};

} // namespace vfx::dsp
