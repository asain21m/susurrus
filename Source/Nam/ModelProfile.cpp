#include "ModelProfile.h"

#include <juce_cryptography/juce_cryptography.h>
#include <juce_dsp/juce_dsp.h>

#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NAM/model_config.h"
#include "NAM/container.h"
#include "NAM/convnet.h"
#include "NAM/linear.h"
#include "NAM/lstm.h"
#include "NAM/sequential.h"
#include "NAM/wavenet/model.h"

#include <algorithm>
#include <cmath>

namespace vfx
{

// ===========================================================================
// NAM architectures
// ===========================================================================
namespace namutil
{
// The NAM core registers each architecture from a static object in its own .cpp. JUCE links the
// plugin code as a static library, so the linker drops any .cpp nothing refers to (container.cpp:
// "No config parser registered for architecture: SlimmableContainer"). Referencing every parser
// here keeps them all in, and registers any that are still missing.
void ensureArchitectures()
{
    static const bool done = []
    {
        auto& reg = nam::ConfigParserRegistry::instance();
        const std::pair<const char*, nam::ConfigParserFunction> parsers[] = {
            { "WaveNet",            nam::wavenet::create_config },
            { "LSTM",               nam::lstm::create_config },
            { "ConvNet",            nam::convnet::create_config },
            { "Linear",             nam::linear::create_config },
            { "Sequential",         nam::sequential::create_config },
            { "SlimmableContainer", nam::container::create_config },
        };
        for (auto& [name, fn] : parsers)
            if (! reg.has (name))
                reg.registerParser (name, fn);
        return true;
    }();
    juce::ignoreUnused (done);
}
} // namespace namutil

// ===========================================================================
// Thresholds (calibrated on real TONE3000 captures with tools/NamProfile)
// ===========================================================================
namespace
{
// Calibrated on 70 TONE3000 captures (amps, amp+cab, pedals, outboard) and synthetic reverb / delay IRs.
// measured RMS of the test signal + this = the NAM trainer's "loudness" scale (median difference 2.3 dB)
constexpr float kLoudnessOffsetDb = 2.0f;
// cab: transfer 6-9 kHz vs 1.2-3 kHz. Most amp+cab captures: -30..-15 dB, bare amps: -2..+11 dB, drive
// pedals (treble cut) down to -16 dB. But mic'd cabs can be bright too (an SM57 on-axis: -7.6 dB), so
// the gear type (file / TONE3000) decides whenever there is one; the measurement only overrules it
// when it is far off (a "cab" capture brighter than any cab, a "no cab" one darker than a bare amp).
constexpr float kCabSplitDb = -10.0f; // no label: below = cab, above = no cab (amp+cab mostly < -14, bare amps > -2)
constexpr float kCabSureYesDb = -22.0f; // overrules a "no cab" label
constexpr float kCabSureNoDb = 3.0f;    // overrules a "cab" label
// effects: burst energy after 30 ms vs the first 30 ms. Amps / pedals / amp+cab: -15 dB and lower,
// reverb / delay / slapback: -8..+4 dB. (A WaveNet only "hears" ~85 ms, so tail length alone can't tell.)
constexpr float kFxYesLateDb = -10.0f;
constexpr float kFxNoLateDb = -14.0f;

constexpr int kBlock = 512;

float toDb (double power) { return (float) (10.0 * std::log10 (std::max (power, 1.0e-20))); }

// Runs `in` through the model in blocks, writes `out` (same size).
void run (nam::DSP& model, const std::vector<float>& in, std::vector<float>& out)
{
    out.assign (in.size(), 0.0f);
    std::vector<float> a ((size_t) kBlock), b ((size_t) kBlock);
    for (size_t pos = 0; pos < in.size(); pos += kBlock)
    {
        const int n = (int) std::min<size_t> (kBlock, in.size() - pos);
        std::copy (in.begin() + (std::ptrdiff_t) pos, in.begin() + (std::ptrdiff_t) pos + n, a.begin());
        float* ip = a.data();
        float* op = b.data();
        model.process (&ip, &op, n);
        std::copy (b.begin(), b.begin() + n, out.begin() + (std::ptrdiff_t) pos);
    }
}

// Plucked strings (Karplus-Strong): single notes across the neck and a few chords, peak -6 dBFS.
// Close to a guitar DI, so the level the model reacts to is a realistic one. Deterministic.
std::vector<float> makePlucks (double sr)
{
    juce::Random rng (0x5157);
    const float notes[][3] = { { 82.4f, 0, 0 }, { 110.0f, 0, 0 }, { 146.8f, 0, 0 }, { 196.0f, 0, 0 },
                               { 246.9f, 0, 0 }, { 329.6f, 0, 0 }, { 440.0f, 0, 0 }, { 659.3f, 0, 0 },
                               { 82.4f, 123.5f, 164.8f }, { 110.0f, 164.8f, 220.0f },
                               { 146.8f, 220.0f, 293.7f }, { 196.0f, 246.9f, 392.0f } };
    const int noteLen = (int) (sr * 0.35);
    std::vector<float> sig ((size_t) noteLen * std::size (notes), 0.0f);
    for (size_t k = 0; k < std::size (notes); ++k)
        for (float f : notes[k])
        {
            if (f <= 0.0f) continue;
            const int n = std::max (2, (int) std::lround (sr / f));
            std::vector<float> ring ((size_t) n);
            float prev = 0.0f;
            for (auto& s : ring) { const float w = rng.nextFloat() * 2.0f - 1.0f; s = 0.5f * (w + prev); prev = w; } // pick: slightly dulled
            size_t idx = 0;
            for (int i = 0; i < noteLen; ++i)
            {
                const size_t nxt = (idx + 1) % (size_t) n;
                const float y = ring[idx];
                ring[idx] = 0.4985f * (ring[idx] + ring[nxt]);
                idx = nxt;
                sig[k * (size_t) noteLen + (size_t) i] += y;
            }
        }
    float peak = 1.0e-9f;
    for (float s : sig) peak = std::max (peak, std::abs (s));
    for (auto& s : sig) s *= 0.5f / peak;
    return sig;
}

std::vector<float> makePink (double sr, double seconds, float rms)
{
    juce::Random rng (0x1A2B);
    std::vector<float> sig ((size_t) (sr * seconds));
    float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0; // Paul Kellet's pink filter
    double sum = 0.0;
    for (auto& s : sig)
    {
        const float w = rng.nextFloat() * 2.0f - 1.0f;
        b0 = 0.99886f * b0 + w * 0.0555179f; b1 = 0.99332f * b1 + w * 0.0750759f;
        b2 = 0.96900f * b2 + w * 0.1538520f; b3 = 0.86650f * b3 + w * 0.3104856f;
        b4 = 0.55000f * b4 + w * 0.5329522f; b5 = -0.7616f * b5 - w * 0.0168980f;
        s = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f;
        b6 = w * 0.115926f;
        sum += (double) s * s;
    }
    const float g = rms / (float) std::sqrt (sum / (double) sig.size() + 1.0e-20);
    for (auto& s : sig) s *= g;
    return sig;
}

// Welch power spectrum (Hann, 50 % overlap), bins 0..N/2.
std::vector<double> powerSpectrum (const float* x, size_t len, int order)
{
    const int n = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) n), buf ((size_t) n * 2);
    for (int i = 0; i < n; ++i)
        win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n);
    std::vector<double> acc ((size_t) n / 2 + 1, 0.0);
    int frames = 0;
    for (size_t pos = 0; pos + (size_t) n <= len; pos += (size_t) n / 2)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < n; ++i)
            buf[(size_t) i] = x[pos + (size_t) i] * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        for (size_t k = 0; k < acc.size(); ++k)
            acc[k] += (double) buf[k] * buf[k];
        ++frames;
    }
    for (auto& v : acc) v /= std::max (1, frames);
    return acc;
}

