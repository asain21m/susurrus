// VibeFXHostCheck: loads VibeFX.vst3 the way a DAW does (VST3 hosting, binary state, ProcessContext
// tempo) and checks that
//   1. a NAM model given in the state really processes audio (harmonics / level change vs no model),
//   2. the state saved back still holds the model,
//   3. a synced Delay follows the host tempo, live, and falls back to 120 BPM without host tempo.
//
// Usage: VibeFXHostCheck <path to VibeFX.vst3> <model.nam>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include "../../Source/Dsp/PitchDetector.h"

#include <cmath>
#if JUCE_WINDOWS
 #include <windows.h>
 #include <shellapi.h>
 #pragma comment (lib, "shell32.lib")
#endif
#include <iostream>

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 512;

struct TestPlayHead : juce::AudioPlayHead
{
    double bpm = 120.0;
    bool sendTempo = true;
    double ppq = 0.0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        if (sendTempo)
            p.setBpm (bpm);
        p.setIsPlaying (true);
        p.setPpqPosition (ppq);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return p;
    }
};

void pump (int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
}

// A hosted VST3's state is the plugin's own blob (what a DAW stores) wrapped by JUCE's host side in
// <VST3PluginState><IComponent>base64</IComponent></VST3PluginState>.
void setState (juce::AudioPluginInstance& p, const juce::XmlElement& xml)
{
    juce::MemoryBlock pluginBlob;
    juce::AudioProcessor::copyXmlToBinary (xml, pluginBlob);
    juce::XmlElement wrapper ("VST3PluginState");
    wrapper.createNewChildElement ("IComponent")->addTextElement (pluginBlob.toBase64Encoding());
    juce::MemoryBlock mb;
    juce::AudioProcessor::copyXmlToBinary (wrapper, mb);
    p.setStateInformation (mb.getData(), (int) mb.getSize());
}

std::unique_ptr<juce::XmlElement> getState (juce::AudioPluginInstance& p)
{
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    auto wrapper = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
    if (wrapper == nullptr || wrapper->getChildByName ("IComponent") == nullptr)
        return {};
    juce::MemoryBlock blob;
    blob.fromBase64Encoding (wrapper->getChildByName ("IComponent")->getAllSubText());
    return juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
}

juce::XmlElement* addBlock (juce::XmlElement& chain, const juce::String& type,
                            std::initializer_list<std::pair<const char*, float>> params, const juce::String& file = {})
{
    auto* b = chain.createNewChildElement ("Block");
    b->setAttribute ("type", type);
    b->setAttribute ("bypassed", 0);
    if (file.isNotEmpty())
        b->setAttribute ("file", file);
    for (auto& [id, v] : params)
    {
        auto* pe = b->createNewChildElement ("Param");
        pe->setAttribute ("id", id);
        pe->setAttribute ("value", v);
    }
    return b;
}

std::unique_ptr<juce::XmlElement> makeState()
{
    auto root = std::make_unique<juce::XmlElement> ("VibeFX");
    root->setAttribute ("version", 1);
    root->createNewChildElement ("Chain");
    return root;
}

// Runs `seconds` of audio; gen(sampleIndex) gives the input, output L is collected.
std::vector<float> run (juce::AudioPluginInstance& p, TestPlayHead& ph, double seconds, const std::function<float (int)>& gen)
{
    const int total = (int) (seconds * sr);
    std::vector<float> out;
    out.reserve ((size_t) total);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        buf.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i)
            buf.setSample (0, i, gen (pos + i)), buf.setSample (1, i, gen (pos + i));
        p.processBlock (buf, midi);
        for (int i = 0; i < n; ++i)
            out.push_back (buf.getSample (0, i));
        ph.ppq += n / sr * ph.bpm / 60.0;
    }
    return out;
}

