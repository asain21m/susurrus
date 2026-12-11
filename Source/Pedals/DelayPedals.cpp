// Delay pedals. Voicings are built from manuals, schematics and published descriptions of the
// originals (not from measurements). Product names belong to their owners; no affiliation.
#include "PedalBlock.h"
#include "../Dsp/DelayCore.h"

namespace vfx::pedals
{
using namespace vfx::ui;
using vfx::dsp::DelayCore;
using Ch = DelayCore::Character;
using vfx::dsp::expMap;

namespace
{
const juce::Colour inkC { 0xff1b140f }, creamC { 0xffefe2bd }, whiteC { 0xfff4f1ea };
juce::Colour hex (juce::uint32 c) { return juce::Colour (c); }
juce::String basedOn (const char* what, const char* desc)
{
    return juce::String ("Based on ") + what + ": " + desc + " (Product names belong to their owners; no affiliation.)";
}

// Per-pedal running state handed to the mapping each block (LFOs, sequencers, envelope).
struct DelayState
{
    double sampleRate = 48000.0;
    float blockSec = 0.01f;
    float env = 0.0f;          // input level, smoothed
    vfx::dsp::Lfo lfo;
    float stepPhase = 0.0f;
    int step = 0;
    vfx::dsp::Noise rng;
    std::array<float, 8> gains {};

    float tickLfo (vfx::dsp::Lfo::Shape s, float hz) { lfo.advance (hz * blockSec * (float) sampleRate, sampleRate); return lfo.value (s, lfo.phase); }
    // advances a step sequencer, returns true when a new step starts
    bool tickStep (float hz)
    {
        stepPhase += hz * blockSec;
        if (stepPhase < 1.0f) return false;
        stepPhase -= std::floor (stepPhase);
        ++step;
        return true;
    }
    float glide (int i, float target, float ms = 25.0f)
    {
        const float a = std::exp (-blockSec * 1000.0f / ms);
        gains[(size_t) i] = target + a * (gains[(size_t) i] - target);
        return gains[(size_t) i];
    }
};

using DelayMap = std::function<void (const float* v, DelayCore::Settings& s, DelayState& st)>;

class DelayEngine : public PedalEngine
{
public:
    explicit DelayEngine (DelayMap m) : map (std::move (m)) {}
    void prepare (double sr, int maxBlock) override { core.prepare (sr, maxBlock); st.sampleRate = sr; }
    void reset() override { core.reset(); }
    void process (float* L, float* R, int n, const float* v, const PedalContext& ctx) override
    {
        float peak = 0.0f;
        for (int i = 0; i < n; ++i) peak = std::max (peak, std::abs (L[i]) + std::abs (R[i]));
        st.blockSec = (float) n / (float) ctx.sampleRate;
        st.env = std::max (peak * 0.5f, st.env * std::exp (-st.blockSec / 0.25f));
        DelayCore::Settings s;
        map (v, s, st);
        // Tempo sync (added to every delay pedal): the main time follows the DAW / internal tempo,
        // other times keep their ratio to it (Delay B, heads, taps).
        if (syncIndex >= 0 && v[syncIndex] > 0.5f && s.timeL > 0.0f)
        {
            const double beats = vfx::noteDivisionBeats (juce::roundToInt (v[syncIndex + 1]));
            const float synced = (float) (beats * 60000.0 / juce::jmax (20.0, ctx.bpm));
            // the shortest head that feeds back lands on the division (tape heads: the first
            // active one; multi-tap pedals: the main repeat, taps subdivide it)
            float ref = 1.0f;
            bool any = false;
            for (auto& h : s.heads)
                if (h.feedsBack && h.gain > 0.0f) { ref = any ? std::min (ref, h.ratio) : h.ratio; any = true; }
            const float k = synced / (s.timeL * ref);
            s.timeL = std::min (s.timeL * k, 3990.0f);
            s.timeR = std::min (s.timeR * k, 3990.0f);
        }
        core.process (L, R, n, s, ctx.tails ? 0.0f : 1.0f);
    }