double bandMean (const std::vector<double>& ps, double sr, int order, double lo, double hi)
{
    const double binHz = sr / (double) (1 << order);
    const size_t a = (size_t) std::max (1.0, std::floor (lo / binHz));
    const size_t b = std::min (ps.size() - 1, (size_t) std::ceil (hi / binHz));
    double s = 0.0;
    for (size_t k = a; k <= b; ++k) s += ps[k];
    return s / (double) std::max<size_t> (1, b - a + 1);
}

struct BurstResult { float tailMs; int echoes; float lateDb; };

// Response to a short noise burst at the start of `y` (the output), relative to the silent output.
BurstResult measureBurst (const float* y, size_t len, double sr, float dc, double floorPow)
{
    const size_t frame = (size_t) std::max (1.0, sr * 0.004); // 4 ms frames
    std::vector<double> env;
    for (size_t pos = 0; pos + frame <= len; pos += frame)
    {
        double s = 0.0;
        for (size_t i = 0; i < frame; ++i) { const double v = (double) y[pos + i] - dc; s += v * v; }
        env.push_back (s / (double) frame);
    }
    if (env.empty()) return { 0.0f, 0, -100.0f };

    const size_t peakIdx = (size_t) (std::max_element (env.begin(), env.begin() + (std::ptrdiff_t) std::min<size_t> (env.size(), 8)) - env.begin());
    const double peak = env[peakIdx];
    const double thr = std::max (peak * std::pow (10.0, -4.5), floorPow * 4.0); // -45 dB or 6 dB over the noise
    if (peak <= thr) return { 0.0f, 0, -100.0f };

    size_t last = peakIdx;
    for (size_t i = peakIdx; i < env.size(); ++i)
        if (env[i] > thr) last = i;

    // echoes: the envelope rises again by > 10 dB after having decayed
    int echoes = 0;
    double runMin = peak;
    for (size_t i = peakIdx + 5; i < env.size(); ++i) // from 20 ms after the peak
    {
        runMin = std::min (runMin, env[i]);
        if (env[i] > thr && env[i] > runMin * 10.0)
        {
            ++echoes;
            runMin = env[i];
        }
    }
    // late energy: after 30 ms vs the first 30 ms (noise floor removed). A cab or amp has almost all
    // of it early; reverb / delay keep a lot of it late.
    const size_t split = peakIdx + (size_t) std::ceil (0.030 * sr / (double) frame);
    double early = 0.0, late = 0.0;
    for (size_t i = 0; i < env.size(); ++i)
    {
        const double v = std::max (0.0, env[i] - floorPow);
        (i < split ? early : late) += v;
    }
    return { (float) ((double) (last - peakIdx) * (double) frame * 1000.0 / sr), echoes,
             (float) (10.0 * std::log10 (std::max (late, 1.0e-30) / std::max (early, 1.0e-30))) };
}

