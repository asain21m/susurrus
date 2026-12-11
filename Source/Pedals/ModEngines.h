#pragma once
// Shared engines of the modulation / pitch pedals (batches 2 and 3):
//  MultiModEngine - one modulation effect at a time picked by type (the multi-mod units),
//  RotaryEngine, PitchEngine (up to four shifted voices or the analogue divider).
#include "PedalBlock.h"
#include "../Dsp/ModCore.h"
#include "../Dsp/PitchCore.h"
#include "../Dsp/PitchDetector.h"

namespace vfx::pedals::modeng
{
using vfx::dsp::ModCore;
using MType = ModCore::Type;
using vfx::dsp::expMap;
using vfx::dsp::lerp;
using vfx::dsp::Lfo;
using vfx::ui::PitchDetector;

inline float semis (float st) { return std::pow (2.0f, st / 12.0f); }

// ===========================================================================
// Multi-modulation engine (the 200 / 500 units): one effect at a time, picked by type.
enum MM { mmChorus, mmFlanger, mmPhaser, mmVibrato, mmDimension, mmTremolo, mmPan, mmRotary, mmUniV, mmRing,
          mmSlowGear, mmOvertone, mmStepPhaser, mmHarmTrem, mmDetune, mmFilter,
          mmFormant, mmPatternTrem, mmDestroyer, mmQuadrature, mmTzf, mmPitchShift, mmCount };
inline const juce::StringArray mmNames { "Chorus", "Flanger", "Phaser", "Vibrato", "Dimension", "Tremolo", "Pan", "Rotary",
                                  "Uni-V", "Ring Mod", "Slow Gear", "Overtone", "Step Phaser", "Harmonic Trem", "Detune", "Filter",
                                  "Formant", "Pattern Trem", "Destroyer", "Quadrature", "Thru-Zero", "Pitch Shift" };

// What the A / B / C knobs do per type (face labels; "-" = not used in that type)
inline juce::String mmKnobLabel (int type, int which)
{
    static const char* lab[mmCount][3] = {
        { "VOICES", "TONE", "MIX" },   // chorus
        { "RES", "TONE", "MIX" },      // flanger
        { "RES", "TONE", "MIX" },      // phaser
        { "BBD", "TONE", "-" },        // vibrato
        { "-", "TONE", "MIX" },        // dimension
        { "WAVE", "TONE", "-" },       // tremolo
        { "WAVE", "-", "-" },          // pan
        { "RISE", "BAL", "MIX" },      // rotary
        { "VIB", "TONE", "MIX" },      // uni-v
        { "WOBBLE", "TONE", "-" },     // ring mod
        { "SENS", "-", "-" },          // slow gear
        { "LO/HI", "TONE", "MIX" },    // overtone
        { "RES", "TONE", "-" },        // step phaser
        { "-", "-", "-" },             // harmonic trem
        { "-", "TONE", "MIX" },        // detune
        { "RES", "-", "MIX" },         // filter
        { "VOWEL", "-", "MIX" },       // formant
        { "PATTERN", "-", "-" },       // pattern trem
        { "FILTER", "-", "MIX" },      // destroyer
        { "UP/DN", "-", "-" },         // quadrature
        { "FDBK", "-", "MIX" },        // thru-zero
        { "-", "TONE", "MIX" },        // pitch shift
    };
    return juce::isPositiveAndBelow (type, (int) mmCount) && juce::isPositiveAndBelow (which, 3) ? lab[type][which] : "";
}
// face labels of one knob for every choice of a type selector (choice i -> MM type map[i])
inline juce::StringArray mmLabels (int which, const int* map, int count)
{
    juce::StringArray out;
    for (int i = 0; i < count; ++i) out.add (mmKnobLabel (map != nullptr ? map[i] : i, which));
    return out;
}
inline void followType (vfx::ui::FKnob& k, int which, const int* map, int count, const char* typeParam = "type")
{
    k.labelParam = typeParam;
    k.labelsByChoice = mmLabels (which, map, count);
}

struct MMParams { int type = 0; float rate = 0.4f, depth = 0.5f, level = 0.5f, a = 0.5f, b = 0.5f, c = 0.5f, direct = 1.0f, lofi = 0.0f; };

class MultiModEngine : public PedalEngine
{
public:
    explicit MultiModEngine (std::function<MMParams (const float*)> r) : read (std::move (r)) {}
    void prepare (double sr, int maxBlock) override
    {
        fs = sr;
        core.prepare (sr, maxBlock);
        rotor.prepare (sr);
        for (auto& s : sh) s.prepare (sr);
        xL.setCutoff (700.0f, sr); xR.setCutoff (700.0f, sr);
        for (auto& l : tz) l.allocate ((int) (0.02 * sr) + 16);
        reset();
    }
    void reset() override
    {
        core.reset(); rotor.reset();
        for (auto& s : sh) s.reset();
        xL.reset(); xR.reset(); fL = fR = {}; tL.reset(); tR.reset();
        lfo = {}; ringPh = 0; swEnv = 0; swGain = 1; lastType = -1;
        fA = fB = {}; patGain = 1; holdCnt = 0; holdL = holdR = 0; lofiCnt = 0; lofiL = lofiR = 0;
        for (auto& l : tz) l.clear();
        hil = {}; qPh = 0; lfL.reset(); lfR.reset();
    }

