// Drive pedals, batch 1: overdrives. Voicings from the published circuits (filter corners, gain ranges,
// clipping parts) and descriptions, not from measurements. Product names belong to their owners; no affiliation.
#include "PedalBlock.h"
#include "../Dsp/DriveCore.h"

namespace vfx::pedals
{
using namespace vfx::ui;
using vfx::dsp::DriveCore;
using vfx::dsp::Biquad;
using Clip = DriveCore::Clip;

namespace
{
const juce::Colour inkC { 0xff1b140f }, creamC { 0xffefe2bd }, whiteC { 0xfff2efe6 };
juce::Colour hex (juce::uint32 c) { return juce::Colour (c); }
juce::String basedOn (const char* what, const char* desc)
{
    return juce::String ("Based on ") + what + ": " + desc + " (Product names belong to their owners; no affiliation.)";
}
float dB (float d) { return std::pow (10.0f, d / 20.0f); }
float lerp (float a, float b, float t) { return a + (b - a) * t; }
float expMap (float t, float lo, float hi) { return lo * std::pow (hi / lo, t); }
// audio-taper volume: 0.5 = unity, 1.0 = about +13 dB
float vol (float v) { return std::pow (2.0f * v, 2.2f); }

using DriveMap = std::function<void (const float* v, DriveCore::Settings&)>;

class DriveEngine : public PedalEngine
{
public:
    explicit DriveEngine (DriveMap m) : map (std::move (m)) {}
    void prepare (double sr, int maxBlock) override { core.prepare (sr, maxBlock); }
    void reset() override { core.reset(); }
    void process (float* L, float* R, int n, const float* v, const PedalContext&) override
    {
        DriveCore::Settings s;
        map (v, s);
        core.process (L, R, n, s);
    }

private:
    DriveMap map;
    DriveCore core;
};

std::function<std::unique_ptr<PedalEngine>()> drive (DriveMap m)
{
    return [m] { return std::make_unique<DriveEngine> (m); };
}

// Tube Screamer style op-amp stage: diodes in the feedback loop, 4.7k / 47n high-pass in the clip path,
// 51 pF feedback cap: gain 1 + (51k + Rdrive) / 4.7k, low-pass corner falls as the drive goes up.
DriveCore::Stage screamerStage (float drive, float rDrive, float thrP, float thrN)
{
    DriveCore::Stage st;
    st.on = true;
    const float r = 51.0e3f + rDrive * std::pow (drive, 1.6f);
    st.gain = 1.0f + r / 4.7e3f;
    st.hpHz = 720.0f;
    st.lpHz = std::min (18000.0f, 1.0f / (6.2831853f * r * 51.0e-12f));
    st.clip = Clip::silicon;
    st.thrPos = thrP; st.thrNeg = thrN;
    st.addClean = true;
    return st;
}

FaceSpec threeKnob (juce::Colour body, juce::Colour ink, KnobStyle ks, const juce::String& title, const juce::String& sub,
                    std::pair<juce::String, juce::String> a, std::pair<juce::String, juce::String> b,
                    std::pair<juce::String, juce::String> c, juce::Colour titleCol)
{
    // two big knobs on top, the third smaller between them (the classic green-box layout)
    auto s = box (120, 214, body, ink, 9);
    s.knob (a.first, a.second, 30, 36, 12, ks);
    s.knob (c.first, c.second, 90, 36, 12, ks);
    s.knob (b.first, b.second, 60, 70, 9, ks);
    s.title (title, 60, 112, 13, 104).colour = titleCol;
    if (sub.isNotEmpty()) s.text (sub, 60, 125, 6, titleCol, false);
    s.led (60, 150);
    s.stomp (60, 184, 12);
    return s;
}
} // namespace

// ===========================================================================
void addDrivePedals (std::vector<PedalDef>& out)
{
    // ---- Ibanez TS808 / TS9 -------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_ts808"; d.name = "Green Drive 808"; d.category = "Drive"; d.colour = hex (0xff4f9a4a);
        d.info = basedOn ("Ibanez TS808 / TS9 Tube Screamer", "the mid-hump overdrive: silicon diodes in the op-amp feedback, the bass "
                                                              "kept clean, Drive / Tone / Level; the TS9 switch gives the brighter, firmer TS9 output stage.");
        d.params = { knob ("drive", "Drive", 0.5f), knob ("tone", "Tone", 0.5f), knob ("level", "Level", 0.5f), toggle ("ts9", "TS9", false) };
        d.make = drive ([] (const float* v, DriveCore::Settings& s)
        {
            const bool ts9 = v[3] > 0.5f;
            s.inHpHz = 30.0f;
            s.stages[0] = screamerStage (v[0], 500.0e3f, 0.55f, 0.55f);
            s.post[0] = { Biquad::lowpass, ts9 ? 8500.0f : 7000.0f, 0.7f, 0 };
            s.post[1] = { Biquad::highShelf, 1000.0f, 0.6f, lerp (-14.0f, 4.0f, v[1]) };
            s.post[2] = { Biquad::peak, 3000.0f, 0.8f, ts9 ? 2.0f : 0.0f };
            s.level = vol (v[2]) * 0.9f;
        });
        d.face = []
        {
            auto s = threeKnob (hex (0xff4f9a4a), creamC, KnobStyle::black, "GREEN DRIVE", "808",
                                { "drive", "DRIVE" }, { "tone", "TONE" }, { "level", "LEVEL" }, creamC);
            s.toggle ({}, 88, 140, togglePositions ("ts9", "808", "TS9"));
            return s;
        };
        out.push_back (d);
    }

