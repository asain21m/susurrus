// Modulation pedals, batch 3: the boutique / multi-machine units.
// Voicings follow manuals and published descriptions of the originals (not measurements).
// Product names belong to their owners; no affiliation.
#include "PedalBlock.h"
#include "ModEngines.h"

namespace vfx::pedals
{
using namespace vfx::ui;
using namespace vfx::pedals::modeng;

void addModPedalsBatch3 (std::vector<PedalDef>& out);

namespace
{
const juce::Colour inkC { 0xff1b140f }, creamC { 0xffefe2bd }, whiteC { 0xfff2efe6 };
juce::Colour hex (juce::uint32 c) { return juce::Colour (c); }
juce::String basedOn (const char* what, const char* desc)
{
    return juce::String ("Based on ") + what + ": " + desc + " (Product names belong to their owners; no affiliation.)";
}

// six knobs in two rows of three on a 140 x 250 enclosure
FaceSpec sixKnobBox (juce::Colour body, juce::Colour ink, KnobStyle ks,
                     std::vector<std::pair<juce::String, juce::String>> knobs)
{
    auto s = box (140, 250, body, ink, 10);
    for (size_t i = 0; i < knobs.size() && i < 6; ++i)
        s.knob (knobs[i].first, knobs[i].second, 30.0f + 40.0f * (float) (i % 3), i < 3 ? 40.0f : 94.0f, 11, ks);
    return s;
}

// ===========================================================================
// Bucket brigade modulator (ACV-1 style): one long BBD line, LFO, feedback and a tilt tone.
class BbdModEngine : public PedalEngine
{
public:
    void prepare (double sr, int maxBlock) override { fs = sr; core.prepare (sr, maxBlock); tilt[0].reset(); tilt[1].reset(); }
    void reset() override { core.reset(); tilt[0].reset(); tilt[1].reset(); }
    void process (float* L, float* R, int n, const float* v, const PedalContext&) override
    {
        // v: time, rate, amount, feedback, tone, mix, phase(toggle), wave(choice)
        ModCore::Settings s;
        s.type = MType::flanger;
        s.centreMs = expMap (v[0], 3.1f, 59.0f);
        s.depthMs = std::min (s.centreMs - 0.6f, s.centreMs * 0.6f * v[2]);
        s.rateHz = expMap (v[1], 0.05f, 10.0f);
        s.feedback = (v[6] > 0.5f ? -1.0f : 1.0f) * 0.9f * v[3];
        const int w = juce::roundToInt (v[7]);
        s.shape = w == 0 ? Lfo::triangle : w == 1 ? Lfo::sine : Lfo::square;
        s.mix = v[5];
        s.dryLevel = 1.0f - 0.5f * v[5];
        s.bbd = 0.65f;
        s.stereoPhase = 0.25f;
        s.level = 1.1f;
        core.process (L, R, n, s, 1.0f);
        // tilt: one knob tips the spectrum dark <-> bright around ~800 Hz
        const float t = (v[4] - 0.5f) * 2.0f;
        for (auto& f : tilt) f.setCutoff (800.0f, fs);
        float* ch[2] = { L, R };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float lo = tilt[(size_t) c].process (ch[c][i]), hi = ch[c][i] - lo;
                ch[c][i] = lo * (1.0f - 0.6f * t) + hi * (1.0f + 0.8f * t);
            }
    }

private:
    double fs = 48000.0;
    ModCore core;
    std::array<dsp::OnePoleLP, 2> tilt;
};

// ===========================================================================
// Stereo tremolo with many wave shapes and a second LFO that sweeps the rate (Crossflow style).
class CrossTremEngine : public PedalEngine
{
public:
    void prepare (double sr, int) override { fs = sr; reset(); }
    void reset() override { ph = 0; modPh = 0; held = 0; gL = gR = 1; }
    static float shape (int k, float p, float rnd) noexcept
    {
        switch (k)
        {
            case 0: return 0.5f + 0.5f * std::sin (6.2831853f * p);
            case 1: return 1.0f - 2.0f * std::abs (p - 0.5f);
            case 2: return p < 0.5f ? 1.0f : 0.0f;
            case 3: return p;
            case 4: return 1.0f - p;
            case 5: return p < 0.2f ? 1.0f : 0.0f;
            case 6: { const float s = std::sin (3.14159265f * p); return s * s * s * s; }
            case 7: return std::floor (p * 4.0f) / 3.0f;
            case 8: return std::abs (std::sin (6.2831853f * p));
            default: return rnd;
        }
    }
    void process (float* L, float* R, int n, const float* v, const PedalContext&) override
    {
        // v: rate, depth, shape, volume, spread, lfoRate, lfoDepth
        const int k = juce::roundToInt (v[2]);
        const float boost = juce::Decibels::decibelsToGain (lerp (-6.0f, 10.0f, v[3]));
        const float base = expMap (v[0], 0.4f, 14.0f), depth = v[1], spread = v[4] * 0.5f;
        const float modHz = expMap (v[5], 0.02f, 2.0f), modDepth = v[6];
        const float smooth = k == 2 || k == 5 || k == 7 || k == 9 ? 0.02f : 1.0f;
        for (int i = 0; i < n; ++i)
        {
            modPh += modHz / (float) fs; if (modPh >= 1.0f) modPh -= 1.0f;
            const float hz = base * std::pow (2.0f, 1.5f * modDepth * std::sin (6.2831853f * modPh));
            ph += hz / (float) fs;
            if (ph >= 1.0f) { ph -= 1.0f; held = rng.uni(); }
            float pr = ph + spread; pr -= std::floor (pr);
            const float tl = 1.0f - depth * (1.0f - shape (k, ph, held));
            const float tr = 1.0f - depth * (1.0f - shape (k, pr, held));
            gL += smooth * (tl - gL);
            gR += smooth * (tr - gR);
            const float mk = 1.0f + 0.6f * depth; // make up the average level lost to the modulation
            L[i] *= gL * boost * mk;
            R[i] *= gR * boost * mk;
        }
    }

private:
    double fs = 48000.0;
    float ph = 0, modPh = 0, held = 0, gL = 1, gR = 1;
    dsp::Noise rng;
};

// ===========================================================================
// Echo + flanger + filter matrix (Echoflanger style).
class EchoFlangeEngine : public PedalEngine
{
public:
    void prepare (double sr, int) override
    {
        fs = sr;
        for (auto& l : line) l.allocate ((int) (0.3 * sr) + 16);
        reset();
    }
    void reset() override { for (auto& l : line) l.clear(); fb = {}; lfo = {}; damp[0].reset(); damp[1].reset(); }
    void process (float* L, float* R, int n, const float* v, const PedalContext&) override
    {
        // v: feedback, rate, width, tune, volume, blend, mode
        const int mode = juce::roundToInt (v[6]);
        const float fbAmt = v[0] * 0.93f, rate = expMap (v[1], 0.05f, 6.0f), width = v[2], tune = v[3];
        const float vol = v[4] * 2.4f, blend = v[5];
        for (auto& d : damp) d.setCutoff (mode == 3 || mode == 5 ? 4500.0f : 12000.0f, fs);
        const float msS = 0.001f * (float) fs;
        for (int i = 0; i < n; ++i)
        {
            const float ph = lfo.advance (rate, fs);
            const float tri = lfo.value (Lfo::triangle, ph);
            const float sine = lfo.value (Lfo::sine, ph + 0.25f - std::floor (ph + 0.25f));
            const float in[2] = { L[i], R[i] };
            float wet[2] {};
            for (int c = 0; c < 2; ++c)
            {
                const float sgn = c == 0 ? 1.0f : -1.0f;
                float flange = 0, chorus = 0, slap = 0, matrix = 0;
                const float fMs = expMap (tune, 0.4f, 9.0f) * (1.0f + 0.9f * width * tri * (c == 0 ? 1.0f : 0.92f));
                const float cMs = expMap (tune, 7.0f, 22.0f) + 3.0f * width * sine * sgn;
                const float sMs = expMap (tune, 60.0f, 260.0f) * (1.0f + 0.02f * width * sine);
                const float mMs = expMap (tune, 0.25f, 6.0f); // static comb: the filter matrix
                const bool useF = mode == 1 || mode == 4, useC = mode == 2 || mode == 4, useS = mode == 3 || mode == 5, useM = mode == 0 || mode == 5;
                auto& ln = line[(size_t) c];
                if (useF) flange = ln.readCubic (juce::jmax (1.0f, fMs * msS));
                if (useC) chorus = ln.readCubic (cMs * msS);
                if (useS) slap = ln.readCubic (sMs * msS);
                if (useM) matrix = ln.readCubic (juce::jmax (1.0f, mMs * msS));
                const float sum = flange + chorus + slap + matrix;
                const int nTaps = (int) useF + (int) useC + (int) useS + (int) useM;
                wet[c] = damp[(size_t) c].process (sum / (float) juce::jmax (1, nTaps));
                const float fbGain = useC && ! useF ? fbAmt * 0.4f : fbAmt;
                ln.push (in[c] + dsp::softClip (wet[c] * fbGain * (useM || useF ? -1.0f : 1.0f)));
            }
            L[i] = (in[0] * (1.0f - 0.5f * blend) + wet[0] * blend) * vol;
            R[i] = (in[1] * (1.0f - 0.5f * blend) + wet[1] * blend) * vol;
        }
    }

private:
    double fs = 48000.0;
    std::array<dsp::DelayBuffer, 2> line;
    std::array<float, 2> fb {};
    std::array<dsp::OnePoleLP, 2> damp;
    Lfo lfo;
};

// ===========================================================================
// Worn tape / VHS: wow and flutter, saturation, machine EQ, hiss and dropouts (Generation Loss style).
class TapeLossEngine : public PedalEngine
{
public:
    void prepare (double sr, int) override
    {
        fs = sr;
        for (auto& l : line) l.allocate ((int) (0.03 * sr) + 16);
        reset();
    }
    void reset() override
    {
        for (auto& l : line) l.clear();
        wow = {}; flut = {}; drop = 1; dropT = 0; dropLeft = 0;
        for (auto& f : hp) f = {};
        for (auto& f : lp) f = {};
    }
    void process (float* L, float* R, int n, const float* v, const PedalContext&) override
    {
        // v: wow, flutter, saturate, failure, model, volume, dry
        static constexpr float hpHz[] = { 20, 60, 140, 90, 300, 180 }, lpHz[] = { 18000, 11000, 6000, 8000, 3400, 4500 };
        static constexpr float hissLv[] = { 0.2f, 0.6f, 1.0f, 0.8f, 0.7f, 1.2f };
        const int m = juce::jlimit (0, 5, juce::roundToInt (v[4]));
        for (auto& f : hp) f.set (hpHz[m], 0.7f, fs);
        for (auto& f : lp) f.set (lpHz[m], 0.75f, fs);
        const float wowMs = v[0] * 3.5f, flutMs = v[1] * 0.25f;
        const float drive = 1.0f + v[2] * 9.0f, norm = (1.0f + 0.6f * v[2]) / drive; // roughly level, denser when pushed
        static constexpr float modelGain[] = { 1.13f, 1.14f, 1.38f, 1.19f, 2.4f, 1.59f }; // levelled on guitar-like notes
        const float fail = v[3], vol = v[5] * 2.0f, dry = v[6], mg = modelGain[m];
        const float msS = 0.001f * (float) fs, base = 8.0f * msS;
        for (int i = 0; i < n; ++i)
        {
            const float w = wow.tick (Lfo::smoothRandom, 0.6f, fs) * 0.6f + 0.4f * std::sin (6.2831853f * wow.phase);
            const float f = flut.tick (Lfo::sine, 9.0f + 2.0f * std::sin (6.2831853f * wow.phase), fs);
            const float d = base + (wowMs * w + flutMs * f) * msS;
            // dropouts: random, more and longer with Failure
            if (dropLeft <= 0 && rng.uni() < fail * fail * 4.0f / (float) fs)
            {
                dropLeft = (int) ((0.03f + 0.15f * rng.uni()) * (float) fs);
                dropT = 0.05f + 0.4f * rng.uni();
            }
            const float target = dropLeft-- > 0 ? dropT : 1.0f;
            drop += 0.003f * (target - drop);
            env = std::max (std::abs (L[i]) + std::abs (R[i]), env * 0.99995f);
            const float hiss = rng.next() * 0.003f * fail * hissLv[m] * std::min (1.0f, env * 6.0f); // tape hiss under the playing, silence stays quiet
            const float in[2] = { L[i], R[i] };
            float o[2];
            for (int c = 0; c < 2; ++c)
            {
                line[(size_t) c].push (in[c]);
                float y = line[(size_t) c].readCubic (d);
                y = dsp::softClip (y * drive) * norm;
                y = lp[(size_t) c].lowpass (hp[(size_t) c].highpass (y)) * drop + hiss;
                o[c] = (y * mg * (1.0f - dry) + in[c] * dry) * vol;
            }
            L[i] = o[0]; R[i] = o[1];
        }
    }

private:
    double fs = 48000.0;
    std::array<dsp::DelayBuffer, 2> line;
    std::array<dsp::Svf, 2> hp, lp;
    Lfo wow, flut;
    dsp::Noise rng;
    float drop = 1, dropT = 0, env = 0;
    int dropLeft = 0;
};

// ===========================================================================
// Polyphonic shifter with a second voice, wobbly tracking and pitch-in-feedback "magic" (Rainbow Machine style).
class PrismEngine : public PedalEngine
{
public:
    void prepare (double sr, int) override { fs = sr; for (auto& s : sh) s.prepare (sr); reset(); }
    void reset() override { for (auto& s : sh) s.reset(); fbS = 0; wobble = 0; target = 0; cnt = 0; toneL.reset(); toneR.reset(); }
    void process (float* L, float* R, int n, const float* v, const PedalContext&) override
    {
        // v: pitch, primary, secondary, tracking, tone, magic
        static constexpr float st[] = { -12, -7, -5, -2, 0.12f, 2, 3, 4, 5, 7, 12 };
        const float semi = st[juce::jlimit (0, 10, juce::roundToInt (v[0]))];
        const float prim = v[1] * 1.3f, sec = v[2] * 1.0f, track = v[3], magic = v[5] * 0.85f;
        const float hz = expMap (v[4], 1200.0f, 16000.0f);
        toneL.setCutoff (hz, fs); toneR.setCutoff (hz, fs);
        for (int i = 0; i < n; ++i)
        {
            // low Tracking: the pitch wanders and lags like an old tracker
            if (++cnt >= 256) { cnt = 0; target = rng.next() * (1.0f - track) * 0.6f; }
            wobble += 0.002f * (target - wobble);
            const float m = 0.5f * (L[i] + R[i]);
            const float a = sh[0].process (m + fbS * magic, semis (semi + wobble));
            const float b = sh[1].process (m, semis (semi + 12.0f + wobble * 1.5f));
            fbS = dsp::softClip (a);
            const float wl = toneL.process (a * prim + b * sec * 0.6f);
            const float wr = toneR.process (a * prim + b * sec * 1.0f);
            L[i] = L[i] + wl;
            R[i] = R[i] + wr;
        }
    }

private:
    double fs = 48000.0;
    std::array<dsp::Shifter, 2> sh;
    dsp::OnePoleLP toneL, toneR;
    dsp::Noise rng;
    float fbS = 0, wobble = 0, target = 0;
    int cnt = 0;
};

template <typename E> std::function<std::unique_ptr<PedalEngine>()> make() { return [] { return std::make_unique<E>(); }; }
} // namespace

