#pragma once

// Drive / distortion / fuzz core for the drive pedals. Our own implementation from the circuit topologies
// (no third-party code). Signal flow:
//
//   input high-pass  ->  [8x oversampled: stage 1 -> stage 2 -> clean blend]  ->  DC block -> post EQ -> gate -> level
//
// A stage is "filter, gain, clip": high-pass and low-pass before the gain (the coupling cap and the
// feedback cap of the op-amp stage), an optional peak (voicing), the clipping curve of the parts used
// (silicon / germanium diodes, LEDs, MOSFETs, op-amp rails, transistors) with its own threshold per
// polarity, and, for op-amp stages with the diodes in the feedback loop (Tube Screamer family), the
// clean signal added back: out = in + clip(gain * filtered(in)).
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>

namespace vfx::dsp
{

struct Biquad
{
    enum Type { off, lowpass, highpass, peak, lowShelf, highShelf, bandpass };
    // double: at 16x oversampling (768 kHz) low corner filters lose too much precision in float
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void set (Type t, float hz, float q, float db, double sr) noexcept
    {
        if (t == off) { b0 = 1; b1 = b2 = a1 = a2 = 0; return; }
        const double f = std::clamp ((double) hz, 10.0, 0.45 * sr);
        const double w = 6.283185307179586 * f / sr, cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw / (2.0 * std::max (0.1, (double) q));
        const double A = std::pow (10.0, db / 40.0);
        double B0, B1, B2, A0, A1, A2;
        switch (t)
        {
            case lowpass:  B0 = (1 - cw) * 0.5f; B1 = 1 - cw; B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case highpass: B0 = (1 + cw) * 0.5f; B1 = -(1 + cw); B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case bandpass: B0 = alpha; B1 = 0; B2 = -alpha; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case peak:     B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A; A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A; break;
            case lowShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
                A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s;
                break;
            }
            case highShelf:
            default:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
                A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s;
                break;
            }
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    void reset() noexcept { z1 = z2 = 0; }
    float process (float xf) noexcept
    {
        const double x = xf;
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

class DriveCore
{
public:
    // Clipping curves: knee sharpness of y = x / (1 + |x|^p)^(1/p) (scaled by the threshold),
    // or a tanh for tube-like / discrete transistor stages.
    enum class Clip { silicon, germanium, led, mosfet, opamp, transistor, none };

    struct Stage
    {
        bool on = false;
        float hpHz = 20.0f, lpHz = 20000.0f;     // before the gain (coupling cap / feedback cap)
        float peakHz = 0.0f, peakQ = 0.7f, peakDb = 0.0f;
        float gain = 1.0f;
        Clip clip = Clip::silicon;
        float thrPos = 0.5f, thrNeg = 0.5f;      // clipping level per polarity (1.0 = full scale)
        float bias = 0.0f;                       // DC offset into the clipper (asymmetry, fuzz bias)
        bool addClean = false;                   // op-amp with diodes in the feedback loop: in + clip(...)
        float outScale = 1.0f;
    };

    struct Settings
    {
        float inHpHz = 20.0f;
        std::array<Stage, 2> stages {};
        float cleanBlend = 0.0f;                 // clean (input-filtered) signal summed after the stages
        struct Eq { Biquad::Type type = Biquad::off; float hz = 1000, q = 0.7f, db = 0; };
        std::array<Eq, 4> post {};
        float gateThresh = 0.0f;                 // 0 = no gate; else level under which the output closes
        float level = 1.0f;
    };

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, (size_t) osStages, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        os->initProcessing ((size_t) maxBlock);
        reset();
    }

    void reset()
    {
        if (os) os->reset();
        for (auto& c : chans) c = {};
        gateEnv = 0.0f; gateGain = 1.0f;
    }

    void process (float* L, float* R, int n, const Settings& s) noexcept
    {
        const double osr = sr * (double) (1 << osStages);
        for (auto& c : chans)
        {
            c.inHp.set (Biquad::highpass, s.inHpHz, 0.707f, 0, sr);
            for (size_t k = 0; k < 2; ++k)
            {
                const auto& st = s.stages[k];
                c.hp[k].set (Biquad::highpass, st.hpHz, 0.6f, 0, osr);
                c.lp[k].set (Biquad::lowpass, st.lpHz, 0.6f, 0, osr);
                c.pk[k].set (st.peakDb != 0.0f && st.peakHz > 0.0f ? Biquad::peak : Biquad::off, st.peakHz, st.peakQ, st.peakDb, osr);
            }
            for (size_t k = 0; k < 4; ++k)
                c.post[k].set (s.post[k].type, s.post[k].hz, s.post[k].q, s.post[k].db, sr);
        }

        // input filter at the base rate, keep a copy of the input level for the gate
        float* ch[2] = { L, R };
        float peakIn = 0.0f;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                peakIn = std::max (peakIn, std::abs (ch[c][i]));
                ch[c][i] = chans[(size_t) c].inHp.process (ch[c][i]);
            }

        juce::dsp::AudioBlock<float> block (ch, 2, (size_t) n);
        auto up = os->processSamplesUp (block);
        const int un = (int) up.getNumSamples();
        for (int c = 0; c < 2; ++c)
        {
            auto& st = chans[(size_t) c];
            float* x = up.getChannelPointer ((size_t) c);
            for (int i = 0; i < un; ++i)
            {
                const float clean = x[i];
                float v = clean;
                for (size_t k = 0; k < 2; ++k)
                {
                    const auto& sg = s.stages[k];
                    if (! sg.on) continue;
                    float p = st.lp[k].process (st.hp[k].process (v));
                    p = st.pk[k].process (p);
                    const float clipped = shape (p * sg.gain + sg.bias, sg.clip, sg.thrPos, sg.thrNeg) - shape (sg.bias, sg.clip, sg.thrPos, sg.thrNeg);
                    v = (sg.addClean ? v + clipped : clipped) * sg.outScale;
                }
                x[i] = v + clean * s.cleanBlend;
            }
        }
        os->processSamplesDown (block);

        // gate: follows the input, closes smoothly below the threshold
        const float blockSec = (float) n / (float) sr;
        gateEnv = std::max (peakIn, gateEnv * std::exp (-blockSec / 0.08f));
        const float gTarget = s.gateThresh <= 0.0f ? 1.0f : juce::jlimit (0.0f, 1.0f, (gateEnv - s.gateThresh * 0.5f) / (s.gateThresh * 0.5f));

        for (int c = 0; c < 2; ++c)
        {
            auto& st = chans[(size_t) c];
            float g = gateGain;
            for (int i = 0; i < n; ++i)
            {
                float y = ch[c][i];
                // DC blocker (asymmetric clipping leaves an offset)
                const float dc = y - st.dcX + 0.9995f * st.dcY;
                st.dcX = y; st.dcY = dc; y = dc;
                for (auto& f : st.post) y = f.process (y);
                g += 0.002f * (gTarget - g);
                ch[c][i] = y * s.level * g;
            }
            if (c == 1) gateGain = g;
        }
    }