    // ---- Klon Centaur ---------------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_klon"; d.name = "Golden Steed"; d.category = "Drive"; d.colour = hex (0xffd2ad55);
        d.info = basedOn ("Klon Centaur", "the transparent overdrive: a clean path blended with a germanium-clipped drive path "
                                          "(the Gain knob turns one down as it turns the other up), active Treble and 18 V headroom.");
        d.params = { knob ("gain", "Gain", 0.3f), knob ("treble", "Treble", 0.5f), knob ("output", "Output", 0.5f) };
        d.make = drive ([] (const float* v, DriveCore::Settings& s)
        {
            const float g = v[0];
            s.inHpHz = 25.0f;
            auto& st = s.stages[0];
            st.on = true;
            st.hpHz = 350.0f; st.lpHz = 5000.0f;
            st.peakHz = 1000.0f; st.peakQ = 0.7f; st.peakDb = 3.0f;
            st.gain = dB (6.0f + 34.0f * g);
            st.clip = Clip::germanium; st.thrPos = st.thrNeg = 0.35f;
            st.outScale = 0.9f;
            s.cleanBlend = 1.0f - 0.75f * g;
            s.post[0] = { Biquad::highShelf, 1200.0f, 0.6f, lerp (-10.0f, 10.0f, v[1]) };
            s.post[1] = { Biquad::lowpass, 9000.0f, 0.7f, 0 };
            s.level = vol (v[2]) * 1.2f;
        });
        d.face = []
        {
            auto s = box (140, 214, hex (0xffd2ad55), inkC, 10);
            s.finish = Finish::gold;
            s.knob ("gain", "GAIN", 32, 42, 12, KnobStyle::cream);
            s.knob ("treble", "TREBLE", 70, 42, 12, KnobStyle::cream);
            s.knob ("output", "OUTPUT", 108, 42, 12, KnobStyle::cream);
            s.title ("GOLDEN STEED", 70, 106, 12, 120).colour = inkC;
            s.led (70, 146);
            s.stomp (70, 182, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss BD-2 Blues Driver -----------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_bd2"; d.name = "Blues Drive 2"; d.category = "Drive"; d.colour = hex (0xff2f6fb5);
        d.info = basedOn ("Boss BD-2 Blues Driver", "two discrete gain stages with soft, slightly asymmetric clipping: an open, "
                                                    "touch-sensitive amp-like breakup. Level, Tone, Gain.");
        d.params = { knob ("level", "Level", 0.5f), knob ("tone", "Tone", 0.5f), knob ("gain", "Gain", 0.4f) };
        d.make = drive ([] (const float* v, DriveCore::Settings& s)
        {
            const float g = v[2];
            s.inHpHz = 40.0f;
            auto& a = s.stages[0];
            a.on = true; a.hpHz = 60.0f; a.lpHz = 9000.0f; a.gain = dB (4.0f + 24.0f * g);
            a.clip = Clip::transistor; a.thrPos = 0.6f; a.thrNeg = 0.45f;
            auto& b = s.stages[1];
            b.on = true; b.hpHz = 90.0f; b.lpHz = 7000.0f; b.gain = dB (2.0f + 16.0f * g);
            b.clip = Clip::transistor; b.thrPos = 0.7f; b.thrNeg = 0.55f;
            s.post[0] = { Biquad::highShelf, 1800.0f, 0.6f, lerp (-10.0f, 8.0f, v[1]) };
            s.post[1] = { Biquad::lowpass, 10000.0f, 0.7f, 0 };
            s.level = vol (v[0]) * 0.38f;
        });
        d.face = []
        {
            return bossCompact (hex (0xff2f6fb5), whiteC, "BLUES DRIVE BL-2", { { "level", "LEVEL" }, { "tone", "TONE" }, { "gain", "GAIN" } });
        };
        out.push_back (d);
    }

    // ---- Boss SD-1 Super OverDrive --------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_sd1"; d.name = "Super Drive 1"; d.category = "Drive"; d.colour = hex (0xffe8c43a);
        d.info = basedOn ("Boss SD-1 Super OverDrive", "the Tube Screamer cousin with asymmetric clipping (two diodes one way, one "
                                                       "the other): a little brighter and more open. Level, Tone, Drive.");
        d.params = { knob ("level", "Level", 0.5f), knob ("tone", "Tone", 0.5f), knob ("drive", "Drive", 0.5f) };
        d.make = drive ([] (const float* v, DriveCore::Settings& s)
        {
            s.inHpHz = 30.0f;
            s.stages[0] = screamerStage (v[2], 1.0e6f, 0.55f, 1.05f);
            s.post[0] = { Biquad::lowpass, 8000.0f, 0.7f, 0 };
            s.post[1] = { Biquad::highShelf, 1200.0f, 0.6f, lerp (-12.0f, 6.0f, v[1]) };
            s.level = vol (v[0]) * 0.5f;
        });
        d.face = []
        {
            return bossCompact (hex (0xffe8c43a), inkC, "SUPER DRIVE SU-1", { { "level", "LEVEL" }, { "tone", "TONE" }, { "drive", "DRIVE" } });
        };
        out.push_back (d);
    }