    int syncIndex = -1; // index of the "sync" value ("note" follows it)

private:
    DelayMap map;
    DelayCore core;
    DelayState st;
};

std::function<std::unique_ptr<PedalEngine>()> delay (DelayMap m)
{
    return [m] { return std::make_unique<DelayEngine> (m); };
}

FKnob& k (FaceSpec& s, const char* param, const char* label, float x, float y, float r, KnobStyle st = KnobStyle::black)
{
    return s.knob (param, label, x, y, r, st);
}
} // namespace

// ===========================================================================
void addDelayPedals (std::vector<PedalDef>& out)
{
    // ---- Eventide TimeFactor: dual delay, nine algorithms -------------------------------------
    {
        PedalDef d;
        d.typeId = "p_timefactor"; d.name = "Time Element"; d.category = "Delay"; d.colour = hex (0xff2d3035);
        d.info = basedOn ("Eventide TimeFactor", "two delays (A / B) with their own time and feedback, nine algorithms, Depth / Speed modulation, Filter and the algorithm-specific Xnob.");
        d.params = { choice ("type", "Type", { "Digital", "Vintage", "Tape", "Mod", "Ducked", "Band", "Filter Pong", "MultiTap", "Reverse" }, 0),
                     knob ("mix", "Delay Mix", 0.4f),
                     range ("timeA", "Delay A", 10.0f, 3000.0f, 350.0f, " ms", 400.0f), range ("timeB", "Delay B", 10.0f, 3000.0f, 525.0f, " ms", 400.0f),
                     knob ("fbA", "Feedback A", 0.35f), knob ("fbB", "Feedback B", 0.3f),
                     knob ("depth", "Depth", 0.15f), range ("speed", "Speed", 0.05f, 10.0f, 0.8f, " Hz", 1.5f),
                     knob ("filter", "Filter", 0.5f), knob ("xnob", "Xnob", 0.5f), toggle ("hold", "Hold", false) };
        d.make = delay ([] (const float* v, DelayCore::Settings& s, DelayState& st)
        {
            const int t = juce::roundToInt (v[0]);
            s.mix = v[1] * 1.2f;
            s.timeL = v[2]; s.timeR = v[3];
            s.fbL = v[4] * 1.05f; s.fbR = v[5] * 1.05f;
            s.modDepthMs = v[6] * 6.0f; s.modRate = v[7];
            const float f = v[8];
            if (f < 0.5f) { s.toneHz = expMap (f * 2.0f, 700.0f, 18000.0f); s.lowCutHz = 30.0f; }
            else          { s.toneHz = 18000.0f; s.lowCutHz = expMap ((f - 0.5f) * 2.0f, 30.0f, 2500.0f); }
            const float x = v[9];
            switch (t)
            {
                case 0: s.diffusion = x * 0.6f; break;
                case 1: s.character = Ch::analog; s.drive = x * 0.8f; break;
                case 2: s.character = Ch::tape; s.wow = 0.2f + x * 0.8f; s.flutter = 0.2f + x * 0.6f; s.noise = 0.2f; break;
                case 3: s.modDepthMs = v[6] * 12.0f; s.modShape = x < 0.5f ? vfx::dsp::Lfo::sine : vfx::dsp::Lfo::triangle; break;
                case 4: s.duck = 0.25f + 0.75f * x; break;
                case 5: s.bandHz = expMap (x, 250.0f, 4000.0f) * std::pow (2.0f, 1.5f * v[6] * st.tickLfo (vfx::dsp::Lfo::sine, v[7])); s.bandQ = 0.6f; break;
                case 6:
                {
                    s.pingpong = true;
                    const float sweep = 0.5f + 0.5f * st.tickLfo (x < 0.5f ? vfx::dsp::Lfo::sine : vfx::dsp::Lfo::triangle, v[7]);
                    s.toneHz = std::min (s.toneHz, expMap (1.0f - v[6] * (1.0f - sweep), 600.0f, 16000.0f));
                    break;
                }
                case 7:
                    s.heads = { { 0.25f, 0.55f, -0.6f, false }, { 0.5f, 0.7f, 0.6f, false }, { 0.75f, 0.8f, -0.3f, false }, { 1.0f, 1.0f, 0.3f, true } };
                    s.diffusion = x * 0.7f;
                    break;
                case 8: s.reverse = 0.5f + 0.5f * x; break;
                default: break;
            }
            s.freeze = v[10] > 0.5f;
        });
        d.face = []
        {
            auto s = box (300, 228, hex (0xff2d3035), whiteC, 8);
            s.finish = Finish::metal;
            s.screens.push_back ({ { 92, 12, 116, 24 }, {}, "type", hex (0xff7fd0ff) });
            auto& t = k (s, "type", "TYPE", 30, 68, 11, KnobStyle::skirt);
            juce::ignoreUnused (t);
            k (s, "mix", "MIX", 76, 68, 11);
            k (s, "timeA", "DLY A", 122, 68, 11);
            k (s, "timeB", "DLY B", 168, 68, 11);
            k (s, "fbA", "FBK A", 214, 68, 11);
            k (s, "fbB", "FBK B", 262, 68, 11);
            k (s, "depth", "DEPTH", 76, 126, 11);
            k (s, "speed", "SPEED", 122, 126, 11);
            k (s, "filter", "FILTER", 168, 126, 11);
            k (s, "xnob", "XNOB", 214, 126, 11);
            s.title ("TIME ELEMENT", 150, 168, 10, 140).colour = whiteC;
            s.led (60, 176);
            auto& hl = s.led (240, 176, hex (0xff7fd0ff)); hl.param = "hold"; hl.bypass = false;
            s.stomp (60, 204, 11, "ON / OFF");
            auto& h = s.stomp (240, 204, 11); h.bypass = false; h.param = "hold";
            s.text ("HOLD", 240, 222, 6.5f, whiteC);
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss RE-20: three-head tape echo with spring reverb -------------------------------
    {
        PedalDef d;
        d.typeId = "p_re20"; d.name = "Twin Tape Echo"; d.category = "Delay"; d.colour = hex (0xff58784f);
        d.info = basedOn ("Boss RE-20", "three playback heads and a spring reverb in twelve modes, Repeat Rate, Intensity, Echo Volume, Bass / Treble and the input drive into the tape.");
        d.params = { choice ("mode", "Mode", { "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12" }, 6),
                     knob ("bass", "Bass", 0.5f), knob ("treble", "Treble", 0.5f), knob ("reverb", "Reverb Vol", 0.3f),
                     knob ("input", "Input", 0.45f), knob ("rate", "Repeat Rate", 0.5f), knob ("intensity", "Intensity", 0.4f), knob ("echo", "Echo Vol", 0.5f),
                     toggle ("tails", "Trails", true) };
        d.tailsParam = "tails";
        d.make = delay ([] (const float* v, DelayCore::Settings& s, DelayState&)
        {
            // heads 1 / 2 / 3 per mode (RE-201 layout): 1-4 echo, 5-11 echo + reverb, 12 reverb only
            static constexpr int heads[12] = { 1, 2, 4, 6, 1, 2, 4, 3, 6, 5, 7, 0 };
            const int m = juce::roundToInt (v[0]);
            const int h = heads[m];
            s.heads.clear();
            for (int i = 0; i < 3; ++i)
                if (h & (1 << i))
                    s.heads.push_back ({ (float) (i + 1), 1.0f, i == 1 ? -0.35f : (i == 2 ? 0.35f : 0.0f), true });
            if (s.heads.empty()) s.heads.push_back ({ 1.0f, 0.0f, 0.0f, false });
            s.character = Ch::tape;
            s.timeL = s.timeR = expMap (1.0f - v[5], 62.0f, 190.0f); // head 1; heads 2 / 3 are 2x and 3x
            s.fbL = s.fbR = v[6] * 1.08f;
            s.mix = v[7] * 1.3f;
            s.lowCutHz = expMap (1.0f - v[1], 50.0f, 420.0f);
            s.toneHz = expMap (v[2], 1600.0f, 7000.0f);
            s.drive = v[4] * 0.7f;
            s.wow = 0.35f; s.flutter = 0.3f; s.noise = 0.18f; s.glideMs = 400.0f;
            s.springMix = (m >= 4 ? 1.0f : 0.0f) * v[3] * 0.9f;
            s.springDecay = 2.2f;
            s.dry = 0.85f + 0.3f * v[4];
        });
        d.face = []
        {
            auto s = bossTwin (hex (0xff58784f), creamC, "TWIN TAPE ECHO", hex (0xff1d1a17),
                               { { "mode", "MODE" }, { "bass", "BASS" }, { "treble", "TREBLE" }, { "reverb", "REVERB" } },
                               { { "input", "INPUT" }, { "rate", "REPEAT RATE" }, { "intensity", "INTENSITY" }, { "echo", "ECHO VOL" } });
            s.knobs[0].style = KnobStyle::skirt;
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss DD-3: S / M / L / Hold --------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_dd3"; d.name = "Compact Delay 3"; d.category = "Delay"; d.colour = hex (0xffe9e6dc);
        d.info = basedOn ("Boss DD-3", "12-bit era digital delay: E.Level, F.Back, D.Time, ranges S (12.5-50 ms), M (50-200 ms), L (200-800 ms) and Hold.");
        d.params = { knob ("level", "E.Level", 0.45f), knob ("fb", "F.Back", 0.35f), knob ("time", "D.Time", 0.5f),
                     choice ("mode", "Mode", { "S", "M", "L", "Hold" }, 2) };
        d.make = delay ([] (const float* v, DelayCore::Settings& s, DelayState&)
        {
            const int m = juce::roundToInt (v[3]);
            static constexpr float lo[] = { 12.5f, 50.0f, 200.0f, 200.0f }, hi[] = { 50.0f, 200.0f, 800.0f, 800.0f };
            s.timeL = s.timeR = expMap (v[2], lo[m], hi[m]);
            s.fbL = s.fbR = v[1] * 1.02f;
            s.mix = v[0] * 1.2f;
            s.toneHz = 7500.0f; s.lowCutHz = 45.0f;
            s.grit = 0.22f;
            s.glideMs = 60.0f;
            s.freeze = m == 3;
        });
        d.face = []
        {
            auto s = bossCompact (hex (0xffe9e6dc), inkC, "DIGITAL DELAY CD-3",
                                  { { "level", "E.LEVEL" }, { "fb", "F.BACK" }, { "time", "D.TIME" }, { "mode", "MODE" } });
            s.knobs[3].style = KnobStyle::skirt;
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss DD-20: eleven modes, long times, display ----------------------------------------
    {
        PedalDef d;
        d.typeId = "p_dd20"; d.name = "Giga Delay 20"; d.category = "Delay"; d.colour = hex (0xffe2dfd6);
        d.info = basedOn ("Boss DD-20 Giga Delay", "eleven modes from Smooth to SOS, long delay times, E.Level, F.Back, Tone and a time display.");
        d.params = { knob ("level", "E.Level", 0.45f), knob ("fb", "F.Back", 0.35f), knob ("tone", "Tone", 0.5f),
                     choice ("mode", "Mode", { "Smooth", "Standard", "Analog", "Tape", "Twist", "Reverse", "Dual", "Pan", "Modulate", "Warp", "SOS" }, 1),
                     range ("time", "Time", 20.0f, 4000.0f, 400.0f, " ms", 500.0f), toggle ("tails", "Trails", false) };
        d.tailsParam = "tails";
        d.make = delay ([] (const float* v, DelayCore::Settings& s, DelayState&)
        {
            const int m = juce::roundToInt (v[3]);
            s.timeL = s.timeR = v[4];
            s.fbL = s.fbR = v[1] * 1.02f;
            s.mix = v[0] * 1.2f;
            const float t = v[2];
            s.toneHz = t < 0.5f ? expMap (t * 2.0f, 1500.0f, 16000.0f) : 16000.0f;
            s.lowCutHz = t > 0.5f ? expMap ((t - 0.5f) * 2.0f, 30.0f, 900.0f) : 30.0f;
            switch (m)
            {
                case 0: s.diffusion = 0.35f; s.toneHz = std::min (s.toneHz, 9000.0f); break;
                case 2: s.character = Ch::analog; break;
                case 3: s.character = Ch::tape; s.wow = 0.3f; s.flutter = 0.3f; s.noise = 0.2f; break;
                case 4: s.modDepthMs = 7.0f; s.modRate = 0.18f; s.glideMs = 900.0f; s.fbL = s.fbR = std::min (1.05f, s.fbL * 1.15f); break;
                case 5: s.reverse = 1.0f; break;
                case 6: s.heads = { { 1.0f, 1.0f, -0.4f, true }, { 0.5f, 0.7f, 0.4f, true } }; break;
                case 7: s.pingpong = true; break;
                case 8: s.modDepthMs = 3.5f; s.modRate = 0.9f; break;
                case 9: s.diffusion = 0.65f; s.duck = 0.6f; s.fbL = s.fbR = std::min (1.05f, s.fbL * 1.12f); break;
                case 10: s.fbL = s.fbR = 0.995f; s.toneHz = 16000.0f; s.lowCutHz = 30.0f; break;
                default: break;
            }
        });
        d.face = []
        {
            FaceSpec s;
            s.width = 300; s.height = 336; s.corner = 12;
            s.body = hex (0xffe2dfd6); s.ink = inkC; s.key = "GIGA DELAY";
            s.panels.push_back ({ { 9, 9, 282, 134 }, hex (0xff1d1a17), 6, true });
            s.knobRow (38, 11.5f, KnobStyle::boss, { { "level", "E.LEVEL" }, { "fb", "F.BACK" }, { "tone", "TONE" }, { "mode", "MODE" } }, 12, 288);
            s.knobs[3].style = KnobStyle::skirt;
            s.screens.push_back ({ { 26, 88, 150, 34 }, {}, "time", hex (0xffff6a4a) });
            s.knob ("time", "TIME", 236, 104, 18, KnobStyle::boss).ticks = false;
            s.led (28, 160);
            s.text ("CHECK", 37, 160.5f, 6.5f, inkC, true).left = true;
            s.title ("GIGA DELAY CD-20", 150, 161, 14.5f, 180);
            s.plates.push_back ({ 9, 181, 132, 143 });
            s.plates.push_back ({ 159, 181, 132, 143 });
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss DM-2W: BBD analog delay, Standard / Custom ---------------------------------------
    {
        PedalDef d;
        d.typeId = "p_dm2w"; d.name = "Analog Echo 2W"; d.category = "Delay"; d.colour = hex (0xff7a5aa6);
        d.info = basedOn ("Boss DM-2W", "bucket-brigade analog delay: Repeat Rate, Echo, Intensity; Standard (20-300 ms) and Custom (40-800 ms, brighter).");
        d.params = { knob ("rate", "Repeat Rate", 0.5f), knob ("echo", "Echo", 0.45f), knob ("intensity", "Intensity", 0.4f),
                     choice ("mode", "Mode", { "Std", "Custom" }, 0) };
        d.make = delay ([] (const float* v, DelayCore::Settings& s, DelayState&)
        {
            const bool custom = v[3] > 0.5f;
            s.character = Ch::analog;
            s.timeL = s.timeR = custom ? expMap (v[0], 40.0f, 800.0f) : expMap (v[0], 20.0f, 300.0f);
            s.fbL = s.fbR = v[2] * 1.08f;
            s.mix = v[1] * 1.3f;
            s.toneHz = custom ? 6500.0f : 4200.0f; s.lowCutHz = 70.0f;
            s.modDepthMs = 0.06f; s.modRate = 0.4f; s.noise = 0.25f; s.glideMs = 200.0f;
        });
        d.face = []
        {
            auto s = bossCompact (hex (0xff7a5aa6), creamC, "ANALOG ECHO AE-2W",
                                  { { "rate", "REPEAT RATE" }, { "echo", "ECHO" }, { "intensity", "INTENSITY" } });
            s.toggle ({}, 128, 86, choicePositions ("mode", { "STD", "CUS" }));
            return s;
        };
        out.push_back (d);
    }

    // ---- DOD Rubberneck: analog delay with a pitch-bending regen footswitch --------------------
    {
        PedalDef d;
        d.typeId = "p_rubberneck"; d.name = "Rubber Neck"; d.category = "Delay"; d.colour = hex (0xff3d4b55);
        d.info = basedOn ("DOD Rubberneck", "analog delay (30 ms - 1 s) with Gain, Tone, Repeats, modulation and the Rubberneck switch that bends the time and runs the repeats into self-oscillation.");
        d.params = { knob ("gain", "Gain", 0.4f), knob ("tone", "Tone", 0.5f), range ("time", "Time", 30.0f, 1000.0f, 350.0f, " ms", 300.0f),
                     knob ("repeats", "Repeats", 0.4f), range ("speed", "Rate", 0.1f, 8.0f, 0.6f, " Hz", 1.5f), knob ("depth", "Depth", 0.2f),
                     knob ("regen", "Regen", 0.6f), toggle ("neck", "Rubberneck", false), toggle ("tails", "Tails", true) };
        d.tailsParam = "tails";
        d.make = delay ([] (const float* v, DelayCore::Settings& s, DelayState&)
        {
            const bool neck = v[7] > 0.5f;
            s.character = Ch::analog;
            s.drive = v[0] * 0.9f;
            s.toneHz = expMap (v[1], 1500.0f, 7500.0f); s.lowCutHz = 60.0f;
            s.timeL = s.timeR = v[2] * (neck ? 1.0f - 0.55f * v[6] : 1.0f);
            s.glideMs = neck ? 1400.0f : 220.0f;
            s.fbL = s.fbR = neck ? 1.03f + 0.1f * v[6] : v[3] * 1.05f;
            s.modRate = v[4]; s.modDepthMs = v[5] * 4.0f;
            s.mix = 0.75f; s.noise = 0.2f;
        });
        d.face = []
        {
            auto s = box (150, 262, hex (0xff3d4b55), creamC, 10);
            k (s, "gain", "GAIN", 30, 40, 10);
            k (s, "tone", "TONE", 75, 40, 10);
            k (s, "repeats", "REPEATS", 120, 40, 10);
            k (s, "time", "TIME", 62, 100, 16);
            s.toggle ("TAILS", 124, 104, togglePositions ("tails", "OFF", "ON"));
            k (s, "speed", "RATE", 30, 156, 10);
            k (s, "depth", "DEPTH", 75, 156, 10);
            k (s, "regen", "REGEN", 120, 156, 10);
            s.title ("RUBBER NECK", 75, 196, 11, 130).colour = creamC;
            s.led (40, 212);
            auto& nl = s.led (110, 212, hex (0xffff7a3d)); nl.param = "neck"; nl.bypass = false;
            s.stomp (40, 238, 11);
            auto& ns = s.stomp (110, 238, 11); ns.bypass = false; ns.param = "neck";
            return s;
        };
        out.push_back (d);
    }

    // ---- Chase Bliss x EAE Big Time: faders, voicings, motion, pitch scale ---------------------
    {
        PedalDef d;
        d.typeId = "p_bigtime"; d.name = "Grand Time"; d.category = "Delay"; d.colour = hex (0xffe6dcc2);
        d.info = basedOn ("Chase Bliss x Electronic Audio Experiments Big Time", "six faders (Color, Time, Cluster, Tilt EQ, Feedback, Wet), four voicings, motion (sine / square / envelope) and pitch in the repeats.");
        d.params = { knob ("color", "Color", 0.35f), range ("time", "Time", 20.0f, 2500.0f, 450.0f, " ms", 500.0f), knob ("cluster", "Cluster", 0.2f),
                     knob ("tilt", "Tilt EQ", 0.5f), knob ("feedback", "Feedback", 0.4f), knob ("wet", "Wet", 0.4f),
                     choice ("voicing", "Voicing", { "HiFi", "Focus", "Warm", "Analog" }, 2),
                     choice ("motion", "Motion", { "Off", "Sine", "Square", "Env" }, 0),
                     choice ("scale", "Pitch", { "Off", "Oct Up", "Fifth", "Oct Down" }, 0),
                     toggle ("hold", "Hold", false) };
        d.make = delay ([] (const float* v, DelayCore::Settings& s, DelayState& st)
        {
            const int voice = juce::roundToInt (v[6]), motion = juce::roundToInt (v[7]), scale = juce::roundToInt (v[8]);
            s.timeL = v[1]; s.timeR = v[1] * 1.012f;
            s.diffusion = v[2];
            s.fbL = s.fbR = v[4] * 1.08f;
            s.mix = v[5] * 1.3f;
            s.drive = v[0] * 0.9f;
            static constexpr Ch chars[] = { Ch::digital, Ch::digital, Ch::tape, Ch::analog };
            static constexpr float tone[] = { 17000, 6500, 4800, 5200 }, low[] = { 30, 320, 90, 70 };
            s.character = chars[voice];
            const float t = v[3];
            s.toneHz = tone[voice] * (t < 0.5f ? expMap (t * 2.0f, 0.25f, 1.0f) : 1.0f);
            s.lowCutHz = low[voice] * (t > 0.5f ? expMap ((t - 0.5f) * 2.0f, 1.0f, 8.0f) : 1.0f);
            if (voice == 0) s.grit = v[0] * 0.5f;
            if (motion == 1) { s.modDepthMs = 3.0f; s.modRate = 0.6f; }
            if (motion == 2) { s.modDepthMs = 1.5f; s.modRate = 0.5f; s.modShape = vfx::dsp::Lfo::square; s.glideMs = 30.0f; }
            if (motion == 3) { s.timeL *= 1.0f + 0.35f * std::min (1.0f, st.env * 4.0f); s.timeR = s.timeL * 1.012f; s.glideMs = 300.0f; }
            static constexpr float ratios[] = { 0.0f, 2.0f, 1.4983f, 0.5f };
            s.pitchRatio = ratios[scale]; s.pitchMix = scale == 0 ? 0.0f : 0.6f;
            s.freeze = v[9] > 0.5f;
        });
        d.face = []
        {
            auto s = box (300, 286, hex (0xffe6dcc2), inkC, 8);
            const char* ids[] = { "color", "time", "cluster", "tilt", "feedback", "wet" };
            const char* labels[] = { "COLOR", "TIME", "CLUSTER", "TILT EQ", "FDBK", "WET" };
            for (int i = 0; i < 6; ++i)
            {
                FFader f; f.param = ids[i]; f.label = labels[i]; f.x = 35.0f + 46.0f * (float) i; f.y = 26; f.length = 82;
                s.faders.push_back (f);
            }
            auto group = [&s] (const char* label, const char* param, juce::StringArray names, float x)
            {
                FButtons b; b.label = label; b.x = x; b.y = 168; b.spacing = 22;
                b.positions = choicePositions (param, names);
                s.buttons.push_back (b);
            };
            group ("VOICING", "voicing", { "HIFI", "FOCUS", "WARM", "ANLG" }, 22);
            group ("MOTION", "motion", { "OFF", "SINE", "SQR", "ENV" }, 117);
            group ("PITCH", "scale", { "OFF", "+8VA", "5TH", "-8VA" }, 212);
            s.title ("GRAND TIME", 150, 210, 11, 120).colour = inkC;
            s.led (70, 228);
            auto& hl = s.led (230, 228, hex (0xff4aa8ff)); hl.param = "hold"; hl.bypass = false;
            s.stomp (70, 256, 11);
            auto& h = s.stomp (230, 256, 11); h.bypass = false; h.param = "hold";
            return s;
        };
        out.push_back (d);
    }

    // ---- Cosmodio Horoscope: sequenced multi-tap delay in constellations ----------------------
    {
        PedalDef d;
        d.typeId = "p_horoscope"; d.name = "Star Sign"; d.category = "Delay"; d.colour = hex (0xff1f2440);
        d.info = basedOn ("Cosmodio Horoscope", "multi-tap delay whose taps form 'constellations' and are stepped by a sequencer; Blend, Feedback, Time, Tone, Step Rate, Drift, Precise / Diffuse.");
        d.params = { knob ("blend", "Blend", 0.4f), knob ("feedback", "Feedback", 0.35f), range ("time", "Time", 40.0f, 1500.0f, 420.0f, " ms", 400.0f),
                     knob ("tone", "Tone", 0.55f),
                     choice ("const", "Constellation", { "Aries", "Taurus", "Gemini", "Cancer", "Leo", "Virgo", "Libra", "Scorpio" }, 0),
                     choice ("seq", "Sequence", { "Off", "Pulse", "Climb", "Fall", "Random" }, 1),
                     range ("step", "Step Rate", 0.25f, 12.0f, 3.0f, " Hz", 2.5f), knob ("drift", "Drift", 0.2f),
                     choice ("diffuse", "Character", { "Precise", "Diffuse" }, 0) };
        d.make = delay ([] (const float* v, DelayCore::Settings& s, DelayState& st)
        {
            // four taps per constellation: time ratio and pan
            static constexpr float ratio[8][4] = { { 0.25f, 0.5f, 0.75f, 1.0f }, { 0.33f, 0.66f, 0.83f, 1.0f }, { 0.125f, 0.375f, 0.625f, 1.0f },
                                                   { 0.2f, 0.4f, 0.8f, 1.0f },  { 0.5f, 0.625f, 0.875f, 1.0f }, { 0.166f, 0.5f, 0.666f, 1.0f },
                                                   { 0.3f, 0.45f, 0.7f, 1.0f },  { 0.0625f, 0.25f, 0.5625f, 1.0f } };
            static constexpr float pan[4] = { -0.7f, 0.7f, -0.3f, 0.3f };
            const int c = juce::roundToInt (v[4]), seq = juce::roundToInt (v[5]);
            if (st.tickStep (v[6]) && seq == 4)
                for (int i = 0; i < 4; ++i) st.gains[(size_t) (4 + i)] = st.rng.uni() < 0.55f ? 1.0f : 0.0f;
            s.heads.clear();
            for (int i = 0; i < 4; ++i)
            {
                float target = 1.0f;
                const int pos = st.step % 4;
                if (seq == 1) target = i == pos ? 1.0f : 0.15f;
                else if (seq == 2) target = i <= pos ? 1.0f : 0.0f;
                else if (seq == 3) target = i >= 3 - pos ? 1.0f : 0.0f;
                else if (seq == 4) target = st.gains[(size_t) (4 + i)];
                const float g = st.glide (i, target, 20.0f);
                s.heads.push_back ({ ratio[c][i], (0.55f + 0.15f * (float) i) * g, pan[i], i == 3 });
            }
            s.timeL = s.timeR = v[2];
            s.fbL = s.fbR = v[1] * 1.05f;
            s.mix = v[0] * 1.6f; s.dry = 1.0f - 0.4f * v[0] * v[0];
            s.toneHz = expMap (v[3], 1500.0f, 15000.0f); s.lowCutHz = 70.0f;
            s.modDepthMs = v[7] * 4.0f; s.modRate = 0.25f + v[7]; s.modShape = vfx::dsp::Lfo::smoothRandom;
            s.diffusion = v[8] > 0.5f ? 0.75f : 0.0f;
        });
        d.face = []
        {
            const auto gold = hex (0xffd9b45a);
            auto s = box (200, 262, hex (0xff1f2440), gold, 10);
            s.finish = Finish::textured;
            k (s, "blend", "BLEND", 28, 40, 10, KnobStyle::metal);
            k (s, "feedback", "FDBK", 76, 40, 10, KnobStyle::metal);
            k (s, "time", "TIME", 124, 40, 10, KnobStyle::metal);
            k (s, "tone", "TONE", 172, 40, 10, KnobStyle::metal);
            k (s, "const", "CONST", 28, 98, 10, KnobStyle::metal);
            k (s, "seq", "SEQUENCE", 76, 98, 10, KnobStyle::metal);
            k (s, "step", "STEP", 124, 98, 10, KnobStyle::metal);
            k (s, "drift", "DRIFT", 172, 98, 10, KnobStyle::metal);
            s.toggle ({}, 100, 150, choicePositions ("diffuse", { "PRECISE", "DIFFUSE" }));
            // a few stars
            for (auto p : { juce::Point<float> (20, 150), juce::Point<float> (36, 170), juce::Point<float> (166, 146), juce::Point<float> (182, 172), juce::Point<float> (150, 160) })
                s.text ("*", p.x, p.y, 7, gold.withAlpha (0.7f), false);
            s.title ("STAR SIGN", 100, 190, 13, 170).colour = gold;
            s.led (100, 208, hex (0xffd9b45a));
            s.stomp (100, 236, 12);
            return s;
        };
        out.push_back (d);
    }

    // every delay pedal: Sync + Note (1/1 ... 1/32), shown under the pedal
    for (auto& d : out)
    {
        if (d.category != "Delay" || d.typeId.isEmpty())
            continue;
        const int idx = (int) d.params.size();
        d.params.push_back (toggle ("sync", "Sync", false));
        d.params.push_back (choice ("note", "Note", vfx::noteDivisionNames(), 4));
        d.make = [mk = d.make, idx]
        {
            auto e = mk();
            if (auto* de = dynamic_cast<DelayEngine*> (e.get())) de->syncIndex = idx;
            return e;
        };
    }
}

} // namespace vfx::pedals