    void process (float* L, float* R, int n, const float* v, const PedalContext&) override
    {
        const auto p = read (v);
        run (L, R, n, p);
        if (p.lofi > 0.01f) // Lo-Fi: sample-rate and bit reduction, band-limited
        {
            const int hold = 1 + (int) (p.lofi * 6.0f);
            const float q = std::pow (2.0f, 15.0f - p.lofi * 9.0f);
            const float hz = expMap (1.0f - p.lofi, 2500.0f, 20000.0f);
            lfL.setCutoff (hz, fs); lfR.setCutoff (hz, fs);
            for (int i = 0; i < n; ++i)
            {
                if (++lofiCnt >= hold) { lofiCnt = 0; lofiL = std::round (L[i] * q) / q; lofiR = std::round (R[i] * q) / q; }
                L[i] = lfL.process (lofiL);
                R[i] = lfR.process (lofiR);
            }
        }
    }

private:
    // Hilbert pair (two allpass chains 90 degrees apart) for the frequency shifter
    struct Hilbert
    {
        std::array<float, 8> x1 {}, x2 {}, y1 {}, y2 {};
        float delayed = 0;
        static float chain (float in, const float* c, float* xa, float* xb, float* ya, float* yb) noexcept
        {
            for (int k = 0; k < 4; ++k)
            {
                const float out = c[k] * (in + yb[k]) - xb[k];
                xb[k] = xa[k]; xa[k] = in; yb[k] = ya[k]; ya[k] = out;
                in = out;
            }
            return in;
        }
        std::pair<float, float> process (float x) noexcept
        {
            static constexpr float a[] = { 0.47940086558884f, 0.87621849353931f, 0.97659758950819f, 0.99749925593555f };
            static constexpr float b[] = { 0.16175849836770f, 0.73302893234149f, 0.94534970032911f, 0.99059915668453f };
            const float i = chain (x, a, x1.data(), x2.data(), y1.data(), y2.data());
            const float q = chain (x, b, x1.data() + 4, x2.data() + 4, y1.data() + 4, y2.data() + 4);
            const float iq = delayed; delayed = i;
            return { iq, q };
        }
    };

public:
    void run (float* L, float* R, int n, const MMParams& p)
    {

        if (p.type != lastType) { core.reset(); rotor.reset(); for (auto& s : sh) s.reset(); lastType = p.type; }
        const float out = juce::jlimit (0.0f, 2.0f, p.level * 2.0f);
        const float toneHz = expMap (p.b, 1800.0f, 18000.0f);
        tL.setCutoff (toneHz, fs); tR.setCutoff (toneHz, fs);

        const int t = p.type;
        if (t <= mmTremolo || t == mmUniV || t == mmStepPhaser)
        {
            ModCore::Settings s;
            s.wetLowpassHz = toneHz;
            switch (t)
            {
                case mmChorus:
                    s.type = MType::chorus; s.rateHz = expMap (p.rate, 0.1f, 8.0f); s.centreMs = 7.0f;
                    s.depthMs = lerp (0.3f, 3.5f, p.depth); s.antiphaseWet = true; s.voices = p.a > 0.5f ? 2 : 1;
                    s.mix = p.c; s.bbd = 0.3f; break;
                case mmFlanger:
                    s.type = MType::flanger; s.rateHz = expMap (p.rate, 0.05f, 6.0f); s.centreMs = 2.4f;
                    s.depthMs = 2.1f * p.depth; s.feedback = p.a * 0.92f; s.mix = p.c; s.shape = Lfo::triangle; break;
                case mmPhaser:
                    s.type = MType::phaser; s.rateHz = expMap (p.rate, 0.05f, 8.0f); s.stages = p.a > 0.7f ? 8 : 4;
                    s.feedback = -0.85f * p.a; s.sweepLoHz = 140.0f; s.sweepHiHz = 140.0f * (1.5f + 22.0f * p.depth);
                    s.mix = 0.5f * juce::jmin (1.0f, p.c * 2.0f); s.level = 0.75f; break;
                case mmVibrato:
                    s.type = MType::vibrato; s.rateHz = expMap (p.rate, 0.3f, 10.0f); s.centreMs = 4.0f;
                    s.depthMs = lerp (0.1f, 3.5f, p.depth); s.dryLevel = 0.0f; s.mix = 1.0f; s.bbd = p.a * 0.8f; s.level = 1.0f; break;
                case mmDimension:
                    s.type = MType::dimension; s.rateHz = expMap (p.rate, 0.1f, 1.5f); s.centreMs = 7.5f;
                    s.depthMs = lerp (0.3f, 1.2f, p.depth); s.mix = p.c; s.bbd = 0.4f; break;
                case mmTremolo:
                    s.type = MType::tremolo; s.rateHz = expMap (p.rate, 0.5f, 14.0f); s.shape = Lfo::triangle;
                    s.squareness = p.a; s.tremDepth = p.depth; s.opticalLagMs = 4.0f; s.level = 1.0f + 0.9f * p.depth; break;
                case mmUniV:
                    s.type = MType::phaser; s.stages = 4; s.rateHz = expMap (p.rate, 0.3f, 9.0f); s.shape = Lfo::sine;
                    s.sweepLoHz = 120.0f; s.sweepHiHz = 800.0f + 3200.0f * p.depth; s.feedback = 0.0f;
                    if (p.a >= 0.5f) { s.dryLevel = 0.0f; s.mix = 1.0f; } else { s.mix = 0.5f * juce::jmin (1.0f, p.c * 2.0f); s.level = 0.75f; }
                    break;
                case mmStepPhaser:
                    s.type = MType::phaser; s.stages = 8; s.shape = Lfo::random; s.rateHz = expMap (p.rate, 1.0f, 16.0f);
                    s.feedback = -0.8f * p.a; s.sweepLoHz = 160.0f; s.sweepHiHz = 160.0f * (2.0f + 18.0f * p.depth);
                    s.mix = 0.5f; s.level = 0.77f; break;
                default: break;
            }
            s.level *= out;
            s.dryLevel *= p.direct;
            core.process (L, R, n, s, 1.0f);
            return;
        }

        if (t == mmRotary)
        {
            dsp::Rotor::Settings s;
            s.slowHz = s.fastHz = expMap (p.rate, 0.5f, 7.5f);
            s.riseSec = lerp (0.3f, 4.0f, p.a); s.balance = p.b; s.depth = p.depth; s.mix = p.c;
            rotor.process (L, R, n, s);
            for (int i = 0; i < n; ++i) { L[i] *= out * 1.05f; R[i] *= out * 1.05f; }
            return;
        }

        for (int i = 0; i < n; ++i)
        {
            const float dl = L[i], dr = R[i], m = 0.5f * (dl + dr);
            float wl = dl, wr = dr;
            switch (t)
            {
                case mmPan:
                {
                    const float ph = lfo.advance (expMap (p.rate, 0.1f, 10.0f), fs);
                    float sN = lfo.value (Lfo::sine, ph);
                    sN = lerp (sN, sN >= 0 ? 1.0f : -1.0f, p.a * 0.8f);
                    const float pan = 0.5f + 0.5f * sN * p.depth;
                    wl = m * std::cos (pan * 1.5707963f) * 1.4142f;
                    wr = m * std::sin (pan * 1.5707963f) * 1.4142f;
                    break;
                }
                case mmRing:
                {
                    const float wob = 1.0f + 0.3f * p.a * lfo.value (Lfo::sine, lfo.advance (0.7f, fs));
                    ringPh += expMap (p.rate, 30.0f, 1800.0f) * wob / (float) fs;
                    if (ringPh >= 1.0f) ringPh -= 1.0f;
                    const float car = std::sin (6.2831853f * ringPh);
                    wl = lerp (dl, tL.process (dl * car) * 1.9f, p.depth);
                    wr = lerp (dr, tR.process (dr * car) * 1.9f, p.depth);
                    break;
                }
                case mmSlowGear:
                {
                    // the swell restarts whenever a new note comes in over the threshold
                    const float lev = std::abs (m);
                    const float th = expMap (1.0f - p.a, 0.003f, 0.12f);
                    const float prevEnv = swEnv;
                    swEnv = std::max (lev, swEnv * 0.9993f);
                    if (prevEnv < th && swEnv >= th) swGain = 0.0f;
                    swGain = std::min (1.0f, swGain + 1.0f / (expMap (p.rate, 0.05f, 2.0f) * (float) fs));
                    const float g = lerp (1.0f, swGain * swGain, p.depth) * (1.0f + 0.3f * p.depth);
                    wl = dl * g; wr = dr * g;
                    break;
                }
                case mmOvertone:
                {
                    const float lo = sh[0].process (m, 0.5f), hi = sh[1].process (m, 2.0f);
                    const float w = tL.process (lo * p.depth * (1.0f - p.a) * 1.4f + hi * p.depth * p.a * 1.2f);
                    wl = dl + w * p.c * 1.4f; wr = dr + w * p.c * 1.4f;
                    break;
                }
                case mmHarmTrem:
                {
                    const float ph = lfo.advance (expMap (p.rate, 0.5f, 12.0f), fs);
                    const float sN = lfo.value (Lfo::sine, ph);
                    const float lowL = xL.process (dl), lowR = xR.process (dr);
                    const float d = p.depth;
                    wl = lowL * (1.0f - d * (0.5f + 0.5f * sN)) + (dl - lowL) * (1.0f - d * (0.5f - 0.5f * sN));
                    wr = lowR * (1.0f - d * (0.5f + 0.5f * sN)) + (dr - lowR) * (1.0f - d * (0.5f - 0.5f * sN));
                    wl *= 1.0f + 0.5f * d; wr *= 1.0f + 0.5f * d;
                    break;
                }
                case mmDetune:
                {
                    const float cents = p.depth * 30.0f;
                    const float a = sh[0].process (m, semis (cents / 100.0f)), b = sh[1].process (m, semis (-cents / 100.0f));
                    wl = dl * (1.0f - 0.5f * p.c) + tL.process (a) * p.c;
                    wr = dr * (1.0f - 0.5f * p.c) + tR.process (b) * p.c;
                    break;
                }
                case mmFilter:
                {
                    const float ph = lfo.advance (expMap (p.rate, 0.05f, 8.0f), fs);
                    const float sw = 0.5f + 0.5f * lfo.value (Lfo::triangle, ph) * p.depth;
                    const float hz = expMap (sw, 180.0f, 5000.0f), q = lerp (0.7f, 9.0f, p.a);
                    if ((i & 15) == 0) { fL.set (hz, q, fs); fR.set (hz, q, fs); }
                    const float bl = fL.lowpass (dl), br = fR.lowpass (dr);
                    wl = lerp (dl, bl * 1.15f, p.c); wr = lerp (dr, br * 1.15f, p.c);
                    break;
                }
                case mmFormant:
                {
                    // vowel formants a / e / i / o / u; the LFO walks along them, A picks where the walk starts
                    static constexpr float f1[] = { 730, 530, 270, 570, 300 }, f2[] = { 1090, 1840, 2290, 840, 870 };
                    const float ph = lfo.advance (expMap (p.rate, 0.05f, 6.0f), fs);
                    const float pos = juce::jlimit (0.0f, 3.999f, p.a * 4.0f * (1.0f - p.depth) + (0.5f + 0.5f * lfo.value (Lfo::triangle, ph)) * 4.0f * p.depth);
                    const int k = (int) pos; const float fr = pos - (float) k;
                    if ((i & 15) == 0)
                    {
                        fA.set (lerp (f1[k], f1[k + 1], fr), 6.0f, fs);
                        fB.set (lerp (f2[k], f2[k + 1], fr), 8.0f, fs);
                    }
                    const float w = (fA.bandpass (m) + 0.7f * fB.bandpass (m)) * 1.35f;
                    wl = lerp (dl, w, p.c); wr = lerp (dr, w, p.c);
                    break;
                }
                case mmPatternTrem:
                {
                    static constexpr float pat[8][8] = {
                        { 1, 0, 1, 0, 1, 0, 1, 0 }, { 1, 0, 0, 1, 0, 0, 1, 0 }, { 1, .5f, .2f, 1, .5f, .2f, 1, .2f },
                        { 1, 1, 0, 1, 0, 1, 1, 0 }, { 1, .7f, .4f, .1f, 1, .7f, .4f, .1f }, { 1, 0, 0, 0, 1, 0, 1, 0 },
                        { .2f, .5f, 1, .5f, .2f, .5f, 1, .5f }, { 1, 0, .6f, 0, .3f, 0, .6f, 0 } };
                    const float ph = lfo.advance (expMap (p.rate, 0.5f, 14.0f) / 8.0f, fs);
                    const float target = pat[juce::jlimit (0, 7, (int) (p.a * 8.0f))][juce::jlimit (0, 7, (int) (ph * 8.0f))];
                    patGain += 0.004f * (target - patGain);
                    const float g = 1.0f - p.depth * (1.0f - patGain);
                    wl = dl * g * (1.0f + 0.4f * p.depth); wr = dr * g * (1.0f + 0.4f * p.depth);
                    break;
                }
                case mmDestroyer:
                {
                    const int hold = 1 + (int) ((1.0f - p.rate) * 24.0f);
                    const float q = std::pow (2.0f, lerp (14.0f, 2.5f, p.depth));
                    if (++holdCnt >= hold) { holdCnt = 0; holdL = std::round (dl * q) / q; holdR = std::round (dr * q) / q; }
                    const float hz = expMap (p.a, 400.0f, 16000.0f);
                    if ((i & 15) == 0) { fL.set (hz, 1.2f, fs); fR.set (hz, 1.2f, fs); }
                    wl = lerp (dl, fL.lowpass (holdL), p.c * 2.0f > 1.0f ? 1.0f : p.c * 2.0f);
                    wr = lerp (dr, fR.lowpass (holdR), p.c * 2.0f > 1.0f ? 1.0f : p.c * 2.0f);
                    break;
                }
                case mmQuadrature:
                {
                    // frequency shifter: up on the left, down on the right (A < 0.5) or up on both
                    const float hz = expMap (p.rate, 0.1f, 250.0f);
                    qPh += hz / (float) fs; if (qPh >= 1.0f) qPh -= 1.0f;
                    const float c = std::cos (6.2831853f * qPh), sN = std::sin (6.2831853f * qPh);
                    const auto [re, im] = hil.process (m);
                    const float up = re * c - im * sN, down = re * c + im * sN;
                    wl = lerp (dl, up * 1.4f, p.depth);
                    wr = lerp (dr, (p.a < 0.5f ? down : up) * 1.4f, p.depth);
                    break;
                }
                case mmTzf:
                {
                    // through-zero flanger: the dry is delayed too, the wet sweeps across it
                    const float ph = lfo.advance (expMap (p.rate, 0.03f, 4.0f), fs);
                    const float base = 0.003f * (float) fs;
                    const float d = base * (1.0f + 0.95f * p.depth * lfo.value (Lfo::triangle, ph));
                    const float fb = p.a * 0.7f;
                    const float wetL = tz[1].readCubic (juce::jmax (1.0f, d)), wetR = tz[3].readCubic (juce::jmax (1.0f, d));
                    tz[0].push (dl); tz[2].push (dr);
                    tz[1].push (dl + wetL * fb); tz[3].push (dr + wetR * fb);
                    const float dryL = tz[0].readCubic (base), dryR = tz[2].readCubic (base);
                    const float mx = p.c;
                    wl = dryL * (1.0f - 0.5f * mx) + wetL * mx * 0.7f;
                    wr = dryR * (1.0f - 0.5f * mx) + wetR * mx * 0.7f;
                    break;
                }
                case mmPitchShift:
                {
                    const float st = (float) juce::roundToInt (p.depth * 24.0f - 12.0f);
                    const float y = tL.process (sh[0].process (m, semis (st)));
                    wl = dl * (1.0f - 0.5f * p.c) + y * p.c * 1.3f; wr = dr * (1.0f - 0.5f * p.c) + y * p.c * 1.3f;
                    break;
                }
                default: break;
            }
            L[i] = (wl + (p.direct - 1.0f) * dl) * out;
            R[i] = (wr + (p.direct - 1.0f) * dr) * out;
        }
    }

private:
    std::function<MMParams (const float*)> read;
    double fs = 48000.0;
    ModCore core;
    dsp::Rotor rotor;
    std::array<dsp::Shifter, 2> sh;
    dsp::OnePoleLP xL, xR, tL, tR;
    dsp::Svf fL, fR;
    Lfo lfo;
    float ringPh = 0, swEnv = 0, swGain = 1;
    int lastType = -1;
    dsp::Svf fA, fB;
    float patGain = 1, holdL = 0, holdR = 0, lofiL = 0, lofiR = 0, qPh = 0;
    int holdCnt = 0, lofiCnt = 0;
    std::array<dsp::DelayBuffer, 4> tz;
    Hilbert hil;
    dsp::OnePoleLP lfL, lfR;
};

inline std::function<std::unique_ptr<PedalEngine>()> multiMod (std::function<MMParams (const float*)> r)
{
    return [r] { return std::make_unique<MultiModEngine> (r); };
}

// ===========================================================================
// Rotary pedal
class RotaryEngine : public PedalEngine
{
public:
    explicit RotaryEngine (std::function<void (const float*, dsp::Rotor::Settings&, float&)> m) : map (std::move (m)) {}
    void prepare (double sr, int) override { rotor.prepare (sr); }
    void reset() override { rotor.reset(); }
    void process (float* L, float* R, int n, const float* v, const PedalContext&) override
    {
        dsp::Rotor::Settings s;
        float level = 1.0f;
        map (v, s, level);
        rotor.process (L, R, n, s);
        for (int i = 0; i < n; ++i) { L[i] *= level; R[i] *= level; }
    }

private:
    std::function<void (const float*, dsp::Rotor::Settings&, float&)> map;
    dsp::Rotor rotor;
};

// ===========================================================================
// Pitch engine: up to four shifted voices (or the analogue divider), each with its own gain / pan /
// glide, a dry level and a tone filter on the wet. A mapping fills the voices every block; it gets
// the playing envelope, note onsets and (when asked) the detected pitch of a single note.
struct Voice { float ratio = 1.0f, gain = 0.0f, pan = 0.0f, glideMs = 40.0f; bool lowOnly = false; };
struct PitchFrame
{
    std::array<Voice, 4> voices {};
    float dry = 1.0f, toneHz = 16000.0f, lowOnlyHz = 20000.0f;
    bool divider = false;                 // analogue octave divider instead of the shifters
    float divDown1 = 0, divDown2 = 0, divUp = 0;
    bool wantPitch = false;
};
struct PitchState
{
    double sampleRate = 48000.0;
    float blockSec = 0.01f, env = 0.0f, sinceOnset = 10.0f; // seconds since the last note onset
    bool onset = false;
    float pitchHz = 0.0f;                                   // 0 = no clear single note
    float ramp = 1.0f;                                      // free-running 0..1 helper for bends
};
using PitchMap = std::function<void (const float*, PitchFrame&, PitchState&)>;

class PitchEngine : public PedalEngine
{
public:
    explicit PitchEngine (PitchMap m) : map (std::move (m)) {}
    void prepare (double sr, int) override
    {
        st.sampleRate = sr;
        for (auto& s : sh) s.prepare (sr);
        div.prepare (sr);
        anaBuf.assign (2048, 0.0f);
        lin.assign (2048, 0.0f);
        reset();
    }
    void reset() override
    {
        for (auto& s : sh) s.reset();
        div.reset();
        for (auto& r : ratios) r = 1.0f;
        tone = {}; lowOnly = {};
        std::fill (anaBuf.begin(), anaBuf.end(), 0.0f);
        anaPos = 0; slowEnv = 0;
    }
    void process (float* L, float* R, int n, const float* v, const PedalContext& ctx) override
    {
        // envelope + onset detection
        float peak = 0.0f;
        for (int i = 0; i < n; ++i) peak = std::max (peak, 0.5f * std::abs (L[i] + R[i]));
        st.blockSec = (float) n / (float) ctx.sampleRate;
        st.env = std::max (peak, st.env * std::exp (-st.blockSec / 0.12f));
        slowEnv = slowEnv * std::exp (-st.blockSec / 0.6f) + (1.0f - std::exp (-st.blockSec / 0.6f)) * st.env;
        st.onset = peak > 0.01f && peak > slowEnv * 2.2f && st.sinceOnset > 0.12f;
        st.sinceOnset = st.onset ? 0.0f : st.sinceOnset + st.blockSec;

        PitchFrame f;
        map (v, f, st);

        if (f.wantPitch)
        {
            for (int i = 0; i < n; ++i) { anaBuf[(size_t) anaPos] = 0.5f * (L[i] + R[i]); anaPos = (anaPos + 1) & 2047; }
            if (++anaTick >= 2) // every other block is plenty
            {
                anaTick = 0;
                for (int j = 0; j < 2048; ++j) lin[(size_t) j] = anaBuf[(size_t) ((anaPos + j) & 2047)];
                const float hz = detector.detect (lin.data(), 2048, ctx.sampleRate);
                st.pitchHz = (hz > 60.0f && hz < 1400.0f && detector.lastLevelDb > -52.0f) ? hz : 0.0f;
            }
        }

        tone.setCutoff (f.toneHz, ctx.sampleRate);
        toneR.setCutoff (f.toneHz, ctx.sampleRate);
        lowOnly.setCutoff (f.lowOnlyHz, ctx.sampleRate);
        std::array<float, 4> coef {};
        for (size_t k = 0; k < 4; ++k)
            coef[k] = dsp::timeCoef (juce::jmax (1.0f, f.voices[k].glideMs), ctx.sampleRate);

        for (int i = 0; i < n; ++i)
        {
            const float dl = L[i], dr = R[i], m = 0.5f * (dl + dr);
            float wl = 0.0f, wr = 0.0f;
            if (f.divider)
            {
                const auto o = div.process (m);
                const float w = o[0] * f.divDown1 + o[1] * f.divDown2 + o[2] * f.divUp;
                wl = wr = tone.process (w);
            }
            else
            {
                const float lo = lowOnly.process (m);
                for (size_t k = 0; k < 4; ++k)
                {
                    const auto& vc = f.voices[k];
                    if (vc.gain <= 0.0001f) continue;
                    ratios[k] = vc.ratio + coef[k] * (ratios[k] - vc.ratio);
                    const float y = sh[k].process (vc.lowOnly ? lo : m, ratios[k]) * vc.gain;
                    const float pn = 0.5f + 0.5f * vc.pan;
                    wl += y * std::cos (pn * 1.5707963f) * 1.4142f;
                    wr += y * std::sin (pn * 1.5707963f) * 1.4142f;
                }
                wl = tone.process (wl);
                wr = toneR.process (wr);
            }
            L[i] = dl * f.dry + wl;
            R[i] = dr * f.dry + wr;
        }
    }

private:
    PitchMap map;
    PitchState st;
    std::array<dsp::Shifter, 4> sh;
    std::array<float, 4> ratios { 1, 1, 1, 1 };
    dsp::OctaveDivider div;
    dsp::OnePoleLP tone, toneR, lowOnly;
    PitchDetector detector;
    std::vector<float> anaBuf, lin;
    int anaPos = 0, anaTick = 0;
    float slowEnv = 0;
};

inline std::function<std::unique_ptr<PedalEngine>()> pitch (PitchMap m)
{
    return [m] { return std::make_unique<PitchEngine> (m); };
}

// Diatonic harmony: semitones from the played note to the note `steps` scale degrees away in a major key.
inline float diatonicSemis (float hz, int key, int steps)
{
    static constexpr int major[] = { 0, 2, 4, 5, 7, 9, 11 };
    const float midi = 69.0f + 12.0f * std::log2 (hz / 440.0f);
    const int note = juce::roundToInt (midi);
    const int rel = ((note - key) % 12 + 12) % 12;
    int degree = 0, best = 99;
    for (int d = 0; d < 7; ++d)
        if (std::abs (major[d] - rel) < best) { best = std::abs (major[d] - rel); degree = d; }
    const int target = degree + steps;
    const int oct = (int) std::floor ((float) target / 7.0f);
    const int deg = ((target % 7) + 7) % 7;
    return (float) (major[deg] + 12 * oct - major[degree]);
}
} // namespace vfx::pedals::modeng
