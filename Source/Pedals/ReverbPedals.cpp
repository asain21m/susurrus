// Reverb pedals. Voicings are built from manuals, schematics and published descriptions of the
// originals (not from measurements). Product names belong to their owners; no affiliation.
#include "PedalBlock.h"
#include "../Dsp/PedalDsp.h"


namespace vfx::pedals
{
using namespace vfx::ui;
using vfx::dsp::ReverbCore;
using Algo = ReverbCore::Algo;

namespace
{
const juce::Colour inkC { 0xff1b140f }, creamC { 0xffefe2bd }, whiteC { 0xfff4f1ea };
juce::Colour hex (juce::uint32 c) { return juce::Colour (c); }
juce::String basedOn (const char* what, const char* desc)
{
    return juce::String ("Based on ") + what + ": " + desc + " (Product names belong to their owners; no affiliation.)";
}

// Engine: ReverbCore + a mapping from the pedal's knobs to the core settings.
using CoreMap = std::function<void (const float* v, ReverbCore::Settings& s)>;
class CoreEngine : public PedalEngine
{
public:
    explicit CoreEngine (CoreMap m) : map (std::move (m)) {}
    void prepare (double sr, int maxBlock) override { core.prepare (sr, maxBlock); }
    void reset() override { core.reset(); }
    void process (float* L, float* R, int n, const float* v, const PedalContext& ctx) override
    {
        ReverbCore::Settings s;
        map (v, s);
        core.process (L, R, n, s, ctx.tails ? 0.0f : 1.0f);
    }

private:
    CoreMap map;
    ReverbCore core;
};
std::function<std::unique_ptr<PedalEngine>()> core (CoreMap m)
{
    return [m] { return std::make_unique<CoreEngine> (m); };
}

// dry / wet law of a single "blend" knob: equal-ish power, dry dips gently at the top
void blend (ReverbCore::Settings& s, float knob, float wetMax = 1.15f)
{
    s.mix = knob * wetMax;
    s.dryLevel = 1.0f - 0.45f * knob * knob;
}

// ---------------------------------------------------------------------------
// Afterneath-style cloud: a swarm of short taps in a diffused feedback loop.
class CloudEngine : public PedalEngine
{
public:
    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        for (auto& b : buf) b.allocate ((int) (1.6 * sr));
        for (auto& c : diff) for (auto& ap : c) ap.allocate ((int) (0.05 * sr));
        for (auto& t : tapMs) t.setTime (900.0f, sr);
        for (auto& t : tapMs) t.snap (100.0f);
        reset();
    }
    void reset() override
    {
        for (auto& b : buf) b.clear();
        for (auto& c : diff) for (auto& ap : c) ap.clear();
        for (auto& d : damp) d.reset();
        for (auto& h : hp) h.reset();
    }
    // v: length, diffuse, dampen, drag, reflect, mix
    void process (float* L, float* R, int n, const float* v, const PedalContext& ctx) override
    {
        using namespace vfx::dsp;
        const float length = expMap (v[0], 15.0f, 380.0f);
        const float diffG = 0.2f + 0.55f * v[1];
        for (auto& d : damp) d.set (expMap (1.0f - v[2], 1200.0f, 14000.0f), 0.6f, sr);
        for (auto& h : hp) h.set (90.0f, 0.6f, sr);
        const float drag = v[3];
        const float fb = std::min (0.985f, 0.35f + 0.68f * v[4]);
        const float wet = v[5] * 0.8f, dry = 1.0f - 0.5f * v[5] * v[5];
        static constexpr float ratio[kTaps] = { 1.0f, 1.31f, 1.62f, 1.9f, 2.27f, 2.61f, 3.03f, 3.4f };
        const float input = ctx.tails ? 0.0f : 1.0f;

        for (int i = 0; i < n; ++i)
        {
            float tapsL = 0, tapsR = 0;
            for (int k = 0; k < kTaps; ++k)
            {
                // drag spreads the taps apart; the slow smoothing makes knob moves warp the pitch
                const float target = length * (1.0f + (ratio[k] - 1.0f) * (0.25f + 1.5f * drag));
                const float ms = tapMs[(size_t) k].next (target);
                const float d = std::min (ms * 0.001f * (float) sr, (float) buf[0].capacity() - 8.0f);
                const float g = 1.0f / (1.0f + 0.25f * (float) k);
                tapsL += buf[0].readLinear (d) * g * ((k & 1) ? 0.6f : 1.0f);
                tapsR += buf[1].readLinear (d * 1.013f) * g * ((k & 1) ? 1.0f : 0.6f);
            }
            tapsL *= 0.74f; tapsR *= 0.74f;
            float a = tapsL, b = tapsR;
            for (int j = 0; j < 4; ++j)
            {
                a = diff[0][(size_t) j].process (a, diffG, kDiff[j] * (float) sr * 0.001f);
                b = diff[1][(size_t) j].process (b, diffG, kDiff[j] * 1.09f * (float) sr * 0.001f);
            }
            a = hp[0].highpass (damp[0].lowpass (a));
            b = hp[1].highpass (damp[1].lowpass (b));
            buf[0].push (softClip (L[i] * input + b * fb));
            buf[1].push (softClip (R[i] * input + a * fb));
            L[i] = L[i] * dry + a * wet;
            R[i] = R[i] * dry + b * wet;
        }
    }

private:
    static constexpr int kTaps = 8;
    static constexpr float kDiff[4] = { 4.3f, 7.9f, 13.1f, 21.7f };
    double sr = 48000;
    std::array<vfx::dsp::DelayBuffer, 2> buf;
    std::array<std::array<vfx::dsp::TapAllpass, 4>, 2> diff;
    std::array<vfx::dsp::Smooth, kTaps> tapMs;
    std::array<vfx::dsp::Svf, 2> damp, hp;
};

FKnob& k (FaceSpec& s, const char* param, const char* label, float x, float y, float r, KnobStyle st = KnobStyle::black)
{
    return s.knob (param, label, x, y, r, st);
}
} // namespace

