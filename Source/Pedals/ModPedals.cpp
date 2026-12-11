// Modulation pedals. Voicings are built from manuals, schematics and published descriptions of the
// originals (not from measurements). Product names belong to their owners; no affiliation.
#include "PedalBlock.h"
#include "../Dsp/ModCore.h"

namespace vfx::pedals
{
using namespace vfx::ui;
using vfx::dsp::ModCore;
using MType = ModCore::Type;
using vfx::dsp::expMap;
using vfx::dsp::lerp;
using vfx::dsp::Lfo;

namespace
{
const juce::Colour inkC { 0xff1b140f }, creamC { 0xffefe2bd };
juce::Colour hex (juce::uint32 c) { return juce::Colour (c); }
juce::String basedOn (const char* what, const char* desc)
{
    return juce::String ("Based on ") + what + ": " + desc + " (Product names belong to their owners; no affiliation.)";
}

// Running state handed to a pedal's mapping each block.
struct ModState
{
    double sampleRate = 48000.0;
    float blockSec = 0.01f;
    float env = 0.0f;          // input level, smoothed (fast attack, 250 ms release)
    float rise = 1.0f;         // 0 -> 1 after the playing starts again (Rise Time)
    float quietSec = 1.0f;     // how long the input has been silent
    // post stage set by the mapping: auto-pan (BF-3 Gate / Pan)
    float panHz = 0.0f, panDepth = 0.0f;
};

using ModMap = std::function<void (const float* v, ModCore::Settings& s, ModState& st)>;

class ModEngine : public PedalEngine
{
public:
    explicit ModEngine (ModMap m) : map (std::move (m)) {}
    void prepare (double sr, int maxBlock) override { core.prepare (sr, maxBlock); st.sampleRate = sr; }
    void reset() override { core.reset(); }
    void process (float* L, float* R, int n, const float* v, const PedalContext& ctx) override
    {
        float peak = 0.0f;
        for (int i = 0; i < n; ++i) peak = std::max (peak, std::abs (L[i]) + std::abs (R[i]));
        st.blockSec = (float) n / (float) ctx.sampleRate;
        st.env = std::max (peak * 0.5f, st.env * std::exp (-st.blockSec / 0.25f));
        st.quietSec = peak < 0.003f ? st.quietSec + st.blockSec : 0.0f;
        st.panHz = st.panDepth = 0.0f;
        ModCore::Settings s;
        map (v, s, st);
        core.process (L, R, n, s, ctx.tails ? 0.0f : 1.0f);

        if (st.panDepth > 0.0f && ! ctx.tails) // equal-power auto-pan after the core
            for (int i = 0; i < n; ++i)
            {
                panLfo.advance (st.panHz, ctx.sampleRate);
                const float p = 0.5f + 0.5f * st.panDepth * panLfo.value (Lfo::sine, panLfo.phase);
                const float m = 0.5f * (L[i] + R[i]);
                L[i] = lerp (L[i], m * std::cos (p * 1.5707963f) * 1.41421f, st.panDepth);
                R[i] = lerp (R[i], m * std::sin (p * 1.5707963f) * 1.41421f, st.panDepth);
            }
    }

private:
    ModMap map;
    ModCore core;
    ModState st;
    Lfo panLfo;
};

std::function<std::unique_ptr<PedalEngine>()> mod (ModMap m)
{
    return [m] { return std::make_unique<ModEngine> (m); };
}

// Compact pedal with the LED moved to the left, so a mode switch fits on the right.
FaceSpec compactWithSwitch (juce::Colour body, juce::Colour ink, const juce::String& title,
                            std::vector<std::pair<juce::String, juce::String>> knobs)
{
    auto s = bossCompact (body, ink, title, std::move (knobs));
    s.leds[0].x = 24;
    for (auto& t : s.texts)
        if (t.text == "CHECK") t.x = 33;
    return s;
}
} // namespace

// ===========================================================================
void addModPedalsBatch2 (std::vector<PedalDef>& out); // ModPedals2.cpp
void addModPedalsBatch3 (std::vector<PedalDef>& out); // ModPedals3.cpp

void addModPedals (std::vector<PedalDef>& out)
{
    // ---- Boss BF-3: flanger with Ultra, Gate / Pan and Momentary ------------------------------
    {
        PedalDef d;
        d.typeId = "p_bf3"; d.name = "Compact Flanger 3"; d.category = "Modulation"; d.colour = hex (0xff6c4f9a);
        d.info = basedOn ("Boss BF-3 Flanger", "Manual, Res, Depth, Rate and four modes: Standard, Ultra (deeper, wider), Gate / Pan "
                                               "(flange plus auto-pan) and Momentary (the sweep follows your picking).");
        d.params = { knob ("manual", "Manual", 0.45f), knob ("res", "Res", 0.55f), knob ("depth", "Depth", 0.6f), knob ("rate", "Rate", 0.35f),
                     choice ("mode", "Mode", { "Standard", "Ultra", "Gate/Pan", "Momentary" }, 0) };
        d.make = mod ([] (const float* v, ModCore::Settings& s, ModState& st)
        {
            const int m = juce::roundToInt (v[4]);
            s.type = MType::flanger;
            s.centreMs = expMap (v[0], 0.35f, 6.0f);
            s.depthMs = s.centreMs * 0.85f * v[2];
            s.feedback = v[1] * (m == 1 ? 0.93f : 0.85f);
            s.rateHz = expMap (v[3], 0.06f, 8.0f);
            s.shape = Lfo::triangle;
            s.mix = 0.6f;
            s.bbd = 0.55f;
            if (m == 1) { s.depthMs = s.centreMs * 0.97f * v[2]; s.stereoPhase = 0.25f; s.mix = 0.7f; }
            if (m == 2) { st.panHz = expMap (v[3], 0.3f, 10.0f); st.panDepth = 0.85f; s.rateHz = 0.15f; }
            if (m == 3) // Momentary: no LFO, the notch rides the picking dynamics
            {
                s.rateHz = 0.0f;
                s.depthMs = 0.0f;
                s.centreMs = std::clamp (s.centreMs * (1.0f + 6.0f * v[2] * std::min (1.0f, st.env * 3.0f)), 0.3f, 12.0f);
            }
        });
        d.face = []
        {
            auto s = bossCompact (hex (0xff6c4f9a), creamC, "FLANGER CF-3",
                                  { { "manual", "MANUAL" }, { "res", "RES" }, { "depth", "DEPTH" }, { "rate", "RATE" } });
            return s;
        };
        // the mode is a concentric switch on the real unit: here it is the plain selector under the stage
        out.push_back (d);
    }

    // ---- Boss CE-2W: CE-2 chorus, CE-1 chorus (stereo) and CE-1 vibrato -----------------------
    {
        PedalDef d;
        d.typeId = "p_ce2w"; d.name = "Chorus 2W"; d.category = "Modulation"; d.colour = hex (0xff7fc3e3);
        d.info = basedOn ("Boss CE-2W", "BBD chorus with Rate and Depth and three voices: CE-2 (warm mono chorus), CE-1 chorus "
                                        "(wide stereo) and CE-1 vibrato (pitch only).");
        d.params = { knob ("rate", "Rate", 0.35f), knob ("depth", "Depth", 0.55f), choice ("mode", "Mode", { "CE-2", "CE-1", "VIB" }, 0) };
        d.make = mod ([] (const float* v, ModCore::Settings& s, ModState&)
        {
            const int m = juce::roundToInt (v[2]);
            s.type = m == 2 ? MType::vibrato : MType::chorus;
            s.rateHz = expMap (v[0], 0.1f, 6.5f);
            s.centreMs = 6.5f;
            s.depthMs = lerp (0.25f, 3.2f, v[1]);
            s.shape = Lfo::triangle;
            s.bbd = 0.75f;
            s.mix = 0.55f;
            if (m == 1) { s.antiphaseWet = true; s.depthMs *= 0.8f; s.bbd = 0.85f; s.level = 1.05f; }
            if (m == 2) { s.dryLevel = 0.0f; s.mix = 1.0f; s.centreMs = 5.0f; s.depthMs = lerp (0.3f, 4.0f, v[1]); s.rateHz = expMap (v[0], 0.5f, 9.0f); }
        });
        d.face = []
        {
            auto s = compactWithSwitch (hex (0xff7fc3e3), inkC, "CHORUS CC-2W", { { "rate", "RATE" }, { "depth", "DEPTH" } });
            s.toggle ({}, 108, 86, choicePositions ("mode", { "CE-2", "CE-1", "VIB" }));
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss CE-5: stereo chorus with a two-band filter --------------------------------------
    {
        PedalDef d;
        d.typeId = "p_ce5"; d.name = "Chorus Ensemble 5"; d.category = "Modulation"; d.colour = hex (0xffa7d3e6);
        d.info = basedOn ("Boss CE-5 Chorus Ensemble", "stereo chorus with E.Level, Rate, Depth and a dual Low / High filter on the effect.");
        d.params = { knob ("level", "E.Level", 0.6f), knob ("rate", "Rate", 0.35f), knob ("depth", "Depth", 0.5f),
                     knob ("lo", "Filter Lo", 0.6f), knob ("hi", "Filter Hi", 0.5f) };
        d.make = mod ([] (const float* v, ModCore::Settings& s, ModState&)
        {
            s.type = MType::chorus;
            s.mix = v[0] * 0.9f;
            s.rateHz = expMap (v[1], 0.1f, 7.0f);
            s.centreMs = 7.0f;
            s.depthMs = lerp (0.3f, 3.0f, v[2]);
            s.antiphaseWet = true;
            s.bbd = 0.35f;
            s.wetHighpassHz = expMap (1.0f - v[3], 20.0f, 700.0f);
            s.wetLowpassHz = expMap (v[4], 2200.0f, 18000.0f);
        });
        d.face = []
        {
            auto s = bossCompact (hex (0xffa7d3e6), inkC, "CHORUS ENSEMBLE CC-5",
                                  { { "level", "E.LEVEL" }, { "rate", "RATE" }, { "depth", "DEPTH" }, { "hi", "FILTER" } });
            // concentric filter knob: the inner (High) is the drawn knob, the outer (Low) a small one beside it
            s.knob ("lo", "LO", s.knobs[3].x, s.knobs[3].y + 30, 6.5f, KnobStyle::mini);
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss CH-1: bright stereo chorus with EQ ----------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_ch1"; d.name = "Super Chorus 1"; d.category = "Modulation"; d.colour = hex (0xff2c86c9);
        d.info = basedOn ("Boss CH-1 Super Chorus", "clear, bright stereo chorus with E.Level, EQ, Rate and Depth.");
        d.params = { knob ("level", "E.Level", 0.6f), knob ("eq", "EQ", 0.55f), knob ("rate", "Rate", 0.3f), knob ("depth", "Depth", 0.5f) };
        d.make = mod ([] (const float* v, ModCore::Settings& s, ModState&)
        {
            s.type = MType::chorus;
            s.mix = v[0] * 0.95f;
            s.wetLowpassHz = expMap (v[1], 2500.0f, 19000.0f);
            s.wetHighpassHz = expMap (v[1], 40.0f, 260.0f);
            s.rateHz = expMap (v[2], 0.1f, 8.0f);
            s.centreMs = 8.0f;
            s.depthMs = lerp (0.25f, 3.4f, v[3]);
            s.antiphaseWet = true;
            s.bbd = 0.2f;
        });
        d.face = []
        {
            return bossCompact (hex (0xff2c86c9), inkC, "SUPER CHORUS SC-1",
                                { { "level", "E.LEVEL" }, { "eq", "EQ" }, { "rate", "RATE" }, { "depth", "DEPTH" } });
        };
        out.push_back (d);
    }

    // ---- Boss DC-2W: Dimension C buttons 1-4, plus S-Custom -----------------------------------
    {
        PedalDef d;
        d.typeId = "p_dc2w"; d.name = "Dimension 2W"; d.category = "Modulation"; d.colour = hex (0xffd9dcdc);
        d.info = basedOn ("Boss DC-2W Dimension C", "the four Dimension buttons (subtle to wide, no obvious wobble) and an S-Custom mode "
                                                    "where Rate and Depth set the motion yourself.");
        d.params = { knob ("rate", "Rate", 0.3f), knob ("depth", "Depth", 0.4f), choice ("dim", "Dimension", { "1", "2", "3", "4" }, 1),
                     choice ("mode", "Mode", { "Standard", "S-Custom" }, 0) };
        d.make = mod ([] (const float* v, ModCore::Settings& s, ModState&)
        {
            const int b = juce::roundToInt (v[2]);
            static constexpr float rate[] = { 0.25f, 0.3f, 0.42f, 0.55f }, depth[] = { 0.35f, 0.55f, 0.8f, 1.1f }, mix[] = { 0.45f, 0.55f, 0.62f, 0.7f };
            s.type = MType::dimension;
            s.centreMs = 7.5f;
            s.rateHz = rate[b];
            s.depthMs = depth[b];
            s.mix = mix[b];
            s.bbd = 0.4f;
            if (juce::roundToInt (v[3]) == 1)
            {
                s.rateHz = expMap (v[0], 0.1f, 4.0f);
                s.depthMs = lerp (0.2f, 2.5f, v[1]);
            }
        });
        d.face = []
        {
            // knobs on top, the LED between them, the four Dimension buttons in a row, mode switch right
            auto s = bossCompact (hex (0xffd9dcdc), inkC, "DIMENSION CD-2W", { { "rate", "RATE" }, { "depth", "DEPTH" } });
            s.leds[0].x = 75; s.leds[0].y = 46;
            s.texts.erase (std::remove_if (s.texts.begin(), s.texts.end(), [] (const FText& t) { return t.text == "CHECK"; }), s.texts.end());
            FButtons bt;
            bt.x = 22; bt.y = 88; bt.spacing = 22;
            bt.positions = choicePositions ("dim", { "1", "2", "3", "4" });
            s.buttons.push_back (bt);
            s.toggle ({}, 124, 86, choicePositions ("mode", { "STD", "CUS" }));
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss PH-3: 4 / 8 / 10 / 12 stages, Rise, Fall and Step -------------------------------
    {
        PedalDef d;
        d.typeId = "p_ph3"; d.name = "Phase Shifter 3"; d.category = "Modulation"; d.colour = hex (0xffb9c7d9);
        d.info = basedOn ("Boss PH-3 Phase Shifter", "Rate, Depth, Res and seven modes: 4, 8, 10 and 12 stages, Rise and Fall (one-way sweeps) "
                                                     "and Step (sample-and-hold steps).");
        d.params = { knob ("rate", "Rate", 0.35f), knob ("depth", "Depth", 0.65f), knob ("res", "Res", 0.4f),
                     choice ("mode", "Mode", { "4 Stage", "8 Stage", "10 Stage", "12 Stage", "Rise", "Fall", "Step" }, 0) };
        d.make = mod ([] (const float* v, ModCore::Settings& s, ModState&)
        {
            const int m = juce::roundToInt (v[3]);
            static constexpr int stages[] = { 4, 8, 10, 12, 8, 8, 8 };
            s.type = MType::phaser;
            s.stages = stages[m];
            s.rateHz = expMap (v[0], 0.05f, 8.0f);
            s.sweepLoHz = 140.0f;
            s.sweepHiHz = s.sweepLoHz * (1.5f + 22.0f * v[1]);
            s.feedback = -0.85f * v[2];
            s.mix = 0.5f;
            s.dryLevel = 0.5f;
            // dry + wet at half each: back to about unity between the notches; more stages = more notches,
            // measured on guitar-like notes and levelled per mode
            static constexpr float lev[] = { 1.27f, 1.49f, 1.56f, 1.58f, 1.58f, 1.46f, 1.58f };
            s.level = lev[m];
            s.stereoPhase = 0.08f;
            if (m == 4) s.shape = Lfo::saw;
            if (m == 5) s.shape = Lfo::rampDown;
            if (m == 6) { s.shape = Lfo::random; s.rateHz = expMap (v[0], 0.5f, 16.0f); }
        });
        d.face = []
        {
            auto s = bossCompact (hex (0xffb9c7d9), inkC, "PHASE SHIFTER PS-3",
                                  { { "rate", "RATE" }, { "depth", "DEPTH" }, { "res", "RES" }, { "mode", "MODE" } });
            s.knobs[3].style = KnobStyle::skirt;
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss TR-2: optical tremolo, Rate / Wave / Depth --------------------------------------
    {
        PedalDef d;
        d.typeId = "p_tr2"; d.name = "Tremolo 2"; d.category = "Modulation"; d.colour = hex (0xff3a9a63);
        d.info = basedOn ("Boss TR-2 Tremolo", "photocell-style tremolo: Rate, Wave (triangle to square) and Depth.");
        d.params = { knob ("rate", "Rate", 0.45f), knob ("wave", "Wave", 0.3f), knob ("depth", "Depth", 0.6f) };
        d.make = mod ([] (const float* v, ModCore::Settings& s, ModState&)
        {
            s.type = MType::tremolo;
            s.rateHz = expMap (v[0], 0.6f, 12.0f);
            s.shape = Lfo::triangle;
            s.squareness = v[1];
            s.tremDepth = v[2];
            s.opticalLagMs = lerp (9.0f, 3.0f, v[1]); // the lamp rounds a square wave a little
        });
        d.face = []
        {
            return bossCompact (hex (0xff3a9a63), inkC, "TREMOLO TM-2", { { "rate", "RATE" }, { "wave", "WAVE" }, { "depth", "DEPTH" } });
        };
        out.push_back (d);
    }

    // ---- Boss VB-2W: BBD vibrato with Rise Time ------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_vb2w"; d.name = "Vibrato 2W"; d.category = "Modulation"; d.colour = hex (0xff4e2a5e);
        d.info = basedOn ("Boss VB-2W Vibrato", "pure pitch vibrato from a bucket brigade: Rate, Depth, Rise Time (the vibrato swells in "
                                                "when you start playing after a pause) and Standard / Custom voicing.");
        d.params = { knob ("rate", "Rate", 0.4f), knob ("depth", "Depth", 0.45f), knob ("rise", "Rise Time", 0.2f),
                     choice ("mode", "Mode", { "Standard", "Custom" }, 0) };
        d.make = mod ([] (const float* v, ModCore::Settings& s, ModState& st)
        {
            const bool custom = juce::roundToInt (v[3]) == 1;
            // Rise Time: after ~0.4 s of silence the depth starts again from zero
            if (st.quietSec > 0.4f) st.rise = 0.0f;
            const float riseSec = expMap (v[2], 0.02f, 3.0f);
            st.rise = std::min (1.0f, st.rise + st.blockSec / riseSec);
            s.type = MType::vibrato;
            s.dryLevel = 0.0f;
            s.mix = 1.0f;
            s.rateHz = expMap (v[0], 0.3f, 10.0f);
            s.centreMs = 4.0f;
            s.depthMs = lerp (0.15f, custom ? 3.8f : 2.6f, v[1]) * st.rise;
            s.bbd = custom ? 0.45f : 0.8f;
            s.level = 1.3f; // 100 % wet through the BBD filters: matched to the bypassed level
        });
        d.face = []
        {
            auto s = bossCompact (hex (0xff4e2a5e), creamC, "VIBRATO CV-2W", { { "rate", "RATE" }, { "depth", "DEPTH" }, { "rise", "RISE TIME" } });
            s.toggle ({}, 128, 86, choicePositions ("mode", { "STD", "CUS" }));
            return s;
        };
        out.push_back (d);
    }

    addModPedalsBatch2 (out);
    addModPedalsBatch3 (out);
}

} // namespace vfx::pedals