const char* triName (Tri t) { return t == Tri::yes ? "yes" : t == Tri::no ? "no" : "auto"; }
Tri triFrom (const juce::var& v)
{
    const auto s = v.toString();
    return s == "yes" ? Tri::yes : s == "no" ? Tri::no : Tri::unknown;
}
} // namespace

// ===========================================================================
// Analysis
// ===========================================================================
ModelAnalysis analyseModel (nam::DSP& model, double sr)
{
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    ModelAnalysis a;
    if (sr < 8000.0)
        return a;

    model.ResetAndPrewarm (sr, kBlock);

    // 1. silence: the model's own noise / DC
    std::vector<float> in ((size_t) (sr * 0.3), 0.0f), out;
    run (model, in, out);
    const size_t half = out.size() / 2;
    double dc = 0.0, pw = 0.0;
    for (size_t i = half; i < out.size(); ++i) dc += out[i];
    dc /= (double) (out.size() - half);
    for (size_t i = half; i < out.size(); ++i) pw += ((double) out[i] - dc) * ((double) out[i] - dc);
    pw /= (double) (out.size() - half);
    a.noiseDb = toDb (pw);

    // 2. bursts: tail length and repeats (median of three)
    {
        const size_t gap = (size_t) (sr * 0.5), burst = (size_t) std::max (8.0, sr * 0.001);
        juce::Random rng (0x0B57);
        in.assign (gap * 3, 0.0f);
        for (int k = 0; k < 3; ++k)
            for (size_t i = 0; i < burst; ++i)
            {
                const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (burst - 1));
                in[(size_t) k * gap + i] = (rng.nextFloat() * 2.0f - 1.0f) * 0.25f * w;
            }
        run (model, in, out);
        std::vector<BurstResult> r;
        for (int k = 0; k < 3; ++k)
            r.push_back (measureBurst (out.data() + (size_t) k * gap, gap, sr, (float) dc, pw));
        std::sort (r.begin(), r.end(), [] (auto& x, auto& y) { return x.tailMs < y.tailMs; });
        a.tailMs = r[1].tailMs;
        std::vector<float> l { r[0].lateDb, r[1].lateDb, r[2].lateDb };
        std::sort (l.begin(), l.end());
        a.lateDb = l[1];
        std::vector<int> e { r[0].echoes, r[1].echoes, r[2].echoes };
        std::sort (e.begin(), e.end());
        a.echoes = e[1];
    }

    // 3. plucked strings: loudness (RMS, DC removed)
    {
        in = makePlucks (sr);
        run (model, in, out);
        double s = 0.0, mean = 0.0;
        for (float v : out) mean += v;
        mean /= (double) out.size();
        for (float v : out) s += ((double) v - mean) * ((double) v - mean);
        a.loudnessDb = toDb (s / (double) out.size()) + kLoudnessOffsetDb;
    }

    // 4. pink noise: high-frequency roll-off of the transfer (cab = steep drop above ~5 kHz)
    if (sr >= 20000.0)
    {
        in = makePink (sr, 2.0, 0.1f);
        run (model, in, out);
        const int order = 12;
        const size_t skip = (size_t) (sr * 0.2);
        const auto pin = powerSpectrum (in.data() + skip, in.size() - skip, order);
        const auto pout = powerSpectrum (out.data() + skip, out.size() - skip, order);
        const double hiTop = std::min (9000.0, sr * 0.45);
        const auto mid = bandMean (pout, sr, order, 1200.0, 3000.0) / std::max (1.0e-20, bandMean (pin, sr, order, 1200.0, 3000.0));
        const auto high = bandMean (pout, sr, order, 6000.0, hiTop) / std::max (1.0e-20, bandMean (pin, sr, order, 6000.0, hiTop));
        a.hfRolloffDb = toDb (high) - toDb (mid);
    }

    model.ResetAndPrewarm (sr, kBlock);
    a.valid = std::isfinite (a.loudnessDb) && std::isfinite (a.hfRolloffDb) && a.loudnessDb > -150.0f;
    a.analysisMs = (float) (juce::Time::getMillisecondCounterHiRes() - t0);
    return a;
}