    // ---- Fulltone OCD ---------------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_ocd"; d.name = "Compulsive Drive"; d.category = "Drive"; d.colour = hex (0xffe9e6dc);
        d.info = basedOn ("Fulltone OCD", "MOSFET clipping after a high-gain op-amp stage: from amp-like crunch to thick distortion. "
                                          "Volume, Drive, Tone and the HP (brighter, more gain) / LP switch.");
        d.params = { knob ("volume", "Volume", 0.5f), knob ("drive", "Drive", 0.5f), knob ("tone", "Tone", 0.5f), toggle ("hp", "HP", true) };
        d.make = drive ([] (const float* v, DriveCore::Settings& s)
        {
            const bool hp = v[3] > 0.5f;
            s.inHpHz = 45.0f;
            auto& st = s.stages[0];
            st.on = true; st.hpHz = 50.0f; st.lpHz = 12000.0f;
            st.gain = dB (6.0f + (hp ? 44.0f : 40.0f) * v[1]);
            st.clip = Clip::mosfet; st.thrPos = st.thrNeg = 0.75f;
            st.outScale = 0.8f;
            s.post[0] = { Biquad::lowpass, expMap (v[2], 900.0f, 9000.0f), 0.6f, 0 };
            s.post[1] = hp ? DriveCore::Settings::Eq { Biquad::highShelf, 1500.0f, 0.6f, 3.0f }
                           : DriveCore::Settings::Eq { Biquad::lowShelf, 150.0f, 0.6f, 2.0f };
            s.level = vol (v[0]) * 0.28f;
        });
        d.face = []
        {
            auto s = box (120, 214, hex (0xffe9e6dc), hex (0xff2a3f7a), 9);
            s.knob ("volume", "VOLUME", 30, 36, 11, KnobStyle::black);
            s.knob ("drive", "DRIVE", 90, 36, 11, KnobStyle::black);
            s.knob ("tone", "TONE", 60, 72, 9, KnobStyle::black);
            s.toggle ({}, 60, 116, togglePositions ("hp", "LP", "HP"));
            s.title ("COMPULSIVE", 60, 142, 12, 104).colour = hex (0xffb52a22);
            s.text ("DRIVE", 60, 154, 6.5f, hex (0xff2a3f7a), false);
            s.led (60, 168);
            s.stomp (60, 192, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Paul Cochrane Timmy --------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_timmy"; d.name = "Timid Drive"; d.category = "Drive"; d.colour = hex (0xfff0efe8);
        d.info = basedOn ("Paul Cochrane Timmy", "the transparent low-gain overdrive: Volume, Gain, a Bass control before the gain "
                                                 "and a Treble control after it, three clipping options (symmetric, asymmetric, more headroom).");
        d.params = { knob ("volume", "Volume", 0.5f), knob ("gain", "Gain", 0.4f), knob ("bass", "Bass", 0.6f),
                     knob ("treble", "Treble", 0.6f), choice ("clip", "Clipping", { "Sym", "Asym", "Open" }, 0) };
        d.make = drive ([] (const float* v, DriveCore::Settings& s)
        {
            const int c = juce::roundToInt (v[4]);
            s.inHpHz = 25.0f;
            auto& st = s.stages[0];
            st.on = true; st.hpHz = expMap (1.0f - v[2], 30.0f, 500.0f); st.lpHz = 14000.0f;
            st.gain = dB (3.0f + 40.0f * v[1]);
            st.clip = Clip::silicon;
            st.thrPos = c == 2 ? 0.9f : 0.5f; st.thrNeg = c == 0 ? 0.5f : 0.9f;
            st.outScale = 0.9f;
            s.post[0] = { Biquad::lowpass, expMap (v[3], 1200.0f, 18000.0f), 0.6f, 0 };
            s.level = vol (v[0]) * 0.46f;
        });
        d.face = []
        {
            auto s = box (120, 214, hex (0xfff0efe8), inkC, 9);
            s.knob ("volume", "VOLUME", 26, 34, 9, KnobStyle::black);
            s.knob ("gain", "GAIN", 60, 34, 9, KnobStyle::black);
            s.knob ("treble", "TREBLE", 94, 34, 9, KnobStyle::black);
            s.knob ("bass", "BASS", 40, 76, 8, KnobStyle::black);
            s.toggle ({}, 84, 78, choicePositions ("clip", { "SYM", "ASY", "OPN" }));
            s.title ("TIMID", 60, 122, 14, 104).colour = inkC;
            s.led (60, 152);
            s.stomp (60, 186, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Marshall Bluesbreaker ------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_bluesbreaker"; d.name = "Breaker Blues"; d.category = "Drive"; d.colour = hex (0xff1f1d1b);
        d.info = basedOn ("Marshall Bluesbreaker (the original pedal)", "low-compression, full-range 'amp in a box' breakup that "
                                                                        "later pedals (Morning Glory, King of Tone) grew from. Gain, Tone, Volume.");
        d.params = { knob ("gain", "Gain", 0.45f), knob ("tone", "Tone", 0.5f), knob ("volume", "Volume", 0.5f) };
        d.make = drive ([] (const float* v, DriveCore::Settings& s)
        {
            s.inHpHz = 30.0f;
            auto& a = s.stages[0];
            a.on = true; a.hpHz = 90.0f; a.lpHz = 10000.0f; a.gain = dB (2.0f + 30.0f * v[0]);
            a.clip = Clip::silicon; a.thrPos = a.thrNeg = 0.55f; a.addClean = true;
            auto& b = s.stages[1];
            b.on = true; b.hpHz = 20.0f; b.lpHz = 12000.0f; b.gain = 1.5f;
            b.clip = Clip::transistor; b.thrPos = b.thrNeg = 1.2f; b.outScale = 0.67f;
            s.post[0] = { Biquad::lowShelf, 400.0f, 0.6f, lerp (4.0f, -4.0f, v[1]) };
            s.post[1] = { Biquad::highShelf, 2000.0f, 0.6f, lerp (-8.0f, 6.0f, v[1]) };
            s.level = vol (v[2]) * 0.48f;
        });
        d.face = []
        {
            auto s = box (140, 214, hex (0xff1f1d1b), hex (0xffd8b25a), 10);
            s.knob ("gain", "GAIN", 32, 42, 12, KnobStyle::chicken);
            s.knob ("tone", "TONE", 70, 42, 12, KnobStyle::chicken);
            s.knob ("volume", "VOLUME", 108, 42, 12, KnobStyle::chicken);
            s.title ("BREAKER BLUES", 70, 104, 11.5f, 120).colour = hex (0xffd8b25a);
            s.led (70, 146);
            s.stomp (70, 182, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Analogman King of Tone -----------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_kot"; d.name = "Royal Tone"; d.category = "Drive"; d.colour = hex (0xff5e3a86);
        d.info = basedOn ("Analogman King of Tone", "a refined Bluesbreaker-type drive with three modes: Boost (barely clips), "
                                                    "OD (the classic) and Distortion (diodes to ground, more gain). Volume, Drive, Tone.");
        d.params = { knob ("volume", "Volume", 0.5f), knob ("drive", "Drive", 0.45f), knob ("tone", "Tone", 0.5f),
                     choice ("mode", "Mode", { "Boost", "OD", "Dist" }, 1) };
        d.make = drive ([] (const float* v, DriveCore::Settings& s)
        {
            const int m = juce::roundToInt (v[3]);
            s.inHpHz = 30.0f;
            auto& a = s.stages[0];
            a.on = true; a.hpHz = 80.0f; a.lpHz = 9000.0f; a.clip = Clip::silicon;
            if (m == 0)      { a.gain = dB (18.0f * v[1]); a.thrPos = a.thrNeg = 1.2f; a.addClean = true; }
            else if (m == 1) { a.gain = dB (3.0f + 30.0f * v[1]); a.thrPos = a.thrNeg = 0.55f; a.addClean = true; }
            else             { a.gain = dB (10.0f + 34.0f * v[1]); a.thrPos = a.thrNeg = 0.45f; a.outScale = 1.4f; }
            s.post[0] = { Biquad::highShelf, 2200.0f, 0.6f, lerp (-9.0f, 7.0f, v[2]) };
            s.post[1] = { Biquad::lowpass, 11000.0f, 0.7f, 0 };
            s.level = vol (v[0]) * (m == 0 ? 0.6f : m == 1 ? 0.38f : 0.3f);
        });
        d.face = []
        {
            auto s = box (140, 214, hex (0xff5e3a86), creamC, 10);
            s.knob ("volume", "VOLUME", 32, 42, 11, KnobStyle::black);
            s.knob ("drive", "DRIVE", 70, 42, 11, KnobStyle::black);
            s.knob ("tone", "TONE", 108, 42, 11, KnobStyle::black);
            s.toggle ({}, 70, 92, choicePositions ("mode", { "BST", "OD", "DST" }));
            s.title ("ROYAL TONE", 70, 126, 13, 120).colour = creamC;
            s.led (70, 152);
            s.stomp (70, 184, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Hermida Zendrive -----------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_zendrive"; d.name = "Zen Garden"; d.category = "Drive"; d.colour = hex (0xff26282b);
        d.info = basedOn ("Hermida Zendrive", "the 'Dumble in a box': smooth, vocal overdrive with a dense midrange. Volume, Gain, "
                                              "Tone and Voice (where the mid focus sits).");
        d.params = { knob ("volume", "Volume", 0.5f), knob ("gain", "Gain", 0.5f), knob ("tone", "Tone", 0.5f), knob ("voice", "Voice", 0.5f) };
        d.make = drive ([] (const float* v, DriveCore::Settings& s)
        {
            s.inHpHz = 30.0f;
            auto& st = s.stages[0];
            st.on = true; st.hpHz = 250.0f; st.lpHz = 8000.0f;
            st.peakHz = expMap (v[3], 400.0f, 1600.0f); st.peakQ = 0.9f; st.peakDb = 6.0f;
            st.gain = dB (6.0f + 36.0f * v[1]);
            st.clip = Clip::silicon; st.thrPos = st.thrNeg = 0.5f; st.addClean = true;
            s.post[0] = { Biquad::lowpass, expMap (v[2], 1500.0f, 12000.0f), 0.6f, 0 };
            s.post[1] = { Biquad::lowShelf, 120.0f, 0.6f, 2.0f };
            s.level = vol (v[0]) * 0.55f;
        });
        d.face = []
        {
            auto s = box (140, 214, hex (0xff26282b), creamC, 10);
            s.knob ("volume", "VOLUME", 38, 36, 11, KnobStyle::black);
            s.knob ("gain", "GAIN", 102, 36, 11, KnobStyle::black);
            s.knob ("tone", "TONE", 38, 82, 11, KnobStyle::black);
            s.knob ("voice", "VOICE", 102, 82, 11, KnobStyle::black);
            s.title ("ZEN GARDEN", 70, 124, 13, 120).colour = creamC;
            s.led (70, 150);
            s.stomp (70, 184, 12);
            return s;
        };
        out.push_back (d);
    }

    // ---- Horizon Devices Precision Drive --------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_precision"; d.name = "Exact Drive"; d.category = "Drive"; d.colour = hex (0xff2a2c30);
        d.info = basedOn ("Horizon Devices Precision Drive", "a tightening drive for in front of a high-gain amp: a lean low end, "
                                                             "Attack (pick definition), a built-in Gate and a Bright switch. Volume, Drive, Attack, Gate.");
        d.params = { knob ("volume", "Volume", 0.5f), knob ("drive", "Drive", 0.3f), knob ("attack", "Attack", 0.5f),
                     knob ("gate", "Gate", 0.0f), toggle ("bright", "Bright", false) };
        d.make = drive ([] (const float* v, DriveCore::Settings& s)
        {
            s.inHpHz = 110.0f;
            auto& st = s.stages[0];
            st.on = true; st.hpHz = expMap (v[2], 450.0f, 150.0f); st.lpHz = 9000.0f;
            st.peakHz = 1500.0f; st.peakQ = 0.8f; st.peakDb = 3.0f * v[2];
            st.gain = dB (30.0f * v[1]);
            st.clip = Clip::silicon; st.thrPos = st.thrNeg = 0.6f; st.addClean = true;
            s.post[0] = { Biquad::highShelf, 3000.0f, 0.6f, v[4] > 0.5f ? 4.0f : 0.0f };
            s.post[1] = { Biquad::lowpass, 11000.0f, 0.7f, 0 };
            s.gateThresh = v[3] < 0.02f ? 0.0f : expMap (v[3], 0.004f, 0.08f);
            s.level = vol (v[0]) * 1.05f;
        });
        d.face = []
        {
            auto s = box (140, 214, hex (0xff2a2c30), hex (0xfff0a040), 10);
            s.knob ("volume", "VOLUME", 26, 38, 10, KnobStyle::metal);
            s.knob ("drive", "DRIVE", 56, 38, 10, KnobStyle::metal);
            s.knob ("attack", "ATTACK", 86, 38, 10, KnobStyle::metal);
            s.knob ("gate", "GATE", 116, 38, 10, KnobStyle::metal);
            s.toggle ({}, 70, 86, togglePositions ("bright", "OFF", "BRT"));
            s.title ("EXACT DRIVE", 70, 124, 12, 120).colour = hex (0xfff0a040);
            s.led (70, 150);
            s.stomp (70, 184, 12);
            return s;
        };
        out.push_back (d);
    }
}

} // namespace vfx::pedals