    static float shape (float x, Clip c, float thrP, float thrN) noexcept
    {
        if (c == Clip::none) return x;
        const float t = x >= 0.0f ? thrP : thrN;
        const float u = x / t;
        // Smooth (analytic) knees only: |u|^p with a fractional p has a kink in its higher derivatives
        // at zero, which sprays harmonics far above the oversampled band (measured as aliasing).
        // Even powers of u keep the curve smooth: u / (1 + u^p)^(1/p) with p = 2, 4, 6, or tanh.
        switch (c)
        {
            case Clip::transistor:
            case Clip::silicon:   return std::tanh (u) * t;                          // between p=2 and p=4
            case Clip::germanium:
            case Clip::mosfet:    return u / std::sqrt (1.0f + u * u) * t;            // the softest knee
            case Clip::led:       { const float u2 = u * u; return u / std::sqrt (std::sqrt (1.0f + u2 * u2)) * t; }
            case Clip::opamp:     { const float u2 = u * u; return u / std::cbrt (std::sqrt (1.0f + u2 * u2 * u2)) * t; }
            default:              return std::tanh (u) * t;
        }
    }

    int latency() const { return os ? (int) os->getLatencyInSamples() : 0; }

private:
    struct Chan
    {
        Biquad inHp;
        std::array<Biquad, 2> hp, lp, pk;
        std::array<Biquad, 4> post;
        float dcX = 0, dcY = 0;
    };
    double sr = 48000.0;
    static constexpr int osStages = 4; // 16x: heavy clipping stays clean (measured, see PedalTest alias)
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    std::array<Chan, 2> chans;
    float gateEnv = 0, gateGain = 1;
};

} // namespace vfx::dsp
