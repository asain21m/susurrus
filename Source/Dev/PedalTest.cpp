// Developer aid: VIBEFX_PEDAL_TEST=<report file> renders every pedal offline (plucked noise bursts,
// then silence) and writes peak / RMS / tail level / NaN checks. Runs once, from the editor.
#include "../Pedals/PedalBlock.h"
#include "../Chain.h"
#include <juce_audio_basics/juce_audio_basics.h>

void runPedalTestIfRequested()
{
    const auto path = juce::SystemStats::getEnvironmentVariable ("VIBEFX_PEDAL_TEST", {});
    static bool done = false;
    if (path.isEmpty() || done)
        return;
    done = true;

    juce::String report;
    const double sr = 48000.0;
    const int bs = 512, total = (int) (sr * 6.0);
    // VIBEFX_PEDAL_TEST_ONLY=Drive (category) or p_ts808 (type) renders just those
    const auto only = juce::SystemStats::getEnvironmentVariable ("VIBEFX_PEDAL_TEST_ONLY", {});
    for (auto& def : vfx::pedals::getPedals())
    {
        if (only.isNotEmpty() && def.category != only && def.typeId != only)
            continue;
        auto b = vfx::createBlock (def.typeId);
        b->prepareBlock ({ sr, (juce::uint32) bs, 2 });
        juce::AudioBuffer<float> buf (2, bs);
        juce::Random rnd (1);
        float peak = 0, inRms = 0, outRms = 0, tail = 0, early = 0;
        bool bad = false;
        float env = 0;
        for (int pos = 0; pos < total; pos += bs)
        {
            for (int i = 0; i < bs; ++i)
            {
                const int t = pos + i;
                if (t % (int) sr == 0 && t < sr * 3) env = 0.5f;
                env *= 0.99985f;
                const float x = t < sr * 3.2 ? env * (rnd.nextFloat() * 2 - 1) : 0.0f;
                buf.setSample (0, i, x); buf.setSample (1, i, x);
                inRms += x * x;
            }
            b->processBlock (buf, bs);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < bs; ++i)
                {
                    const float y = buf.getSample (c, i);
                    if (! std::isfinite (y)) bad = true;
                    peak = std::max (peak, std::abs (y));
                    outRms += y * y * 0.5f;
                    if (pos + i > total - (int) (sr * 0.5)) tail += y * y * 0.5f;
                    if (pos + i > (int) (sr * 3.4) && pos + i < (int) (sr * 3.9)) early += y * y * 0.5f;
                }
        }
        const auto db = [] (float v) { return juce::String (juce::Decibels::gainToDecibels (v, -150.0f), 1); };
        report << def.typeId.paddedRight (' ', 16) << " peak " << db (peak) << " dB  in/out rms " << db (std::sqrt (inRms / total))
               << " / " << db (std::sqrt (outRms / total)) << " dB  tail 3.4s " << db (std::sqrt (early / (sr * 0.5f))) << "  6s " << db (std::sqrt (tail / (sr * 0.5f)))
               << (bad ? "  NAN!" : "") << "\n";

        // Drives: guitar-like tone (110 Hz, decaying harmonics, peaks ~0.3) at gain 0 / default / max,
        // and aliasing at max gain: a 2.5 kHz sine, energy away from its harmonics
        if (def.category == "Drive" || def.category == "Distortion" || def.category == "Fuzz")
        {
            juce::String gainId;
            for (auto& pd : def.params)
                if (pd.id == "drive" || pd.id == "gain" || pd.id == "dist" || pd.id == "distortion" || pd.id == "fuzz" || pd.id == "sustain")
                { gainId = pd.id; break; }
            auto renderTone = [&] (float gainVal, bool sine, double& rmsIn, double& rmsOut, std::vector<float>* keep)
            {
                auto tb = vfx::createBlock (def.typeId);
                tb->prepareBlock ({ sr, (juce::uint32) bs, 2 });
                if (gainVal >= 0.0f && gainId.isNotEmpty()) if (auto* p = tb->findParam (gainId)) p->set (gainVal);
                const int len = (int) (sr * 1.5);
                rmsIn = rmsOut = 0;
                for (int pos = 0; pos < len; pos += bs)
                {
                    for (int i = 0; i < bs; ++i)
                    {
                        const double t = (pos + i) / sr;
                        float x = 0;
                        if (sine) x = 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 2500.0 * t);
                        else
                        {
                            const double te = std::fmod (t, 0.75);
                            for (int h = 1; h <= 10; ++h) x += (float) (0.3 / h * std::exp (-te * (2.0 + h)) * std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * h * t));
                        }
                        buf.setSample (0, i, x); buf.setSample (1, i, x);
                        rmsIn += x * x;
                    }
                    tb->processBlock (buf, bs);
                    for (int i = 0; i < bs; ++i)
                    {
                        const float y = buf.getSample (0, i);
                        rmsOut += y * y;
                        if (keep && pos + i >= (int) (sr * 0.5)) keep->push_back (y);
                    }
                }
            };
            report << "   drive:";
            for (float gv : { 0.0f, -1.0f, 1.0f })
            {
                double ri, ro;
                renderTone (gv, false, ri, ro, nullptr);
                report << (gv < 0 ? " default=" : gv == 0 ? " g0=" : " gmax=") << juce::String (10.0 * std::log10 (ro / juce::jmax (1e-12, ri)), 1);
            }
            std::vector<float> y;
            double ri, ro;
            renderTone (1.0f, true, ri, ro, &y);
            // alias ratio: DFT power on a 25 Hz grid, harmonics of 2500 Hz (+-30 Hz) vs the rest, 100 Hz .. 20 kHz
            double harm = 0, rest = 0;
            const int L2 = juce::jmin ((int) y.size(), 32768);
            for (double f = 100; f < 20000; f += 25)
            {
                double re = 0, im = 0;
                for (int i = 0; i < L2; i += 1)
                {
                    const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / L2);
                    re += y[(size_t) i] * w * std::cos (2.0 * juce::MathConstants<double>::pi * f * i / sr);
                    im += y[(size_t) i] * w * std::sin (2.0 * juce::MathConstants<double>::pi * f * i / sr);
                }
                const double pw = re * re + im * im;
                const double k = f / 2500.0;
                if (std::abs (k - std::round (k)) * 2500.0 <= 30.0) harm += pw; else rest += pw;
            }
            report << "  alias " << juce::String (10.0 * std::log10 (rest / juce::jmax (1e-20, harm)), 1) << " dB" << juce::newLine;
        }

        // Mode sweep: every value of the first multi-way selector, short render each (level / NaN per mode)
        for (auto& pd : def.params)
        {
            if (pd.choices.size() < 3) continue;
            report << "   " << pd.id << ":";
            for (int ci = 0; ci < pd.choices.size(); ++ci)
            {
                auto mb = vfx::createBlock (def.typeId);
                mb->prepareBlock ({ sr, (juce::uint32) bs, 2 });
                if (auto* p = mb->findParam (pd.id)) p->set ((float) ci);
                juce::Random r2 (2);
                float e2 = 0, rmsO = 0, rmsI = 0, pk = 0; bool nan = false;
                const int len = (int) (sr * 1.5);
                for (int pos = 0; pos < len; pos += bs)
                {
                    for (int i = 0; i < bs; ++i)
                    {
                        // guitar-like notes (A2 / E3 / A3, decaying harmonics, 0.5 s each): mode levels as heard,
                        // white noise would make every filtering mode look quieter than it sounds
                        const int t = pos + i;
                        juce::ignoreUnused (e2, r2);
                        const double f0 = (t / (int) (sr * 0.5)) % 3 == 0 ? 110.0 : (t / (int) (sr * 0.5)) % 3 == 1 ? 164.8 : 220.0;
                        const double te = std::fmod (t / sr, 0.5), tt = t / sr;
                        float x = 0;
                        for (int h = 1; h <= 12; ++h)
                            x += (float) (0.3 / h * std::exp (-te * (2.0 + h)) * std::sin (2.0 * juce::MathConstants<double>::pi * f0 * h * tt));
                        buf.setSample (0, i, x); buf.setSample (1, i, x);
                        rmsI += x * x;
                    }
                    mb->processBlock (buf, bs);
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < bs; ++i)
                        {
                            const float y = buf.getSample (c, i);
                            if (! std::isfinite (y)) nan = true;
                            pk = std::max (pk, std::abs (y));
                            rmsO += y * y * 0.5f;
                        }
                }
                const float gain = juce::Decibels::gainToDecibels (std::sqrt (rmsO / juce::jmax (1e-12f, rmsI)), -150.0f);
                report << " " << pd.choices[ci].removeCharacters (" ") << "=" << juce::String (gain, 1)
                       << (pk > 1.5f ? "!PK" : "") << (nan ? "!NAN" : "");
            }
            report << juce::newLine;
            break;
        }

        // Sync check: 1/4 at 120 BPM, impulse in, time of the strongest repeat in the first 2 s
        if (def.category == "Delay")
        {
            auto sb = vfx::createBlock (def.typeId);
            sb->prepareBlock ({ sr, (juce::uint32) bs, 2 });
            if (auto* p = sb->findParam ("sync")) p->set (1.0f);
            if (auto* p = sb->findParam ("note")) p->set (4.0f);
            vfx::Transport tr; tr.bpm = 120.0;
            sb->setTransport (tr);
            float best = 0; int bestAt = 0;
            for (int pos = 0; pos < (int) (sr * 2.0); pos += bs)
            {
                buf.clear();
                if (pos == 0) { buf.setSample (0, 0, 0.8f); buf.setSample (1, 0, 0.8f); }
                sb->processBlock (buf, bs);
                for (int i = 0; i < bs; ++i)
                    if (pos + i > (int) (sr * 0.03))
                        if (const float y = std::abs (buf.getSample (0, i)) + std::abs (buf.getSample (1, i)); y > best)
                        {
                            best = y; bestAt = pos + i;
                        }
            }
            report << "   sync 1/4 @120: strongest repeat at " << juce::roundToInt (bestAt * 1000.0 / sr) << " ms\n";
        }
    }
    juce::File (path).replaceWithText (report);
}