double goertzelDb (const std::vector<float>& x, size_t start, double freq)
{
    const double w = 2.0 * juce::MathConstants<double>::pi * freq / sr, c = 2.0 * std::cos (w);
    double s1 = 0, s2 = 0;
    const size_t n = x.size() - start;
    for (size_t i = start; i < x.size(); ++i)
    {
        const double s0 = x[i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double mag = std::sqrt (juce::jmax (0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) * 2.0 / (double) n;
    return juce::Decibels::gainToDecibels (mag, -200.0);
}

struct Tone { double fundDb, harmDb, rmsDb; bool finite; };

Tone analyse (const std::vector<float>& y)
{
    const size_t start = y.size() / 2;
    double sum = 0;
    bool finite = true;
    for (size_t i = start; i < y.size(); ++i)
    {
        finite = finite && std::isfinite (y[i]);
        sum += (double) y[i] * y[i];
    }
    double harm = 0;
    for (int h = 2; h <= 6; ++h)
        harm += std::pow (10.0, goertzelDb (y, start, 220.0 * h) / 10.0);
    return { goertzelDb (y, start, 220.0), 10.0 * std::log10 (harm + 1e-30),
             10.0 * std::log10 (sum / (double) (y.size() - start) + 1e-30), finite };
}

int fails = 0;
void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << std::endl;
    if (! ok) ++fails;
}

// echo position (ms) of an impulse through a synced delay
double echoMs (juce::AudioPluginInstance& p, TestPlayHead& ph)
{
    run (p, ph, 1.5, [] (int) { return 0.0f; }); // let the delay time settle, flush old echoes
    const auto y = run (p, ph, 2.0, [] (int i) { return i == 0 ? 0.5f : 0.0f; });
    size_t best = 0;
    float bestV = 0.0f;
    for (size_t i = (size_t) (0.05 * sr); i < y.size(); ++i)
        if (std::abs (y[i]) > bestV) { bestV = std::abs (y[i]); best = i; }
    return best * 1000.0 / sr;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    if (argc < 3)
    {
        std::cout << "usage: VibeFXHostCheck <VibeFX.vst3> <model.nam>\n";
        return 2;
    }
   #if JUCE_WINDOWS
    // argv is in the ANSI code page: take the UTF-16 arguments (Cyrillic "Документы" etc.)
    juce::ignoreUnused (argv);
    int wargc = 0;
    auto** wargv = CommandLineToArgvW (GetCommandLineW(), &wargc);
    if (wargv == nullptr || wargc < 3) return 2;
    const juce::String pluginPath (wargv[1]);
    const juce::File model { juce::String (wargv[2]) };
    LocalFree (wargv);
   #else
    const juce::String pluginPath = juce::CharPointer_UTF8 (argv[1]);
    const juce::File model { juce::String (juce::CharPointer_UTF8 (argv[2])) };
   #endif
    if (! model.existsAsFile()) { std::cout << "model file not found" << std::endl; return 2; }

    juce::VST3PluginFormat fmt;
    juce::OwnedArray<juce::PluginDescription> descs;
    fmt.findAllTypesForFile (descs, pluginPath);
    if (descs.isEmpty()) { std::cout << "no plugin found in " << pluginPath << "\n"; return 2; }

    juce::String err;
    auto plugin = fmt.createInstanceFromDescription (*descs[0], sr, block, err);
    if (plugin == nullptr) { std::cout << "could not create plugin: " << err << "\n"; return 2; }
    std::cout << "Loaded " << descs[0]->name << " " << descs[0]->version << "\n";

    TestPlayHead ph;
    plugin->setPlayHead (&ph);
    plugin->setPlayConfigDetails (2, 2, sr, block);
    plugin->prepareToPlay (sr, block);
    plugin->setNonRealtime (true); // DAW render: no ScopedTryLock skips

    const auto sine = [] (int i) { return 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / sr); };

    // ---- 1. NAM model from the state --------------------------------------------------------
    std::cout << "\n[1] NAM model: " << model.getFileName() << "\n";
    {
        auto st = makeState();
        addBlock (*st->getChildByName ("Chain"), "nam_amp", { { "normalize", 0.0f } });
        setState (*plugin, *st);
        pump (300);
    }
    const auto dry = analyse (run (*plugin, ph, 1.0, sine));

    {
        auto st = makeState();
        addBlock (*st->getChildByName ("Chain"), "nam_amp", { { "normalize", 0.0f } }, model.getFullPathName());
        setState (*plugin, *st);
    }
    // the plugin loads the model on a background thread
    Tone wet {};
    for (int tries = 0; tries < 40; ++tries)
    {
        pump (250);
        wet = analyse (run (*plugin, ph, 0.5, sine));
        if (wet.harmDb - wet.fundDb > dry.harmDb - dry.fundDb + 10.0 || std::abs (wet.rmsDb - dry.rmsDb) > 3.0)
            break;
    }
    wet = analyse (run (*plugin, ph, 1.0, sine));
    std::cout << juce::String::formatted ("  no model : level %.1f dB, harmonics %.1f dB below the fundamental\n", dry.rmsDb, dry.fundDb - dry.harmDb);
    std::cout << juce::String::formatted ("  with model: level %.1f dB, harmonics %.1f dB below the fundamental\n", wet.rmsDb, wet.fundDb - wet.harmDb);
    check (wet.finite, "output is finite (no NaN / inf)");
    check ((wet.harmDb - wet.fundDb) > (dry.harmDb - dry.fundDb) + 10.0 || std::abs (wet.rmsDb - dry.rmsDb) > 3.0,
           "the model changes the sound (more harmonics / different level)");

    const auto saved = getState (*plugin);
    const auto* chainXml = saved != nullptr ? saved->getChildByName ("Chain") : nullptr;
    const auto* amp = chainXml != nullptr ? chainXml->getChildByName ("Block") : nullptr;
    check (amp != nullptr && juce::File (amp->getStringAttribute ("file")) == model, "state saved by the host keeps the model file");
    if (amp != nullptr)
        std::cout << "  libraryPath = " << amp->getStringAttribute ("libraryPath") << "\n";

    // reload the saved state into a fresh instance: like reopening the DAW project
    {
        auto plugin2 = fmt.createInstanceFromDescription (*descs[0], sr, block, err);
        TestPlayHead ph2;
        plugin2->setPlayHead (&ph2);
        plugin2->setPlayConfigDetails (2, 2, sr, block);
        plugin2->prepareToPlay (sr, block);
        plugin2->setNonRealtime (true);
        if (saved != nullptr) setState (*plugin2, *saved);
        Tone t {};
        for (int tries = 0; tries < 40; ++tries)
        {
            pump (250);
            t = analyse (run (*plugin2, ph2, 0.5, sine));
            if (std::abs (t.harmDb - wet.harmDb) < 3.0 && std::abs (t.rmsDb - wet.rmsDb) < 1.5)
                break;
        }
        check (std::abs (t.harmDb - wet.harmDb) < 3.0 && std::abs (t.rmsDb - wet.rmsDb) < 1.5,
               "reopened project sounds the same (model restored)");
        plugin2->releaseResources();
    }

    // ---- 2. tempo -----------------------------------------------------------------------------
    std::cout << "\n[2] Tempo sync: Delay, Sync on, 1/4\n";
    {
        auto st = makeState();
        addBlock (*st->getChildByName ("Chain"), "delay",
                  { { "sync", 1.0f }, { "note", 4.0f }, { "mix", 1.0f }, { "feedback", 0.0f }, { "mod", 0.0f },
                    { "analog", 0.0f }, { "tone", 16000.0f }, { "lowcut", 20.0f }, { "pingpong", 0.0f } });
        setState (*plugin, *st);
        pump (300);
    }
    for (double bpm : { 90.0, 150.0, 128.0 })
    {
        ph.bpm = bpm;
        const double ms = echoMs (*plugin, ph), expect = 60000.0 / bpm;
        check (std::abs (ms - expect) < 3.0, juce::String::formatted ("host %.0f BPM -> echo at %.1f ms (expected %.1f)", bpm, ms, expect));
    }
    ph.sendTempo = false;
    {
        const double ms = echoMs (*plugin, ph);
        check (std::abs (ms - 500.0) < 3.0, juce::String::formatted ("no host tempo -> fallback 120 BPM, echo at %.1f ms (expected 500)", ms));
    }

    // ---- 3. pitch block -----------------------------------------------------------------------
    std::cout << std::endl << "[3] Pitch block (sine 220 Hz in)" << std::endl;
    for (int semis : { -2, -5, 12 })
    {
        auto st = makeState();
        addBlock (*st->getChildByName ("Chain"), "pitch", { { "semis", (float) semis }, { "mix", 1.0f } });
        setState (*plugin, *st);
        pump (200);
        const auto y = run (*plugin, ph, 1.5, sine);
        const double target = 220.0 * std::pow (2.0, semis / 12.0);
        const size_t start = y.size() / 2;
        const double atTarget = goertzelDb (y, start, target), atInput = goertzelDb (y, start, 220.0);
        check (atTarget > atInput + 15.0, juce::String::formatted ("%+d st -> %.1f Hz is %.1f dB above the input 220 Hz", semis, target, atTarget - atInput));
    }

    // ---- 5. DAW automation of the blocks' knobs --------------------------------------------
    std::cout << std::endl << "[5] Automation (host parameters of the blocks)" << std::endl;
    {
        auto st = makeState();
        auto* ch = st->getChildByName ("Chain");
        addBlock (*ch, "gate", {});
        addBlock (*ch, "delay", { { "mix", 0.3f } });
        setState (*plugin, *st);
        pump (400); // the plugin names its banks on the message thread

        auto& params = plugin->getParameters();
        check (params.size() >= 16 * 13, "host sees " + juce::String (params.size()) + " parameters (16 banks x On + 12 knobs)");
        juce::AudioProcessorParameter* delayOn = nullptr;
        juce::AudioProcessorParameter* delayKnob = nullptr;
        juce::String delayKnobName;
        bool emptyNamed = false;
        for (auto* prm : params)
        {
            const auto name = prm->getName (128);
            if (name.startsWith ("02 ") && name.endsWith (": On")) delayOn = prm;
            if (name.startsWith ("02 ") && name.containsIgnoreCase ("mix") && delayKnob == nullptr) { delayKnob = prm; delayKnobName = name; }
            emptyNamed = emptyNamed || name.startsWith ("16 (empty slot)");
        }
        int shown = 0;
        for (auto* prm : params)
            if (prm->getName (128).startsWith ("0") && ! prm->getName (128).contains ("(empty") && shown++ < 6)
                std::cout << "    " << prm->getName (128) << " = " << prm->getCurrentValueAsText() << std::endl;
        check (delayOn != nullptr && delayKnob != nullptr, "the delay's knobs carry its name (" + delayKnobName + ")");
        check (emptyNamed, "unused banks are named \"(empty slot)\"");

        if (delayKnob != nullptr && delayOn != nullptr)
        {
            const float target = 0.75f;
            const auto expectText = delayKnob->getText (target, 32);
            delayKnob->setValue (target); // what DAW automation does
            delayOn->setValue (0.0f);     // switch the block off from the DAW
            run (*plugin, ph, 0.1, [] (int) { return 0.0f; });
            pump (200);
            const auto after = getState (*plugin);
            const auto* chainX = after != nullptr ? after->getChildByName ("Chain") : nullptr;
            const juce::XmlElement* delayX = nullptr;
            if (chainX != nullptr)
                for (auto* b : chainX->getChildIterator())
                    if (b->getStringAttribute ("type") == "delay") delayX = b;
            float mix = -1.0f;
            if (delayX != nullptr)
                for (auto* pe : delayX->getChildIterator())
                    if (pe->getStringAttribute ("id") == "mix") mix = (float) pe->getDoubleAttribute ("value");
            check (delayX != nullptr && std::abs (juce::String (mix, 2).getFloatValue() - expectText.getFloatValue()) < 0.02f,
                   "automation moved the delay's mix knob (" + juce::String (mix, 2) + ", host says " + expectText + ")");
            check (delayX != nullptr && delayX->getBoolAttribute ("bypassed"), "automation switched the delay off");
            check (delayX != nullptr && delayX->getIntAttribute ("bank", -1) == 1, "the delay keeps its bank in the saved state");
        }
    }

    plugin->releaseResources();
    plugin = nullptr;

    // ---- 4. tuner pitch detection (same code as the plugin's tuner, at its 12 kHz rate) --------
    std::cout << std::endl << "[4] Tuner detection" << std::endl;
    {
        vfx::ui::PitchDetector det;
        const double rate = 12000.0;
        juce::Random rnd (1);
        for (double f : { 30.87, 41.20, 82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 440.0 * std::pow (2.0, 7.0 / 1200.0) })
        {
            std::vector<float> x (2048);
            for (int i = 0; i < 2048; ++i)
            {
                const double t = i / rate, w = 2.0 * juce::MathConstants<double>::pi * f * t;
                // plucked-string-like: strong harmonics, a little noise
                x[(size_t) i] = (float) (0.3 * std::sin (w) + 0.25 * std::sin (2 * w) + 0.15 * std::sin (3 * w) + 0.1 * std::sin (4 * w)
                                         + 0.01 * (rnd.nextFloat() - 0.5f));
            }
            const float got = det.detect (x.data(), 2048, rate);
            const double cents = got > 0 ? 1200.0 * std::log2 (got / f) : 9999.0;
            check (std::abs (cents) < 2.0, juce::String::formatted ("%.2f Hz -> %.2f Hz (%.2f cents)", f, got, cents));
        }
        std::vector<float> quiet (2048, 0.0f);
        check (det.detect (quiet.data(), 2048, rate) == 0.0f, "silence -> no reading");
    }
    std::cout << "\n" << (fails == 0 ? "ALL CHECKS PASSED" : juce::String (fails) + " CHECK(S) FAILED") << std::endl;
    return fails == 0 ? 0 : 1;
}