// ===========================================================================
// Metadata
// ===========================================================================
ModelMetadata readMetadata (const nam::dspData& conf, const juce::File& file)
{
    ModelMetadata m;
    m.sampleRate = conf.expected_sample_rate;
    const auto& md = conf.metadata;
    if (md.is_object())
    {
        auto num = [&md] (const char* k) -> std::optional<double>
        {
            auto it = md.find (k);
            if (it != md.end() && it->is_number()) return it->get<double>();
            return std::nullopt;
        };
        auto str = [&md] (const char* k) -> juce::String
        {
            auto it = md.find (k);
            if (it != md.end() && it->is_string()) return juce::String::fromUTF8 (it->get<std::string>().c_str());
            return {};
        };
        m.loudness = num ("loudness");
        m.inputLevelDbu = num ("input_level_dbu");
        m.outputLevelDbu = num ("output_level_dbu");
        m.gearType = str ("gear_type").toLowerCase();
        m.toneType = str ("tone_type").toLowerCase();
        m.name = str ("name");
        m.gearMake = str ("gear_make");
        m.gearModel = str ("gear_model");
        if (m.t3kGear.isEmpty()) m.t3kGear = str ("t3k_gear").toLowerCase();
    }

    // TONE3000 download: tone.json next to the file
    const auto tj = file.getParentDirectory().getChildFile ("tone.json");
    if (tj.existsAsFile())
    {
        const auto tone = juce::JSON::parse (tj)["tone"];
        if (const auto g = tone["gear"].toString(); g.isNotEmpty())
            m.t3kGear = g.toLowerCase();
        if (auto* tags = tone["tags"].getArray())
            for (auto& t : *tags)
                m.t3kTags.add ((t.isObject() ? t["name"] : t).toString().toLowerCase());
    }
    return m;
}