// ===========================================================================
void addModPedalsBatch3 (std::vector<PedalDef>& out)
{
    // ---- Strymon Mobius: twelve machines ------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_mobius"; d.name = "Twelve Loop"; d.category = "Modulation"; d.colour = hex (0xff3d3456);
        d.info = basedOn ("Strymon Mobius", "twelve modulation machines - Chorus, Flanger, Rotary, Vibe, Phaser, Filter, Formant, "
                                            "Vintage Trem, Pattern Trem, AutoSwell, Destroyer, Quadrature - with Speed, Depth, Level and two "
                                            "per-machine parameters.");
        const juce::StringArray types { "Chorus", "Flanger", "Rotary", "Vibe", "Phaser", "Filter", "Formant", "Vintage Trem",
                                        "Pattern Trem", "AutoSwell", "Destroyer", "Quadrature" };
        d.params = { choice ("type", "Type", types, 0), knob ("speed", "Speed", 0.4f), knob ("depth", "Depth", 0.55f),
                     knob ("level", "Level", 0.5f), knob ("p1", "Param 1", 0.4f), knob ("p2", "Param 2", 0.5f) };
        static constexpr int map[] = { mmChorus, mmFlanger, mmRotary, mmUniV, mmPhaser, mmFilter, mmFormant, mmTremolo,
                                       mmPatternTrem, mmSlowGear, mmDestroyer, mmQuadrature };
        d.make = multiMod ([] (const float* v)
        {
            MMParams p;
            p.type = map[juce::jlimit (0, 11, juce::roundToInt (v[0]))];
            p.rate = v[1]; p.depth = v[2]; p.level = v[3]; p.a = v[4]; p.c = v[5]; p.b = 0.75f;
            return p;
        });
        d.face = []
        {
            auto s = box (300, 200, hex (0xff3d3456), whiteC, 8);
            s.finish = Finish::metal;
            s.screens.push_back ({ { 100, 14, 100, 22 }, {}, "type", hex (0xff9fd2ff) });
            s.knob ("type", "TYPE", 40, 30, 11, KnobStyle::skirt);
            s.knob ("speed", "SPEED", 50, 88, 11);
            s.knob ("depth", "DEPTH", 100, 88, 11);
            s.knob ("level", "LEVEL", 150, 88, 11);
            followType (s.knob ("p1", "PARAM 1", 200, 88, 11), 0, map, 12);
            followType (s.knob ("p2", "PARAM 2", 250, 88, 11), 2, map, 12);
            s.title ("TWELVE LOOP", 150, 134, 11, 160).colour = whiteC;
            s.led (50, 150);
            s.stomp (50, 176, 11, "ON / OFF");
            auto& b = s.stomp (150, 176, 11, "A / B"); b.bypass = false;
            auto& t = s.stomp (250, 176, 11, "TAP"); t.bypass = false;
            return s;
        };
        out.push_back (d);
    }

    // ---- EHX Mod 11 ---------------------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_mod11"; d.name = "Modulus 11"; d.category = "Modulation"; d.colour = hex (0xffb9bcc0);
        d.info = basedOn ("Electro-Harmonix Mod 11", "eleven modulation effects in a small box: Tremolo, Harmonic Trem, Vibrato, "
                                                     "Uni-Vibe, Chorus, Rotary, Flanger, Thru-Zero Flanger, Phaser, Pitch Shift, Filter. "
                                                     "Rate, Depth, Volume and Colour.");
        const juce::StringArray types { "Tremolo", "Harmonic Trem", "Vibrato", "Uni-Vibe", "Chorus", "Rotary", "Flanger",
                                        "Thru-Zero", "Phaser", "Pitch Shift", "Filter" };
        d.params = { choice ("type", "Type", types, 4), knob ("rate", "Rate", 0.4f), knob ("depth", "Depth", 0.55f),
                     knob ("volume", "Volume", 0.5f), knob ("colour", "Colour", 0.4f) };
        static constexpr int map[] = { mmTremolo, mmHarmTrem, mmVibrato, mmUniV, mmChorus, mmRotary, mmFlanger, mmTzf,
                                       mmPhaser, mmPitchShift, mmFilter };
        d.make = multiMod ([] (const float* v)
        {
            MMParams p;
            p.type = map[juce::jlimit (0, 10, juce::roundToInt (v[0]))];
            p.rate = v[1]; p.depth = v[2]; p.level = v[3]; p.a = v[4]; p.b = 0.7f; p.c = 0.55f;
            return p;
        });
        d.face = []
        {
            auto s = box (120, 240, hex (0xffb9bcc0), hex (0xff1f3f86), 9);
            s.finish = Finish::metal;
            auto& t = s.knob ("type", {}, 60, 44, 13, KnobStyle::skirt);
            t.ticks = false;
            s.dialLabels (t, { "TREM", "HARM", "VIB", "UNI", "CHOR", "ROT", "FLNG", "TZF", "PHAS", "PITCH", "FILT" }, 4.8f, 16.0f);
            s.knob ("rate", "RATE", 26, 104, 9, KnobStyle::black);
            s.knob ("depth", "DEPTH", 60, 104, 9, KnobStyle::black);
            s.knob ("volume", "VOL", 94, 104, 9, KnobStyle::black);
            followType (s.knob ("colour", "COLOUR", 60, 140, 8, KnobStyle::mini), 0, map, 11);
            s.title ("MODULUS 11", 60, 172, 11, 100).colour = hex (0xff1f3f86);
            s.led (60, 190);
            s.stomp (60, 216, 11);
            return s;
        };
        out.push_back (d);
    }

    // ---- UAFX Astra ---------------------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_astra"; d.name = "Astral Mod"; d.category = "Modulation"; d.colour = hex (0xffe6dcc6);
        d.info = basedOn ("UAFX Astra Modulation Machine", "three classic machines: a bucket-brigade chorus (or vibrato), a tape-style "
                                                            "flanger (or doubler) and a 60s amp tremolo (sine or square). Rate, Depth, Mix.");
        d.params = { knob ("rate", "Rate", 0.4f), knob ("depth", "Depth", 0.55f), knob ("mix", "Mix", 0.55f),
                     choice ("machine", "Machine", { "Chorus", "Flanger", "Trem" }, 0), choice ("variant", "Variant", { "A", "B" }, 0) };
        d.make = multiMod ([] (const float* v)
        {
            const int mach = juce::roundToInt (v[3]);
            const bool alt = v[4] > 0.5f;
            MMParams p;
            p.type = mach == 0 ? (alt ? mmVibrato : mmChorus) : mach == 1 ? (alt ? mmDimension : mmFlanger) : mmTremolo;
            p.rate = v[0]; p.depth = v[1]; p.c = v[2]; p.level = 0.5f; p.b = 0.65f;
            p.a = mach == 2 ? (alt ? 1.0f : 0.0f) : (mach == 1 ? 0.55f : 0.4f);
            if (mach == 2) p.depth = v[1] * (0.4f + 0.6f * v[2]);
            return p;
        });
        d.face = []
        {
            auto s = box (140, 250, hex (0xffe6dcc6), inkC, 10);
            s.knob ("rate", "RATE", 30, 46, 12, KnobStyle::cream);
            s.knob ("depth", "DEPTH", 70, 46, 12, KnobStyle::cream);
            s.knob ("mix", "MIX", 110, 46, 12, KnobStyle::cream);
            s.toggle ({}, 46, 112, choicePositions ("machine", { "CHO", "FLG", "TRM" }));
            s.toggle ({}, 104, 112, choicePositions ("variant", { "A", "B" }));
            s.title ("ASTRAL", 70, 156, 15, 116).colour = inkC;
            s.text ("MODULATION", 70, 170, 6, inkC, false);
            s.led (70, 192);
            s.stomp (70, 222, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Walrus Mako M1 -----------------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_mako"; d.name = "Reef M1"; d.category = "Modulation"; d.colour = hex (0xff2f5f86);
        d.info = basedOn ("Walrus Audio Mako M1", "high-fidelity modulation: Chorus, Phaser, Tremolo, Vibrato, Rotary and Filter, with "
                                                  "Rate, Depth, Volume, Tweak (the per-program extra), Tone and a Lo-Fi control.");
        d.params = { choice ("program", "Program", { "Chorus", "Phaser", "Tremolo", "Vibrato", "Rotary", "Filter" }, 0),
                     knob ("rate", "Rate", 0.4f), knob ("depth", "Depth", 0.55f), knob ("volume", "Volume", 0.5f),
                     knob ("tweak", "Tweak", 0.4f), knob ("tone", "Tone", 0.65f), knob ("lofi", "Lo-Fi", 0.0f) };
        static constexpr int map[] = { mmChorus, mmPhaser, mmTremolo, mmVibrato, mmRotary, mmFilter };
        d.make = multiMod ([] (const float* v)
        {
            MMParams p;
            p.type = map[juce::jlimit (0, 5, juce::roundToInt (v[0]))];
            p.rate = v[1]; p.depth = v[2]; p.level = v[3]; p.a = v[4]; p.b = v[5]; p.c = 0.6f; p.lofi = v[6];
            return p;
        });
        d.face = []
        {
            auto s = sixKnobBox (hex (0xff2f5f86), creamC, KnobStyle::black,
                                 { { "rate", "RATE" }, { "depth", "DEPTH" }, { "volume", "VOL" },
                                   { "tweak", "TWEAK" }, { "tone", "TONE" }, { "lofi", "LO-FI" } });
            for (auto& k : s.knobs)
                if (k.param == "tweak") followType (k, 0, map, 6, "program");
            s.toggle ({}, 70, 142, choicePositions ("program", { "CH", "PH", "TR", "VB", "RO", "FL" }));
            s.title ("REEF", 70, 176, 16, 116).colour = creamC;
            s.text ("M1", 70, 189, 6.5f, creamC, false);
            s.led (70, 203);
            s.stomp (70, 228, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- EQD Rainbow Machine ------------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_rainbow"; d.name = "Prism Engine"; d.category = "Modulation"; d.colour = hex (0xffd9d2e8);
        d.info = basedOn ("EarthQuaker Devices Rainbow Machine", "a strange polyphonic pitch shifter: Pitch interval, Primary (shifted "
                                                                 "voice), Secondary (a voice an octave above it), Tracking (low = wobbly, "
                                                                 "lagging pitch), Tone and Magic (the shifted sound fed back into itself).");
        d.params = { choice ("pitch", "Pitch", { "-1 Oct", "-5th", "-4th", "-2nd", "Detune", "+2nd", "+m3rd", "+3rd", "+4th", "+5th", "+1 Oct" }, 8),
                     knob ("primary", "Primary", 0.6f), knob ("secondary", "Secondary", 0.2f), knob ("tracking", "Tracking", 0.7f),
                     knob ("tone", "Tone", 0.6f), knob ("magic", "Magic", 0.15f) };
        d.make = make<PrismEngine>();
        d.face = []
        {
            auto s = sixKnobBox (hex (0xffd9d2e8), inkC, KnobStyle::black,
                                 { { "tracking", "TRACKING" }, { "tone", "TONE" }, { "magic", "MAGIC" },
                                   { "pitch", "PITCH" }, { "primary", "PRIMARY" }, { "secondary", "SECONDARY" } });
            s.knobs[3].style = KnobStyle::skirt;
            s.title ("PRISM", 70, 150, 17, 116).colour = hex (0xff7a3fa8);
            s.text ("ENGINE", 70, 164, 6.5f, inkC, false);
            s.led (70, 192, hex (0xff6ad0ff));
            s.stomp (70, 222, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Asheville Music Tools ACV-1 ----------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_acv1"; d.name = "Bucket Line 1"; d.category = "Modulation"; d.colour = hex (0xff2f4a3c);
        d.info = basedOn ("Asheville Music Tools ACV-1", "one long bucket-brigade line (3-59 ms) for chorus, vibrato, flanger and comb "
                                                         "sounds: Time, Rate, Amount, Feedback, a tilt Tone and Mix, with Phase and Wave switches.");
        d.params = { knob ("time", "Time", 0.35f), knob ("rate", "Rate", 0.35f), knob ("amount", "Amount", 0.5f),
                     knob ("feedback", "Feedback", 0.3f), knob ("tone", "Tone", 0.5f), knob ("mix", "Mix", 0.5f),
                     toggle ("phase", "Phase Invert", false), choice ("wave", "Wave", { "Tri", "Sine", "Square" }, 0) };
        d.make = make<BbdModEngine>();
        d.face = []
        {
            auto s = sixKnobBox (hex (0xff2f4a3c), creamC, KnobStyle::chicken,
                                 { { "time", "TIME" }, { "rate", "RATE" }, { "amount", "AMOUNT" },
                                   { "feedback", "FDBK" }, { "tone", "TONE" }, { "mix", "MIX" } });
            s.toggle ({}, 40, 134, togglePositions ("phase", "+", "-"));
            s.toggle ({}, 100, 134, choicePositions ("wave", { "TRI", "SIN", "SQR" }));
            s.title ("BUCKET LINE", 70, 166, 12, 116).colour = creamC;
            s.led (70, 194);
            s.stomp (70, 224, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Intrepid Audio Crossflow -------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_crossflow"; d.name = "Cross Current"; d.category = "Modulation"; d.colour = hex (0xff1e1e22);
        d.info = basedOn ("Intrepid Audio Crossflow", "stereo tremolo: Rate, Depth, nine wave shapes plus random, Volume (up to a "
                                                      "+10 dB boost), Spread between the sides and a second LFO that sweeps the rate.");
        d.params = { knob ("rate", "Rate", 0.45f), knob ("depth", "Depth", 0.6f),
                     choice ("shape", "Shape", { "Sine", "Triangle", "Square", "Ramp Up", "Ramp Down", "Pulse", "Peak", "Steps", "Bounce", "Random" }, 0),
                     knob ("volume", "Volume", 0.4f), knob ("spread", "Spread", 0.0f), knob ("lfoRate", "LFO Rate", 0.3f),
                     knob ("lfoDepth", "LFO Depth", 0.0f) };
        d.make = make<CrossTremEngine>();
        d.face = []
        {
            auto s = sixKnobBox (hex (0xff1e1e22), hex (0xffe8c26a), KnobStyle::metal,
                                 { { "rate", "RATE" }, { "depth", "DEPTH" }, { "volume", "VOLUME" },
                                   { "spread", "SPREAD" }, { "lfoRate", "L.RATE" }, { "lfoDepth", "L.DEPTH" } });
            auto& sh = s.knob ("shape", {}, 70, 150, 9, KnobStyle::skirt);
            sh.ticks = false;
            s.dialLabels (sh, { "SIN", "TRI", "SQR", "UP", "DN", "PLS", "PK", "STP", "BNC", "RND" }, 5.2f, 15.0f);
            s.title ("CROSS CURRENT", 70, 184, 10, 116).colour = hex (0xffe8c26a);
            s.led (70, 202);
            s.stomp (70, 224, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- EHX Adrian Belew Echoflanger ---------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_echoflanger"; d.name = "Echo Flange"; d.category = "Modulation"; d.colour = hex (0xffeeece6);
        d.info = basedOn ("Electro-Harmonix Echoflanger", "flanger, chorus and slap-back echo with a resonant filter matrix: Feedback, "
                                                          "Rate, Width, Tune, Volume, Blend and six modes (Filter Matrix, Flange, Chorus, Slap Back, "
                                                          "Chorus + Flange, Slap Back + Filter Matrix).");
        d.params = { knob ("feedback", "Feedback", 0.5f), knob ("rate", "Rate", 0.3f), knob ("width", "Width", 0.6f),
                     knob ("tune", "Tune", 0.4f), knob ("volume", "Volume", 0.5f), knob ("blend", "Blend", 0.6f),
                     choice ("mode", "Mode", { "Filter Matrix", "Flange", "Chorus", "Slap Back", "Chorus+Flange", "Slap+Matrix" }, 1) };
        d.make = make<EchoFlangeEngine>();
        d.face = []
        {
            auto s = sixKnobBox (hex (0xffeeece6), hex (0xffc0282a), KnobStyle::black,
                                 { { "feedback", "FEEDBACK" }, { "rate", "RATE" }, { "width", "WIDTH" },
                                   { "tune", "TUNE" }, { "volume", "VOLUME" }, { "blend", "BLEND" } });
            auto& m = s.knob ("mode", {}, 70, 150, 9, KnobStyle::skirt);
            m.ticks = false;
            s.dialLabels (m, { "MTRX", "FLNG", "CHOR", "SLAP", "C+F", "S+M" }, 5.2f, 15.0f);
            s.title ("ECHO FLANGE", 70, 184, 12, 116).colour = hex (0xffc0282a);
            s.led (70, 202);
            s.stomp (70, 224, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Chase Bliss Generation Loss MKII -----------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_genloss"; d.name = "Copy Of A Copy"; d.category = "Modulation"; d.colour = hex (0xff8fb6b0);
        d.info = basedOn ("Chase Bliss Generation Loss MKII", "a worn tape / VHS machine: Wow, Flutter, Saturate, Failure (hiss and "
                                                              "dropouts), machine Model (its EQ), Volume and a Dry blend.");
        d.params = { knob ("wow", "Wow", 0.35f), knob ("flutter", "Flutter", 0.3f), knob ("sat", "Saturate", 0.3f),
                     knob ("failure", "Failure", 0.2f),
                     choice ("model", "Model", { "Studio", "Cassette", "Dictaphone", "VHS", "Answering", "Broken" }, 1),
                     knob ("volume", "Volume", 0.5f), knob ("dry", "Dry", 0.0f) };
        d.make = make<TapeLossEngine>();
        d.face = []
        {
            auto s = sixKnobBox (hex (0xff8fb6b0), inkC, KnobStyle::cream,
                                 { { "wow", "WOW" }, { "volume", "VOLUME" }, { "model", "MODEL" },
                                   { "flutter", "FLUTTER" }, { "sat", "SATURATE" }, { "failure", "FAILURE" } });
            s.knobs[2].style = KnobStyle::skirt;
            s.knob ("dry", "DRY", 70, 138, 7, KnobStyle::mini);
            s.title ("COPY OF A COPY", 70, 174, 10.5f, 116).colour = inkC;
            s.led (70, 194);
            s.stomp (70, 224, 12);
            return s;
        };
        out.push_back (d);
    }
}

} // namespace vfx::pedals