// ===========================================================================
void addReverbPedals (std::vector<PedalDef>& out)
{
    // ---- Holy Grail Nano: one knob + Spring / Hall / Flerb -------------------------------
    {
        PedalDef d;
        d.typeId = "p_grail"; d.name = "Grail Verb"; d.category = "Reverb"; d.colour = hex (0xffb52a22);
        d.info = basedOn ("EHX Holy Grail Nano", "one Reverb knob, Spring / Hall / Flerb (flanged reverb).");
        d.params = { knob ("reverb", "Reverb", 0.4f), choice ("mode", "Mode", { "Spring", "Hall", "Flerb" }, 1) };
        d.make = core ([] (const float* v, ReverbCore::Settings& s)
        {
            const int m = juce::roundToInt (v[1]);
            s.algo = m == 0 ? Algo::spring : Algo::hall;
            s.decay = m == 0 ? 1.8f : 3.4f;
            s.size = m == 0 ? 0.55f : 0.8f;
            s.dampHz = m == 0 ? 4200.0f : 6500.0f;
            s.lowCutHz = m == 0 ? 260.0f : 110.0f;
            s.toneHz = m == 0 ? 5200.0f : 9000.0f;
            s.predelayMs = m == 0 ? 0.0f : 18.0f;
            s.flerb = m == 2 ? 0.85f : 0.0f;
            s.mod = 0.25f;
            blend (s, v[0], 1.25f);
        });
        d.face = []
        {
            auto s = box (120, 214, hex (0xffc9c7c0), hex (0xffb52a22), 9);
            s.finish = Finish::metal;
            k (s, "reverb", "REVERB", 60, 54, 19, KnobStyle::black);
            s.title ("GRAIL", 60, 104, 17, 104).colour = hex (0xffb52a22);
            s.text ("REVERB", 60, 117, 6.0f, inkC, false);
            s.toggle ({}, 60, 140, choicePositions ("mode", { "SPRING", "HALL", "FLERB" }));
            s.led (60, 166);
            s.stomp (60, 192, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Hall of Fame 2: Decay / Tone / Level, 10-way mode, pre-delay switch ---------------
    {
        PedalDef d;
        d.typeId = "p_fame"; d.name = "Hall Of Glory"; d.category = "Reverb"; d.colour = hex (0xff9a2027);
        d.info = basedOn ("TC Electronic Hall of Fame 2", "Decay, Tone, Level, ten reverb types, short / long pre-delay, trails.");
        d.params = { knob ("decay", "Decay", 0.5f), knob ("tone", "Tone", 0.5f), knob ("level", "Level", 0.45f),
                     choice ("type", "Type", { "Spring", "Hall", "Room", "Church", "Plate", "Lo-Fi", "Mod", "Tile", "Shimmer", "Ambient" }, 1),
                     choice ("pre", "Pre-Delay", { "Short", "Long" }, 0), toggle ("trails", "Trails", true) };
        d.tailsParam = "trails";
        d.make = core ([] (const float* v, ReverbCore::Settings& s)
        {
            static constexpr Algo algos[] = { Algo::spring, Algo::hall, Algo::room, Algo::church, Algo::plate,
                                              Algo::lofi, Algo::mod, Algo::tile, Algo::hall, Algo::ambient };
            static constexpr float maxDecay[] = { 4, 9, 3, 12, 7, 6, 9, 2.5f, 14, 18 };
            const int t = juce::roundToInt (v[3]);
            s.algo = algos[t];
            s.decay = 0.3f + v[0] * v[0] * maxDecay[t];
            s.size = 0.3f + 0.7f * v[0];
            s.toneHz = vfx::dsp::expMap (v[1], 1800.0f, 15000.0f);
            s.dampHz = vfx::dsp::expMap (v[1], 2500.0f, 12000.0f);
            s.lowCutHz = t == 0 ? 250.0f : 90.0f;
            s.lofi = t == 5 ? 0.7f : 0.0f;
            s.shimmer = t == 8 ? 0.55f : 0.0f;
            s.mod = t == 6 ? 0.8f : 0.25f;
            s.predelayMs = (v[4] > 0.5f ? 90.0f : 12.0f) * (t == 7 ? 0.3f : 1.0f);
            s.mix = 1.0f; s.wetLevel = v[2] * 1.3f; s.dryLevel = 1.0f;
        });
        d.face = []
        {
            auto s = box (140, 250, hex (0xff9a2027), whiteC, 10);
            k (s, "decay", "DECAY", 30, 40, 11);
            k (s, "tone", "TONE", 70, 40, 11);
            k (s, "level", "LEVEL", 110, 40, 11);
            auto& sel = k (s, "type", {}, 70, 106, 14, KnobStyle::skirt);
            sel.ticks = false;
            s.dialLabels (sel, { "SPRING", "HALL", "ROOM", "CHURCH", "PLATE", "LO-FI", "MOD", "TILE", "SHIM", "AMB" }, 5.4f, 18.0f);
            s.title ("HALL OF GLORY", 70, 152, 9.5f, 118).colour = whiteC;
            s.toggle ("PRE-DELAY", 112, 184, choicePositions ("pre", { "S", "L" }));
            s.toggle ("TRAILS", 28, 184, togglePositions ("trails", "OFF", "ON"));
            s.led (70, 186);
            s.stomp (70, 220, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- RV-6: E.Level / Tone / Time / Mode -------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_rv6"; d.name = "Compact Verb 6"; d.category = "Reverb"; d.colour = hex (0xff2f3f6e);
        d.info = basedOn ("Boss RV-6", "E.Level, Tone, Time and eight modes incl. +Delay, Shimmer and Dynamic.");
        d.params = { knob ("level", "E.Level", 0.45f), knob ("tone", "Tone", 0.5f), knob ("time", "Time", 0.5f),
                     choice ("mode", "Mode", { "Hall", "Plate", "Room", "Spring", "Modulate", "+Delay", "Shimmer", "Dynamic" }, 0) };
        d.make = core ([] (const float* v, ReverbCore::Settings& s)
        {
            const int m = juce::roundToInt (v[3]);
            static constexpr Algo algos[] = { Algo::hall, Algo::plate, Algo::room, Algo::spring, Algo::mod, Algo::hall, Algo::ambient, Algo::hall };
            static constexpr float maxDecay[] = { 8, 6, 2.5f, 4, 9, 7, 14, 6 };
            s.algo = algos[m];
            s.decay = 0.4f + v[2] * v[2] * maxDecay[m];
            s.size = 0.25f + 0.75f * v[2];
            s.toneHz = vfx::dsp::expMap (v[1], 2000.0f, 14000.0f);
            s.dampHz = vfx::dsp::expMap (v[1], 2800.0f, 11000.0f);
            s.lowCutHz = m == 3 ? 280.0f : 100.0f;
            s.predelayMs = m == 2 ? 4.0f : 20.0f;
            if (m == 5) { s.echoMs = 250 + 350 * v[2]; s.echoFb = 0.35f; s.echoMix = 0.8f; }
            if (m == 6) { s.shimmer = 0.6f; }
            if (m == 7) { s.duck = 0.8f; }
            if (m == 4) { s.chorus = 0.6f; }
            s.mix = 1.0f; s.wetLevel = v[0] * 1.3f;
        });
        d.face = []
        {
            auto s = bossCompact (hex (0xff2f3f6e), creamC, "REVERB  RV-6",
                                  { { "level", "E.LEVEL" }, { "tone", "TONE" }, { "time", "TIME" }, { "mode", "MODE" } });
            s.knobs[3].style = KnobStyle::skirt;
            s.texts.back().text = "VERB  CV-6";
            return s;
        };
        out.push_back (d);
    }

    // ---- Eterna Gold (modified): Mix / Shimmer / Decay + Swell ----------------------------
    {
        PedalDef d;
        d.typeId = "p_eterna"; d.name = "Eternal Gold"; d.category = "Reverb"; d.colour = hex (0xffc9a24a);
        d.info = basedOn ("Mr. Black Eterna Gold Modified", "huge shimmer pad with up to a minute of decay, octave voices and a swell switch.");
        d.params = { knob ("mix", "Mix", 0.45f), knob ("shimmer", "Shimmer", 0.5f), knob ("decay", "Decay", 0.6f),
                     choice ("voice", "Voice", { "Oct", "2 Oct", "Oct+5th" }, 0), toggle ("swell", "Swell", false) };
        d.make = core ([] (const float* v, ReverbCore::Settings& s)
        {
            s.algo = Algo::ambient;
            s.decay = vfx::dsp::expMap (v[2], 2.0f, 60.0f);
            s.size = 0.9f;
            s.dampHz = 7500; s.toneHz = 11000; s.lowCutHz = 160;
            s.mod = 0.45f;
            s.predelayMs = 25;
            s.shimmer = v[1];
            const int voice = juce::roundToInt (v[3]);
            s.shimmerRatio = voice == 1 ? 4.0f : 2.0f;
            s.shimmerRatio2 = voice == 2 ? 1.4983f : 0.0f;
            s.swell = v[4] > 0.5f ? 0.55f : 0.0f;
            blend (s, v[0], 1.3f);
        });
        d.face = []
        {
            auto s = box (140, 250, hex (0xffd2ad55), inkC, 10);
            s.finish = Finish::gold;
            k (s, "mix", "MIX", 30, 46, 12, KnobStyle::cream);
            k (s, "shimmer", "SHIMMER", 70, 46, 12, KnobStyle::cream);
            k (s, "decay", "DECAY", 110, 46, 12, KnobStyle::cream);
            s.toggle ("VOICE", 46, 120, choicePositions ("voice", { "8VA", "15MA", "8+5" }));
            s.toggle ("SWELL", 104, 120, togglePositions ("swell", "OFF", "ON"));
            s.title ("ETERNAL", 70, 160, 15, 116).colour = inkC;
            s.text ("GOLD", 70, 174, 7, inkC, false);
            s.led (70, 192, hex (0xff4aa8ff));
            s.stomp (70, 222, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Topanga: 6G15-style spring with a tube driver ---------------------------------------
    {
        PedalDef d;
        d.typeId = "p_topanga"; d.name = "Canyon Spring"; d.category = "Reverb"; d.colour = hex (0xff3a8c88);
        d.info = basedOn ("Catalinbread Topanga", "6G15 spring reverb unit: Dwell drives the tank, Tone, Mix and Volume.");
        d.params = { knob ("dwell", "Dwell", 0.5f), knob ("tone", "Tone", 0.55f), knob ("mix", "Mix", 0.4f), knob ("volume", "Volume", 0.5f) };
        d.make = core ([] (const float* v, ReverbCore::Settings& s)
        {
            s.algo = Algo::spring;
            s.preDrive = 0.15f + 0.7f * v[0];
            s.decay = 1.4f + 2.2f * v[0];
            s.size = 0.35f;
            s.diffusion = 0.55f + 0.4f * v[0];   // more drip at high dwell
            s.dampHz = vfx::dsp::expMap (v[1], 1800.0f, 6500.0f);
            s.toneHz = vfx::dsp::expMap (v[1], 2200.0f, 8000.0f);
            s.lowCutHz = 320;
            const float vol = vfx::dsp::dbToGain (-12.0f + 24.0f * v[3]);
            s.mix = v[2] * 1.3f; s.wetLevel = vol; s.dryLevel = (1.0f - 0.6f * v[2] * v[2]) * vol;
        });
        d.face = []
        {
            auto s = box (140, 250, hex (0xff3a8c88), creamC, 10);
            k (s, "dwell", "DWELL", 34, 46, 13, KnobStyle::chicken);
            k (s, "tone", "TONE", 106, 46, 13, KnobStyle::chicken);
            k (s, "mix", "MIX", 34, 106, 13, KnobStyle::chicken);
            k (s, "volume", "VOLUME", 106, 106, 13, KnobStyle::chicken);
            s.title ("CANYON", 70, 158, 15, 116).colour = creamC;
            s.text ("SPRING REVERB", 70, 172, 6, creamC, false);
            s.led (70, 192);
            s.stomp (70, 222, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Polara: Level / Liveliness / Decay + 7 types + tails --------------------------------
    {
        PedalDef d;
        d.typeId = "p_polara"; d.name = "Polar Verb"; d.category = "Reverb"; d.colour = hex (0xff28365e);
        d.info = basedOn ("DigiTech Polara", "seven Lexicon-style reverbs: Room, Plate, Reverse, Modulated, Halo, Hall, Spring; Liveliness and tails.");
        d.params = { knob ("level", "Level", 0.45f), knob ("live", "Liveliness", 0.5f), knob ("decay", "Decay", 0.5f),
                     choice ("type", "Type", { "Room", "Plate", "Reverse", "Mod", "Halo", "Hall", "Spring" }, 5),
                     toggle ("tails", "Tails", true) };
        d.tailsParam = "tails";
        d.make = core ([] (const float* v, ReverbCore::Settings& s)
        {
            const int t = juce::roundToInt (v[3]);
            static constexpr Algo algos[] = { Algo::room, Algo::plate, Algo::hall, Algo::mod, Algo::hall, Algo::hall, Algo::spring };
            static constexpr float maxDecay[] = { 2.5f, 6, 4, 9, 12, 10, 4 };
            s.algo = algos[t];
            s.decay = 0.4f + v[2] * v[2] * maxDecay[t];
            s.size = 0.3f + 0.7f * v[2];
            // liveliness: early reflections + brightness
            s.diffusion = 0.45f + 0.5f * v[1];
            s.dampHz = vfx::dsp::expMap (v[1], 2500.0f, 13000.0f);
            s.toneHz = vfx::dsp::expMap (v[1], 3000.0f, 15000.0f);
            s.lowCutHz = t == 6 ? 260.0f : 90.0f;
            if (t == 2) { s.reverse = 1.0f; s.reverseMs = 300 + 900 * v[2]; }
            if (t == 4) { s.shimmer = 0.5f; s.shimmerRatio2 = 0.5f; }
            s.mix = 1.0f; s.wetLevel = v[0] * 1.3f;
        });
        d.face = []
        {
            auto s = box (140, 250, hex (0xff28365e), whiteC, 10);
            s.finish = Finish::metal;
            k (s, "level", "LEVEL", 30, 40, 11, KnobStyle::metal);
            k (s, "live", "LIVELINESS", 70, 40, 11, KnobStyle::metal);
            k (s, "decay", "DECAY", 110, 40, 11, KnobStyle::metal);
            auto& sel = k (s, "type", {}, 70, 112, 15, KnobStyle::metal);
            sel.ticks = false;
            s.dialLabels (sel, { "ROOM", "PLATE", "REV", "MOD", "HALO", "HALL", "SPRING" }, 6.0f, 13.0f);
            s.toggle ("TAILS", 116, 160, togglePositions ("tails", "OFF", "ON"));
            s.title ("POLAR", 54, 160, 14, 80).colour = whiteC;
            s.led (70, 190, hex (0xff4aa8ff));
            s.stomp (70, 222, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Afterneath: Length / Diffuse / Dampen / Drag / Reflect / Mix -------------------------
    {
        PedalDef d;
        d.typeId = "p_afterneath"; d.name = "Night Cavern"; d.category = "Reverb"; d.colour = hex (0xff2e2838);
        d.info = basedOn ("EarthQuaker Devices Afterneath", "a swarm of short delays smeared into a cavernous reverb; Drag warps the taps.");
        d.params = { knob ("length", "Length", 0.5f), knob ("diffuse", "Diffuse", 0.6f), knob ("dampen", "Dampen", 0.4f),
                     knob ("drag", "Drag", 0.4f), knob ("reflect", "Reflect", 0.55f), knob ("mix", "Mix", 0.45f) };
        d.make = [] { return std::make_unique<CloudEngine>(); };
        d.face = []
        {
            auto s = box (130, 240, hex (0xff2e2838), hex (0xff9fe3c9), 9);
            s.finish = Finish::textured;
            k (s, "length", "LENGTH", 28, 40, 10);
            k (s, "diffuse", "DIFFUSE", 65, 40, 10);
            k (s, "dampen", "DAMPEN", 102, 40, 10);
            k (s, "drag", "DRAG", 28, 92, 10);
            k (s, "reflect", "REFLECT", 65, 92, 10);
            k (s, "mix", "MIX", 102, 92, 10);
            s.title ("NIGHT CAVERN", 65, 150, 10.5f, 112).colour = hex (0xff9fe3c9);
            s.led (65, 180, hex (0xff6dff9a));
            s.stomp (65, 210, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- MXR M300: Decay / Tone / Mix + six modes ---------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_m300"; d.name = "M-Verb 300"; d.category = "Reverb"; d.colour = hex (0xff1a1a1c);
        d.info = basedOn ("MXR M300 Reverb", "Decay, Tone, Mix; Plate, Spring, Epic, Mod, Room and Pad (octave pad).");
        d.params = { knob ("decay", "Decay", 0.5f), knob ("tone", "Tone", 0.5f), knob ("mix", "Mix", 0.4f),
                     choice ("mode", "Mode", { "Plate", "Spring", "Epic", "Mod", "Room", "Pad" }, 0) };
        d.make = core ([] (const float* v, ReverbCore::Settings& s)
        {
            const int m = juce::roundToInt (v[3]);
            static constexpr Algo algos[] = { Algo::plate, Algo::spring, Algo::cave, Algo::mod, Algo::room, Algo::ambient };
            static constexpr float maxDecay[] = { 6, 4, 16, 9, 2.5f, 18 };
            s.algo = algos[m];
            s.decay = 0.4f + v[0] * v[0] * maxDecay[m];
            s.size = 0.3f + 0.7f * v[0];
            s.toneHz = vfx::dsp::expMap (v[1], 2000.0f, 14000.0f);
            s.dampHz = vfx::dsp::expMap (v[1], 2500.0f, 11000.0f);
            s.lowCutHz = m == 1 ? 260.0f : 100.0f;
            s.predelayMs = m == 2 ? 60.0f : 10.0f;
            if (m == 2) { s.echoMs = 280; s.echoFb = 0.3f; s.echoMix = 0.45f; }
            if (m == 5) { s.shimmer = 0.45f; s.swell = 0.6f; }
            blend (s, v[2], 1.2f);
        });
        d.face = []
        {
            auto s = box (126, 232, hex (0xff1a1a1c), whiteC, 7);
            k (s, "decay", "DECAY", 26, 38, 11);
            k (s, "tone", "TONE", 63, 38, 11);
            k (s, "mix", "MIX", 100, 38, 11);
            FButtons b; b.x = 18; b.y = 104; b.spacing = 18;
            b.positions = choicePositions ("mode", { "PLATE", "SPRG", "EPIC", "MOD", "ROOM", "PAD" });
            s.buttons.push_back (b);
            s.title ("M-VERB 300", 63, 146, 11, 108).colour = whiteC;
            s.led (63, 172, hex (0xff3f7bff));
            s.stomp (63, 204, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Splash Mk3: Excite / Mix / Decay / Volume + 3 algorithms -----------------------------
    {
        PedalDef d;
        d.typeId = "p_splash"; d.name = "Splash Tank"; d.category = "Reverb"; d.colour = hex (0xff4fa3c4);
        d.info = basedOn ("CTC Splash Mk3", "Excite drives and brightens the tank, Mix (full = wet only), Decay, Volume, three algorithms.");
        d.params = { knob ("excite", "Excite", 0.4f), knob ("mix", "Mix", 0.4f), knob ("decay", "Decay", 0.5f), knob ("volume", "Volume", 0.5f),
                     choice ("algo", "Algorithm", { "Room", "Hall", "Plate" }, 1) };
        d.make = core ([] (const float* v, ReverbCore::Settings& s)
        {
            const int a = juce::roundToInt (v[4]);
            s.algo = a == 0 ? Algo::room : a == 1 ? Algo::hall : Algo::plate;
            s.decay = 0.4f + v[2] * v[2] * (a == 0 ? 3.0f : 10.0f);
            s.size = 0.3f + 0.7f * v[2];
            s.preDrive = v[0] * 0.8f;
            s.toneHz = vfx::dsp::expMap (v[0], 4000.0f, 16000.0f);
            s.dampHz = vfx::dsp::expMap (v[0], 3000.0f, 12000.0f);
            const float vol = vfx::dsp::dbToGain (-12.0f + 24.0f * v[3]);
            s.killDry = v[1] > 0.98f;
            s.mix = v[1] * 1.2f; s.wetLevel = vol; s.dryLevel = (1.0f - 0.5f * v[1] * v[1]) * vol;
        });
        d.face = []
        {
            auto s = box (130, 240, hex (0xff4fa3c4), inkC, 9);
            k (s, "excite", "EXCITE", 34, 42, 12);
            k (s, "mix", "MIX", 96, 42, 12);
            k (s, "decay", "DECAY", 34, 100, 12);
            k (s, "volume", "VOLUME", 96, 100, 12);
            s.toggle ({}, 65, 146, choicePositions ("algo", { "ROOM", "HALL", "PLATE" }));
            s.title ("SPLASH", 65, 176, 14, 110).colour = inkC;
            s.led (100, 196);
            s.stomp (65, 212, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Shift Line Astronaut: space reverbs with an infinity hold (approximate layout) ---------
    {
        PedalDef d;
        d.typeId = "p_astronaut"; d.name = "Cosmonaut"; d.category = "Reverb"; d.colour = hex (0xff1b1c22);
        d.info = basedOn ("Shift Line Astronaut", "space-themed multi-reverb: Mix, Decay, Character (pre-delay / echo), Tone, eight algorithms and an Infinity hold. Control layout approximate.");
        d.params = { knob ("mix", "Mix", 0.4f), knob ("decay", "Decay", 0.55f), knob ("character", "Character", 0.35f), knob ("tone", "Tone", 0.5f),
                     choice ("algo", "Algorithm", { "Space Hall", "Galaxy", "Nebula", "Echo Verb", "Reverse", "Swell", "Comet", "Black Hole" }, 0),
                     toggle ("infinity", "Infinity", false) };
        d.make = core ([] (const float* v, ReverbCore::Settings& s)
        {
            const int a = juce::roundToInt (v[4]);
            s.algo = a == 7 ? Algo::cave : (a == 2 ? Algo::mod : Algo::ambient);
            s.decay = vfx::dsp::expMap (v[1], 1.0f, a == 7 ? 40.0f : 20.0f);
            s.size = 0.5f + 0.5f * v[1];
            s.predelayMs = 5.0f + 180.0f * v[2];
            s.toneHz = vfx::dsp::expMap (v[3], 2000.0f, 15000.0f);
            s.dampHz = vfx::dsp::expMap (v[3], 2500.0f, 12000.0f);
            s.lowCutHz = 120.0f;
            s.mod = 0.35f;
            switch (a)
            {
                case 1: s.shimmer = 0.55f; s.shimmerRatio = 2.0f; break;
                case 2: s.mod = 0.9f; s.chorus = 0.5f; break;
                case 3: s.echoMs = 80.0f + 520.0f * v[2]; s.echoFb = 0.45f; s.echoMix = 0.85f; s.predelayMs = 10.0f; break;
                case 4: s.reverse = 1.0f; s.reverseMs = 250.0f + 1000.0f * v[2]; break;
                case 5: s.swell = 0.4f + 0.6f * v[2]; break;
                case 6: s.shimmer = 0.5f; s.shimmerRatio = 1.4983f; s.shimmerRatio2 = 2.0f; break;
                case 7: s.dampHz = std::min (s.dampHz, 4000.0f); s.toneHz = std::min (s.toneHz, 6000.0f); break;
                default: break;
            }
            s.freeze = v[5] > 0.5f;
            blend (s, v[0], 1.25f);
        });
        d.face = []
        {
            const auto ice = hex (0xffbfe3ff);
            auto s = box (150, 262, hex (0xff1b1c22), ice, 10);
            s.finish = Finish::textured;
            k (s, "mix", "MIX", 36, 40, 11, KnobStyle::metal);
            k (s, "decay", "DECAY", 114, 40, 11, KnobStyle::metal);
            k (s, "character", "CHARACTER", 36, 98, 11, KnobStyle::metal);
            k (s, "tone", "TONE", 114, 98, 11, KnobStyle::metal);
            auto& sel = k (s, "algo", {}, 75, 160, 11, KnobStyle::skirt);
            sel.ticks = false;
            s.dialLabels (sel, { "HALL", "GALAXY", "NEBULA", "ECHO", "REV", "SWELL", "COMET", "HOLE" }, 5.4f, 11.0f);
            for (auto p : { juce::Point<float> (16, 70), juce::Point<float> (134, 72), juce::Point<float> (75, 66), juce::Point<float> (20, 128) })
                s.text ("*", p.x, p.y, 7, ice.withAlpha (0.6f), false);
            s.title ("COSMONAUT", 75, 202, 12, 130).colour = ice;
            s.led (40, 220, hex (0xff4aa8ff));
            auto& il = s.led (110, 220, hex (0xffbfe3ff)); il.param = "infinity"; il.bypass = false;
            s.stomp (40, 243, 10);
            auto& inf = s.stomp (110, 243, 10); inf.bypass = false; inf.param = "infinity";
            return s;
        };
        out.push_back (d);
    }

    // ---- Sweet Pine Dream Navigator: echo into a dreamy reverb, octaves, infinite --------------
    {
        PedalDef d;
        d.typeId = "p_sweetpine"; d.name = "Pine Dream"; d.category = "Reverb"; d.colour = hex (0xff2f5a3c);
        d.info = basedOn ("Native Audio Sweet Pine Dream Navigator", "Dream (reverb depth), Echo (5-500 ms), Memory (feedback), Mix, octave up / down and an Infinite hold.");
        d.params = { knob ("dream", "Dream", 0.55f), range ("echo", "Echo", 5.0f, 500.0f, 180.0f, " ms", 120.0f), knob ("memory", "Memory", 0.4f),
                     knob ("mix", "Mix", 0.45f), choice ("octave", "Octave", { "Down", "Off", "Up" }, 1), toggle ("infinite", "Infinite", false) };
        d.make = core ([] (const float* v, ReverbCore::Settings& s)
        {
            s.algo = Algo::ambient;
            s.decay = 1.5f + 12.0f * v[0] * v[0];
            s.size = 0.5f + 0.5f * v[0];
            s.mod = 0.3f + 0.5f * v[0];
            s.dampHz = 6000; s.toneHz = 9000; s.lowCutHz = 140;
            s.echoMs = v[1]; s.echoFb = 0.85f * v[2]; s.echoMix = 0.9f;
            const int o = juce::roundToInt (v[4]);
            s.shimmer = o == 1 ? 0.0f : 0.5f;
            s.shimmerRatio = o == 2 ? 2.0f : 0.5f;
            s.freeze = v[5] > 0.5f;
            blend (s, v[3], 1.25f);
        });
        d.face = []
        {
            auto s = box (140, 250, hex (0xff2f5a3c), creamC, 10);
            s.finish = Finish::textured;
            k (s, "dream", "DREAM", 36, 44, 12, KnobStyle::cream);
            k (s, "echo", "ECHO", 104, 44, 12, KnobStyle::cream);
            k (s, "memory", "MEMORY", 36, 102, 12, KnobStyle::cream);
            k (s, "mix", "MIX", 104, 102, 12, KnobStyle::cream);
            s.toggle ("OCTAVE", 70, 150, choicePositions ("octave", { "DN", "OFF", "UP" }));
            s.title ("PINE DREAM", 70, 180, 11, 120).colour = creamC;
            s.led (36, 198);
            auto& il = s.led (104, 198, hex (0xff4aa8ff));
            il.param = "infinite"; il.bypass = false;
            s.stomp (36, 224, 11);
            auto& inf = s.stomp (104, 224, 11);
            inf.bypass = false; inf.param = "infinite";
            return s;
        };
        out.push_back (d);
    }
}

} // namespace vfx::pedals
