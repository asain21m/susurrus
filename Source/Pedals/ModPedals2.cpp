// Modulation pedals, batch 2: rotary, the multi-modulation units and the pitch pedals.
// Voicings follow manuals and published descriptions of the originals (not measurements).
// Product names belong to their owners; no affiliation.
#include "PedalBlock.h"
#include "ModEngines.h"

namespace vfx::pedals
{
using namespace vfx::ui;
using vfx::dsp::ModCore;
using MType = ModCore::Type;
using vfx::dsp::expMap;
using vfx::dsp::lerp;
using vfx::dsp::Lfo;
using namespace vfx::pedals::modeng;

void addModPedalsBatch2 (std::vector<PedalDef>& out);

namespace
{
const juce::Colour inkC { 0xff1b140f }, creamC { 0xffefe2bd }, whiteC { 0xfff2efe6 };
juce::Colour hex (juce::uint32 c) { return juce::Colour (c); }
juce::String basedOn (const char* what, const char* desc)
{
    return juce::String ("Based on ") + what + ": " + desc + " (Product names belong to their owners; no affiliation.)";
}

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
void addModPedalsBatch2 (std::vector<PedalDef>& out)
{
    // ---- Boss RT-2: rotary ensemble -----------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_rt2"; d.name = "Rotary 2"; d.category = "Modulation"; d.colour = hex (0xff3e4c5e);
        d.info = basedOn ("Boss RT-2 Rotary Ensemble", "rotary speaker: horn and drum spin up and down at their own pace. "
                                                     "Rise Time, Balance (drum / horn), Drive, Level and a Slow / Fast switch.");
        d.params = { knob ("rise", "Rise Time", 0.35f), knob ("balance", "Balance", 0.55f), knob ("drive", "Drive", 0.2f),
                     knob ("level", "Level", 0.5f), toggle ("fast", "Fast", false) };
        d.make = [] { return std::make_unique<RotaryEngine> ([] (const float* v, dsp::Rotor::Settings& s, float& level)
        {
            s.riseSec = lerp (0.25f, 4.0f, v[0]);
            s.balance = v[1];
            s.drive = v[2];
            level = v[3] * 2.8f;
            s.fast = v[4] > 0.5f;
        }); };
        d.face = []
        {
            auto s = compactWithSwitch (hex (0xff3e4c5e), whiteC, "ROTARY ENSEMBLE RO-2",
                                        { { "rise", "RISE" }, { "balance", "BALANCE" }, { "drive", "DRIVE" }, { "level", "LEVEL" } });
            s.toggle ({}, 108, 86, togglePositions ("fast", "SLOW", "FAST"));
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss MD-200: twelve modulation types --------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_md200"; d.name = "Modulation 200"; d.category = "Modulation"; d.colour = hex (0xff3b3e45);
        d.info = basedOn ("Boss MD-200", "twelve modulation types in one box: Rate, Depth, Level and three type controls "
                                         "(A: feedback / resonance / shape, B: tone, C: effect mix).");
        juce::StringArray types;
        for (int i = 0; i < 12; ++i) types.add (mmNames[i]);
        d.params = { choice ("type", "Type", types, 0), knob ("rate", "Rate", 0.4f), knob ("depth", "Depth", 0.55f),
                     knob ("level", "Level", 0.5f), knob ("a", "A", 0.4f), knob ("b", "B", 0.6f), knob ("c", "C", 0.5f) };
        d.make = multiMod ([] (const float* v)
        {
            MMParams p;
            p.type = juce::roundToInt (v[0]); p.rate = v[1]; p.depth = v[2]; p.level = v[3]; p.a = v[4]; p.b = v[5]; p.c = v[6];
            return p;
        });
        d.face = []
        {
            auto s = box (230, 214, hex (0xff3b3e45), whiteC, 9);
            s.finish = Finish::metal;
            s.screens.push_back ({ { 66, 14, 98, 24 }, {}, "type", hex (0xff8fe0a0) });
            s.knob ("type", "TYPE", 34, 30, 12, KnobStyle::skirt);
            s.knob ("rate", "RATE", 196, 30, 11);
            s.knob ("depth", "DEPTH", 40, 92, 11);
            s.knob ("level", "LEVEL", 88, 92, 11);
            followType (s.knob ("a", "A", 138, 92, 10), 0, nullptr, 12);
            followType (s.knob ("b", "B", 172, 92, 10), 1, nullptr, 12);
            followType (s.knob ("c", "C", 206, 92, 10), 2, nullptr, 12);
            s.title ("MODULATION MX-200", 115, 140, 10, 170).colour = whiteC;
            s.led (64, 160);
            s.stomp (64, 188, 11, "ON / OFF");
            auto& m = s.stomp (166, 188, 11, "MEMORY"); m.bypass = false;
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss MD-500: the bigger unit, more types and a Direct level ---------------------------
    {
        PedalDef d;
        d.typeId = "p_md500"; d.name = "Modulation 500"; d.category = "Modulation"; d.colour = hex (0xff2e3238);
        d.info = basedOn ("Boss MD-500", "the flagship modulation unit (here a large selection of its types): Rate, Depth, E.Level, Direct "
                                         "and three type controls (A: feedback / resonance / shape, B: tone, C: effect mix).");
        juce::StringArray types;
        for (int i = 0; i < mmCount; ++i) types.add (mmNames[i]);
        d.params = { choice ("type", "Type", types, 0), knob ("rate", "Rate", 0.4f), knob ("depth", "Depth", 0.55f),
                     knob ("level", "E.Level", 0.5f), knob ("direct", "Direct", 1.0f), knob ("a", "A", 0.4f),
                     knob ("b", "B", 0.6f), knob ("c", "C", 0.5f) };
        d.make = multiMod ([] (const float* v)
        {
            MMParams p;
            p.type = juce::roundToInt (v[0]); p.rate = v[1]; p.depth = v[2]; p.level = v[3]; p.direct = v[4];
            p.a = v[5]; p.b = v[6]; p.c = v[7];
            return p;
        });
        d.face = []
        {
            auto s = box (300, 228, hex (0xff2e3238), whiteC, 8);
            s.finish = Finish::metal;
            s.screens.push_back ({ { 92, 12, 116, 24 }, {}, "type", hex (0xff8fe0a0) });
            s.knob ("type", "TYPE", 30, 68, 11, KnobStyle::skirt);
            s.knob ("rate", "RATE", 76, 68, 11);
            s.knob ("depth", "DEPTH", 122, 68, 11);
            s.knob ("level", "E.LEVEL", 168, 68, 11);
            s.knob ("direct", "DIRECT", 214, 68, 11);
            followType (s.knob ("a", "A", 122, 124, 10), 0, nullptr, mmCount);
            followType (s.knob ("b", "B", 168, 124, 10), 1, nullptr, mmCount);
            followType (s.knob ("c", "C", 214, 124, 10), 2, nullptr, mmCount);
            s.title ("MODULATION MX-500", 150, 168, 10, 160).colour = whiteC;
            s.led (50, 176);
            s.stomp (50, 204, 11, "ON / OFF");
            auto& b = s.stomp (150, 204, 11, "A / B"); b.bypass = false;
            auto& t = s.stomp (250, 204, 11, "TAP"); t.bypass = false;
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss MO-2: multi overtone --------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_mo2"; d.name = "Multi Overtone 2"; d.category = "Modulation"; d.colour = hex (0xff2a2a30);
        d.info = basedOn ("Boss MO-2 Multi Overtone", "adds overtones above and below what you play, for an organ-like, "
                                                      "thick sound. Balance, Lo, Hi and Mode 1-3 (octaves, octave + fifth, wide with a slow swell).");
        d.params = { knob ("balance", "Balance", 0.5f), knob ("lo", "Lo", 0.5f), knob ("hi", "Hi", 0.5f),
                     choice ("mode", "Mode", { "1", "2", "3" }, 0) };
        d.make = pitch ([] (const float* v, PitchFrame& f, PitchState& st)
        {
            const int m = juce::roundToInt (v[3]);
            f.dry = std::sqrt (1.0f - v[0]) * 1.1f;
            const float wet = std::sqrt (v[0]);
            float swell = 1.0f;
            if (m == 2) swell = juce::jlimit (0.0f, 1.0f, st.sinceOnset / 0.35f);
            f.voices[0] = { m == 2 ? 0.25f : 0.5f, wet * v[1] * 1.2f * swell, -0.3f, 30.0f, false };
            f.voices[1] = { m == 1 ? 3.0f : (m == 2 ? 4.0f : 2.0f), wet * v[2] * 0.9f * swell, 0.3f, 30.0f, false };
            if (m == 0) f.voices[2] = { 1.0f * semis (0.08f), wet * 0.35f, 0.6f, 30.0f, false }; // a little chorus-like doubling
            f.toneHz = 9000.0f;
        });
        d.face = []
        {
            auto s = bossCompact (hex (0xff2a2a30), whiteC, "MULTI OVERTONE MT-2",
                                  { { "balance", "BALANCE" }, { "lo", "LO" }, { "hi", "HI" }, { "mode", "MODE" } });
            s.knobs[3].style = KnobStyle::skirt;
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss OC-5: octave, vintage (analogue divider) or poly ----------------------------------
    {
        PedalDef d;
        d.typeId = "p_oc5"; d.name = "Octave 5"; d.category = "Modulation"; d.colour = hex (0xff4b4f58);
        d.info = basedOn ("Boss OC-5 Octave", "Direct, -1 Oct, -2 Oct and +1 Oct. Vintage mode tracks single notes like the "
                                              "old analogue octavers; Poly plays chords, Range keeps the octaves to the low strings.");
        d.params = { knob ("direct", "Direct", 0.7f), knob ("down1", "-1 Oct", 0.6f), knob ("down2", "-2 Oct", 0.0f),
                     knob ("up", "+1 Oct", 0.0f), knob ("range", "Range", 1.0f), choice ("mode", "Mode", { "Vintage", "Poly" }, 1) };
        d.make = pitch ([] (const float* v, PitchFrame& f, PitchState&)
        {
            f.dry = v[0] * 1.2f;
            if (juce::roundToInt (v[5]) == 0)
            {
                f.divider = true;
                f.divDown1 = v[1] * 1.6f; f.divDown2 = v[2] * 1.6f; f.divUp = v[3] * 1.2f;
                f.toneHz = 3500.0f;
            }
            else
            {
                f.lowOnlyHz = expMap (v[4], 260.0f, 20000.0f);
                f.voices[0] = { 0.5f, v[1] * 1.3f, 0.0f, 10.0f, true };
                f.voices[1] = { 0.25f, v[2] * 1.3f, 0.0f, 10.0f, true };
                f.voices[2] = { 2.0f, v[3] * 1.0f, 0.0f, 10.0f, false };
                f.toneHz = 12000.0f;
            }
        });
        d.face = []
        {
            auto s = compactWithSwitch (hex (0xff4b4f58), whiteC, "OCTAVE OV-5",
                                        { { "direct", "DIRECT" }, { "down1", "-1 OCT" }, { "down2", "-2 OCT" }, { "up", "+1 OCT" } });
            s.knob ("range", "RANGE", 72, s.knobs[0].y + 30, 6.5f, KnobStyle::mini);
            s.toggle ({}, 108, 86, choicePositions ("mode", { "VINT", "POLY" }));
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss PS-6: harmonist -------------------------------------------------------------------
    {
        PedalDef d;
        d.typeId = "p_ps6"; d.name = "Harmonist 6"; d.category = "Modulation"; d.colour = hex (0xffa8b3c0);
        d.info = basedOn ("Boss PS-6 Harmonist", "Harmony (an in-key harmony a third, fifth, octave... away - play single notes), "
                                                 "Pitch Shift (+/-1 octave), Detune (a thick doubled voice) and S-Bend (the pitch bends to "
                                                 "Shift after each new note, Key sets the bend time). Balance mixes dry and effect.");
        const juce::StringArray keys { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        d.params = { knob ("balance", "Balance", 0.5f), choice ("key", "Key", keys, 9), knob ("shift", "Shift", 0.65f),
                     choice ("mode", "Mode", { "Harmony", "Pitch", "Detune", "S-Bend" }, 0) };
        d.make = pitch ([] (const float* v, PitchFrame& f, PitchState& st)
        {
            const int mode = juce::roundToInt (v[3]);
            const float bal = v[0], sh = v[2];
            f.dry = std::sqrt (1.0f - bal) * 1.2f;
            const float wet = std::sqrt (bal) * 1.2f;
            switch (mode)
            {
                case 0:
                {
                    static constexpr int steps[] = { -7, -5, -4, -3, -2, -1, 1, 2, 3, 4, 5, 6, 7 };
                    const int idx = juce::jlimit (0, 12, juce::roundToInt (sh * 12.0f));
                    f.wantPitch = true;
                    const float st2 = st.pitchHz > 0.0f ? diatonicSemis (st.pitchHz, juce::roundToInt (v[1]), steps[idx])
                                                        : (float) (steps[idx] * 12 / 7);
                    f.voices[0] = { semis (st2), wet, 0.0f, 25.0f, false };
                    break;
                }
                case 1: f.voices[0] = { semis ((float) juce::roundToInt ((sh - 0.5f) * 24.0f)), wet, 0.0f, 40.0f, false }; break;
                case 2:
                {
                    const float c = sh * 0.5f; // up to 50 cents
                    f.voices[0] = { semis (c), wet * 0.8f, -0.7f, 20.0f, false };
                    f.voices[1] = { semis (-c), wet * 0.8f, 0.7f, 20.0f, false };
                    break;
                }
                case 3:
                {
                    const float target = (float) juce::roundToInt ((sh - 0.5f) * 24.0f);
                    const float bendSec = lerp (0.05f, 2.0f, (float) juce::roundToInt (v[1]) / 11.0f);
                    const float t = juce::jlimit (0.0f, 1.0f, st.sinceOnset / bendSec);
                    f.dry = 0.0f;
                    f.voices[0] = { semis (target * t), 1.1f, 0.0f, 5.0f, false };
                    break;
                }
                default: break;
            }
        });
        d.face = []
        {
            auto s = bossCompact (hex (0xffa8b3c0), inkC, "HARMONIST HR-6",
                                  { { "balance", "BALANCE" }, { "key", "KEY" }, { "shift", "SHIFT" }, { "mode", "MODE" } });
            s.knobs[1].style = KnobStyle::skirt;
            s.knobs[3].style = KnobStyle::skirt;
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss XS-1: poly shifter ----------------------------------------------------------------
    const juce::StringArray intervals { "-2 Oct", "-1 Oct", "-5th", "-4th", "-2nd", "+2nd", "+3rd", "+4th", "+5th", "+1 Oct", "+2 Oct" };
    static constexpr float intervalSemis[] = { -24, -12, -7, -5, -2, 2, 4, 5, 7, 12, 24 };
    {
        PedalDef d;
        d.typeId = "p_xs1"; d.name = "Poly Shifter 1"; d.category = "Modulation"; d.colour = hex (0xffc8642a);
        d.info = basedOn ("Boss XS-1 Poly Shifter", "polyphonic pitch shifter for chords: Balance, Shift interval, Rise time and "
                                                    "three modes - Fixed, Bend (glides up to Shift after every new note) and Dive (falls back).");
        d.params = { knob ("balance", "Balance", 1.0f), choice ("shift", "Shift", intervals, 9), knob ("rise", "Rise", 0.3f),
                     choice ("mode", "Mode", { "Fixed", "Bend", "Dive" }, 0) };
        d.make = pitch ([] (const float* v, PitchFrame& f, PitchState& st)
        {
            const float target = intervalSemis[juce::jlimit (0, 10, juce::roundToInt (v[1]))];
            const int mode = juce::roundToInt (v[3]);
            const float rise = lerp (0.03f, 2.5f, v[2]);
            const float t = juce::jlimit (0.0f, 1.0f, st.sinceOnset / rise);
            const float stv = mode == 0 ? target : mode == 1 ? target * t : target * (1.0f - t);
            f.dry = std::sqrt (1.0f - v[0]) * 1.2f;
            f.voices[0] = { semis (stv), std::sqrt (v[0]) * 1.15f, 0.0f, mode == 0 ? juce::jmax (8.0f, rise * 300.0f) : 5.0f, false };
        });
        d.face = []
        {
            auto s = bossCompact (hex (0xffc8642a), inkC, "POLY SHIFTER PX-1",
                                  { { "balance", "BALANCE" }, { "shift", "SHIFT" }, { "rise", "RISE" }, { "mode", "MODE" } });
            s.knobs[1].style = KnobStyle::skirt;
            s.knobs[3].style = KnobStyle::skirt;
            return s;
        };
        out.push_back (d);
    }

    // ---- Boss XS-100: poly shifter, two voices + direct -----------------------------------------
    {
        PedalDef d;
        d.typeId = "p_xs100"; d.name = "Poly Shifter 100"; d.category = "Modulation"; d.colour = hex (0xff35383e);
        d.info = basedOn ("Boss XS-100 Poly Shifter", "the bigger poly shifter: two shifted voices with their own interval and "
                                                      "level, Direct level, Rise and the Fixed / Bend / Dive modes.");
        d.params = { choice ("shift1", "Voice 1", intervals, 9), knob ("level1", "V1 Level", 0.7f),
                     choice ("shift2", "Voice 2", intervals, 1), knob ("level2", "V2 Level", 0.0f),
                     knob ("direct", "Direct", 0.7f), knob ("rise", "Rise", 0.3f), choice ("mode", "Mode", { "Fixed", "Bend", "Dive" }, 0) };
        d.make = pitch ([] (const float* v, PitchFrame& f, PitchState& st)
        {
            const int mode = juce::roundToInt (v[6]);
            const float rise = lerp (0.03f, 2.5f, v[5]);
            const float t = juce::jlimit (0.0f, 1.0f, st.sinceOnset / rise);
            const float k = mode == 0 ? 1.0f : mode == 1 ? t : 1.0f - t;
            const float a = intervalSemis[juce::jlimit (0, 10, juce::roundToInt (v[0]))];
            const float b = intervalSemis[juce::jlimit (0, 10, juce::roundToInt (v[2]))];
            const float glide = mode == 0 ? juce::jmax (8.0f, rise * 300.0f) : 5.0f;
            f.dry = v[4] * 1.2f;
            f.voices[0] = { semis (a * k), v[1] * 1.1f, -0.35f, glide, false };
            f.voices[1] = { semis (b * k), v[3] * 1.1f, 0.35f, glide, false };
        });
        d.face = []
        {
            auto s = box (230, 214, hex (0xff35383e), whiteC, 9);
            s.finish = Finish::metal;
            s.screens.push_back ({ { 66, 14, 98, 24 }, {}, "shift1", hex (0xffffb05a) });
            s.knob ("shift1", "VOICE 1", 34, 30, 11, KnobStyle::skirt);
            s.knob ("shift2", "VOICE 2", 196, 30, 11, KnobStyle::skirt);
            s.knob ("level1", "V1 LEVEL", 36, 92, 10);
            s.knob ("level2", "V2 LEVEL", 80, 92, 10);
            s.knob ("direct", "DIRECT", 124, 92, 10);
            s.knob ("rise", "RISE", 166, 92, 10);
            s.knob ("mode", "MODE", 206, 92, 10, KnobStyle::skirt);
            s.title ("POLY SHIFTER PX-100", 115, 140, 10, 170).colour = whiteC;
            s.led (64, 160);
            s.stomp (64, 188, 11, "ON / OFF");
            auto& m = s.stomp (166, 188, 11, "MEMORY"); m.bypass = false;
            return s;
        };
        out.push_back (d);
    }
}

} // namespace vfx::pedals