// ===========================================================================
// Profile
// ===========================================================================
std::optional<float> ModelProfile::loudnessDb() const
{
    if (analysis.valid) return analysis.loudnessDb;
    if (meta.loudness) return (float) *meta.loudness;
    return std::nullopt;
}

std::optional<float> ModelProfile::normalisationDb (float targetDb) const
{
    const auto l = loudnessDb();
    if (! l) return std::nullopt;
    return juce::jlimit (-36.0f, 36.0f, targetDb - *l) + overrides.trimDb.value_or (0.0f);
}

void ModelProfile::decide()
{
    // ---- cab: measurement when it is clear, else what the file / TONE3000 says
    Tri metaCab = Tri::unknown;
    juce::String metaWhy;
    if (meta.t3kGear == "amp-cab" || meta.t3kGear == "full-rig") { metaCab = Tri::yes; metaWhy = "TONE3000: " + meta.t3kGear; }
    else if (meta.gearType.contains ("cab"))                     { metaCab = Tri::yes; metaWhy = "file: " + meta.gearType; }
    else if (meta.t3kGear.isNotEmpty())                          { metaCab = Tri::no;  metaWhy = "TONE3000: " + meta.t3kGear; }
    else if (meta.gearType.isNotEmpty())                         { metaCab = Tri::no;  metaWhy = "file: " + meta.gearType; }

    const bool measured = analysis.valid && analysis.hfRolloffDb != 0.0f;
    const float hf = analysis.hfRolloffDb;
    const auto measWhy = juce::String (hf, 0) + " dB above 6 kHz";

    if (metaCab != Tri::unknown)
    {
        autoCab = metaCab;
        cabReason = metaWhy;
        if (measured && metaCab == Tri::yes && hf >= kCabSureNoDb)
        {
            autoCab = Tri::no;
            cabReason = "measured " + measWhy + " - too bright for a cab (" + metaWhy + ")";
        }
        else if (measured && metaCab == Tri::no && hf <= kCabSureYesDb)
        {
            autoCab = Tri::yes;
            cabReason = "measured " + measWhy + " - sounds like a cab (" + metaWhy + ")";
        }
    }
    else if (measured)
    {
        autoCab = hf < kCabSplitDb ? Tri::yes : Tri::no;
        cabReason = "measured " + measWhy;
    }
    else
    {
        autoCab = Tri::unknown;
        cabReason = "no gear type, not measured";
    }

    // ---- effects: long tail or repeats, or TONE3000 tags
    const bool tagFx = meta.t3kTags.contains ("reverb") || meta.t3kTags.contains ("delay") || meta.t3kTags.contains ("echo");
    autoEffects = Tri::unknown;
    if (analysis.valid)
    {
        if (analysis.lateDb >= kFxYesLateDb || analysis.echoes >= 3) autoEffects = Tri::yes;
        else if (analysis.lateDb <= kFxNoLateDb) autoEffects = Tri::no;
        fxReason = "late energy " + juce::String (analysis.lateDb, 0) + " dB, tail " + juce::String (juce::roundToInt (analysis.tailMs)) + " ms"
                 + (analysis.echoes > 0 ? ", " + juce::String (analysis.echoes) + " repeats" : juce::String());
    }
    if (tagFx && autoEffects != Tri::yes)
    {
        autoEffects = Tri::yes;
        fxReason << (fxReason.isEmpty() ? "" : ", ") << "tagged on TONE3000";
    }
}

juce::String ModelProfile::summary() const
{
    if (! isValid()) return {};
    juce::StringArray parts;
    if (hasCab()) parts.add (overrides.cab != Tri::unknown ? "cab in capture (set)" : "cab in capture");
    if (hasEffects()) parts.add (overrides.effects != Tri::unknown ? "has FX (set)" : "has FX: " + fxReason);
    if (const auto l = loudnessDb())
        parts.add ("level " + juce::String (*l, 1) + " dB" + (overrides.trimDb ? ", trim " + juce::String (*overrides.trimDb, 1) : juce::String()));
    return parts.joinIntoString (" - ");
}

juce::String ModelProfile::friendlySummary() const
{
    if (! isValid()) return {};
    juce::StringArray parts;
    parts.add (hasCab() ? "amp + cab in one capture" : "amp only - add a cab after it");
    if (hasEffects()) parts.add ("has its own reverb / delay");
    if (const auto l = loudnessDb())
        parts.add ("loudness " + juce::String (*l, 1) + " dB");
    return parts.joinIntoString ("  -  ");
}

// ===========================================================================
// Store
// ===========================================================================
ModelProfileStore& ModelProfileStore::instance()
{
    static ModelProfileStore s;
    return s;
}

ModelProfileStore::ModelProfileStore()
{
    const auto app = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("VibeFX");
    cacheFile = app.getChildFile ("Cache").getChildFile ("ModelProfiles.json");
    overridesFile = app.getChildFile ("ModelOverrides.json");
}

void ModelProfileStore::setFolders (const juce::File& c, const juce::File& o)
{
    const juce::ScopedLock sl (lock);
    cacheFile = c;
    overridesFile = o;
    loaded = false;
}

void ModelProfileStore::loadLocked()
{
    if (loaded) return;
    loaded = true;
    auto read = [] (const juce::File& f)
    {
        auto v = f.existsAsFile() ? juce::JSON::parse (f) : juce::var();
        auto* o = v.getDynamicObject();
        return o != nullptr ? juce::DynamicObject::Ptr (o) : juce::DynamicObject::Ptr (new juce::DynamicObject());
    };
    cache = read (cacheFile);
    overrides = read (overridesFile);
}

void ModelProfileStore::saveCacheLocked() const
{
    cacheFile.getParentDirectory().createDirectory();
    cacheFile.replaceWithText (juce::JSON::toString (juce::var (cache.get())));
}

void ModelProfileStore::saveOverridesLocked() const
{
    overridesFile.getParentDirectory().createDirectory();
    overridesFile.replaceWithText (juce::JSON::toString (juce::var (overrides.get())));
}

juce::String ModelProfileStore::hashFile (const juce::File& f)
{
    juce::FileInputStream in (f);
    if (! in.openedOk()) return {};
    return juce::SHA256 (in).toHexString();
}

ModelProfile ModelProfileStore::resolve (const juce::File& file, nam::DSP& model, const nam::dspData& conf)
{
    ModelProfile p;
    p.meta = readMetadata (conf, file);

    const auto memoKey = file.getFullPathName() + "|" + juce::String (file.getSize()) + "|"
                       + juce::String (file.getLastModificationTime().toMilliseconds());
    {
        const juce::ScopedLock sl (lock);
        loadLocked();
        if (auto it = hashMemo.find (memoKey); it != hashMemo.end()) p.hash = it->second;
    }
    if (p.hash.isEmpty())
    {
        p.hash = hashFile (file);
        const juce::ScopedLock sl (lock);
        hashMemo[memoKey] = p.hash;
    }
    if (p.hash.isEmpty())
        return p;

    {
        const juce::ScopedLock sl (lock);
        const auto c = cache->getProperty (p.hash);
        if ((int) c["v"] == analyserVersion)
        {
            p.analysis.valid = true;
            p.analysis.loudnessDb = (float) c["loudness"];
            p.analysis.hfRolloffDb = (float) c["hfRolloff"];
            p.analysis.tailMs = (float) c["tailMs"];
            p.analysis.echoes = (int) c["echoes"];
            p.analysis.lateDb = (float) c["lateDb"];
            p.analysis.noiseDb = (float) c["noiseDb"];
            p.analysis.analysisMs = 0.0f; // from the cache
        }
    }

    if (! p.analysis.valid)
    {
        const double sr = p.meta.sampleRate > 0.0 ? p.meta.sampleRate : 48000.0;
        try { p.analysis = analyseModel (model, sr); }
        catch (const std::exception&) { p.analysis = {}; }
        if (p.analysis.valid)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("v", analyserVersion);
            o->setProperty ("file", file.getFileName());
            o->setProperty ("loudness", p.analysis.loudnessDb);
            o->setProperty ("hfRolloff", p.analysis.hfRolloffDb);
            o->setProperty ("tailMs", p.analysis.tailMs);
            o->setProperty ("echoes", p.analysis.echoes);
            o->setProperty ("lateDb", p.analysis.lateDb);
            o->setProperty ("noiseDb", p.analysis.noiseDb);
            o->setProperty ("analysedAt", juce::Time::currentTimeMillis());
            const juce::ScopedLock sl (lock);
            cache->setProperty (p.hash, juce::var (o));
            saveCacheLocked();
        }
    }

    p.overrides = getOverrides (p.hash);
    p.decide();
    return p;
}

ModelOverrides ModelProfileStore::getOverrides (const juce::String& hash) const
{
    const juce::ScopedLock sl (lock);
    const_cast<ModelProfileStore*> (this)->loadLocked();
    ModelOverrides ov;
    const auto v = overrides->getProperty (hash);
    if (! v.isObject()) return ov;
    if (v.hasProperty ("trimDb")) ov.trimDb = (float) v["trimDb"];
    ov.cab = triFrom (v["cab"]);
    ov.effects = triFrom (v["effects"]);
    ov.updatedMs = (juce::int64) v["updatedMs"];
    return ov;
}

void ModelProfileStore::setOverrides (const juce::String& hash, ModelOverrides ov, const juce::String& fileName)
{
    if (hash.isEmpty()) return;
    const juce::ScopedLock sl (lock);
    loadLocked();
    ov.updatedMs = juce::Time::currentTimeMillis();
    auto* o = new juce::DynamicObject();
    const auto old = overrides->getProperty (hash);
    o->setProperty ("file", fileName.isNotEmpty() ? juce::var (fileName) : old["file"]);
    if (ov.trimDb) o->setProperty ("trimDb", *ov.trimDb);
    o->setProperty ("cab", triName (ov.cab));
    o->setProperty ("effects", triName (ov.effects));
    o->setProperty ("updatedMs", ov.updatedMs);
    // an emptied entry stays (with its stamp) so a sync can tell "reset" from "never set"
    overrides->setProperty (hash, juce::var (o));
    saveOverridesLocked();
}

void ModelProfileStore::forgetAnalysis (const juce::String& hash)
{
    const juce::ScopedLock sl (lock);
    loadLocked();
    cache->removeProperty (hash);
    saveCacheLocked();
}

juce::var ModelProfileStore::exportOverrides (juce::int64 sinceMs) const
{
    const juce::ScopedLock sl (lock);
    const_cast<ModelProfileStore*> (this)->loadLocked();
    auto* out = new juce::DynamicObject();
    for (auto& prop : overrides->getProperties())
        if ((juce::int64) prop.value["updatedMs"] > sinceMs)
            out->setProperty (prop.name, prop.value);
    return juce::var (out);
}

int ModelProfileStore::mergeOverrides (const juce::var& remote)
{
    auto* r = remote.getDynamicObject();
    if (r == nullptr) return 0;
    const juce::ScopedLock sl (lock);
    loadLocked();
    int changed = 0;
    for (auto& prop : r->getProperties())
    {
        if (! prop.value.isObject()) continue;
        const auto mine = overrides->getProperty (prop.name);
        if ((juce::int64) prop.value["updatedMs"] > (juce::int64) mine["updatedMs"])
        {
            overrides->setProperty (prop.name, prop.value);
            ++changed;
        }
    }
    if (changed > 0) saveOverridesLocked();
    return changed;
}

} // namespace vfx
