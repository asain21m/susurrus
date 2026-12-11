#include "NamBlock.h"

#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"

namespace vfx
{

namespace
{
const char* kindType (NamBlock::Kind k)
{
    switch (k)
    {
        case NamBlock::Amp: return "nam_amp";
        case NamBlock::Pedal: return "nam_pedal";
        case NamBlock::Mod: return "nam_mod";
        case NamBlock::Delay: return "nam_delay";
        case NamBlock::Eq: return "nam_eq";
        case NamBlock::Dyn: return "nam_dyn";
        case NamBlock::Dist: return "nam_dist";
    }
    return "nam_pedal";
}
const char* kindName (NamBlock::Kind k)
{
    switch (k)
    {
        case NamBlock::Amp: return "Amp (NAM)";
        case NamBlock::Pedal: return "Pedal (NAM)";
        case NamBlock::Mod: return "Mod Pedal (NAM)";
        case NamBlock::Delay: return "Delay Pedal (NAM)";
        case NamBlock::Eq: return "EQ (NAM)";
        case NamBlock::Dyn: return "Comp (NAM)";
        case NamBlock::Dist: return "Dist Pedal (NAM)";
    }
    return "Pedal (NAM)";
}
juce::Colour kindColour (NamBlock::Kind k)
{
    switch (k)
    {
        case NamBlock::Amp: return juce::Colour (0xffd9822b);
        case NamBlock::Pedal: return juce::Colour (0xff4fa36b);
        case NamBlock::Mod: return juce::Colour (0xff3f8fc0);
        case NamBlock::Delay: return juce::Colour (0xff369494);
        case NamBlock::Eq: return juce::Colour (0xff5a7fc4);
        case NamBlock::Dyn: return juce::Colour (0xff3a72ad);
        case NamBlock::Dist: return juce::Colour (0xffb5532f);
    }
    return juce::Colour (0xff4fa36b);
}
} // namespace

NamBlock::NamBlock (Kind kind)
    : Block (kindType (kind), kindName (kind), kindColour (kind))
{
    // ids are stable (presets), order = knob order in the inspector
    addParam ("input", kind == Amp ? "Gain" : "Drive", -24.0f, 24.0f, 0.0f, " dB");
    addParam ("bass", "Bass", -12.0f, 12.0f, 0.0f, " dB");
    addParam ("mid", "Mid", -12.0f, 12.0f, 0.0f, " dB");
    addParam ("treble", "Treble", -12.0f, 12.0f, 0.0f, " dB");
    addParam ("presence", "Presence", -12.0f, 12.0f, 0.0f, " dB").hidden = kind != Amp;
    addParam ("output", kind == Amp ? "Master" : "Level", -24.0f, 24.0f, 0.0f, " dB");
    // -96 = off. Hidden: the rig has one global gate now; older presets' values move there on load
    addParam ("gate", "Gate", -96.0f, -20.0f, -96.0f, " dB").hidden = true;
    // shown like the real thing: amp panel 0..10, pedal knobs in % (the dB stays internal)
    for (auto& prm : params)
        if (prm->id != "gate")
            prm->display = kind == Amp ? BlockParam::Display::dial10 : BlockParam::Display::percent;
    addToggle ("normalize", "Normalize", true);
}

NamBlock::~NamBlock() = default;

void NamBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    monoIn.assign ((size_t) spec.maximumBlockSize, 0.0f);
    monoOut.assign ((size_t) spec.maximumBlockSize, 0.0f);

    inGain.reset (spec.sampleRate, 0.03);
    outGain.reset (spec.sampleRate, 0.03);
    inGain.setCurrentAndTargetValue (dsp::dbToGain (p (pInput)));
    outGain.setCurrentAndTargetValue (dsp::dbToGain (p (pOutput)));

    bassC = Coeffs::makeLowShelf (spec.sampleRate, 120.0f, 0.707f, 1.0f);
    midC = Coeffs::makePeakFilter (spec.sampleRate, 650.0f, 0.8f, 1.0f);
    trebleC = Coeffs::makeHighShelf (spec.sampleRate, 3200.0f, 0.707f, 1.0f);
    presenceC = Coeffs::makePeakFilter (spec.sampleRate, 4500.0f, 0.7f, 1.0f);
    presenceF.coefficients = presenceC;
    bassF.coefficients = bassC;
    midF.coefficients = midC;
    trebleF.coefficients = trebleC;
    lastBass = lastMid = lastTreble = lastPresence = 1000.0f;
    updateToneStack();
    reset();

    const juce::SpinLock::ScopedLockType sl (modelLock);
    if (model != nullptr)
        model->ResetAndPrewarm (spec.sampleRate, (int) spec.maximumBlockSize);
}

void NamBlock::reset()
{
    gateEnv = 0.0f;
    gateGain = 1.0f;
    gateOpen = true;
    bassF.reset();
    midF.reset();
    trebleF.reset();
    presenceF.reset();
}

void NamBlock::updateToneStack()
{
    using AC = juce::dsp::IIR::ArrayCoefficients<float>;
    const float b = p (pBass), m = p (pMid), t = p (pTreble);
    if (b != lastBass) { *bassC = AC::makeLowShelf (sampleRate, 120.0f, 0.707f, dsp::dbToGain (b)); lastBass = b; }
    if (m != lastMid) { *midC = AC::makePeakFilter (sampleRate, 650.0f, 0.8f, dsp::dbToGain (m)); lastMid = m; }
    if (t != lastTreble) { *trebleC = AC::makeHighShelf (sampleRate, 3200.0f, 0.707f, dsp::dbToGain (t)); lastTreble = t; }
    const float pr = p (pPresence);
    if (pr != lastPresence) { *presenceC = AC::makePeakFilter (sampleRate, juce::jmin (4500.0f, (float) sampleRate * 0.4f), 0.7f, dsp::dbToGain (pr)); lastPresence = pr; }
}

void NamBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    sumToMono (buffer, numSamples, monoIn.data());

    inGain.setTargetValue (dsp::dbToGain (p (pInput)));
    for (int i = 0; i < numSamples; ++i)
        monoIn[(size_t) i] *= inGain.getNextValue();

    // Built-in input gate (before the model, where the noise gets amplified).
    const float gateDb = p (pGate);
    if (gateDb > -95.5f || gateGain < 1.0f)
    {
        const float openThr = gateDb > -95.5f ? dsp::dbToGain (gateDb) : 0.0f;
        const float closeThr = openThr * 0.5f; // 6 dB hysteresis
        const float envCoef = dsp::timeCoef (5.0f, sampleRate);
        const float attCoef = dsp::timeCoef (1.0f, sampleRate);
        const float relCoef = dsp::timeCoef (80.0f, sampleRate);
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = std::abs (monoIn[(size_t) i]);
            gateEnv = x > gateEnv ? x : gateEnv * envCoef + x * (1.0f - envCoef);
            if (gateEnv > openThr) gateOpen = true;
            else if (gateEnv < closeThr) gateOpen = false;
            const float target = gateOpen ? 1.0f : 0.0f;
            const float c = target > gateGain ? attCoef : relCoef;
            gateGain = target + (gateGain - target) * c;
            monoIn[(size_t) i] *= gateGain;
        }
    }

    bool processed = false;
    float normGain = 1.0f;
    {
        const juce::SpinLock::ScopedTryLockType tl (modelLock);
        if (tl.isLocked() && model != nullptr)
        {
            float* in = monoIn.data();
            float* out = monoOut.data();
            model->process (&in, &out, numSamples);
            processed = true;

            // Every model is measured on load (see ModelProfile): bring it to -18 dB, plus the user's trim.
            if (p (pNormalize) > 0.5f && hasNorm.load (std::memory_order_relaxed))
                normGain = dsp::dbToGain (normDb.load (std::memory_order_relaxed));
        }
    }

    if (! processed)
    {
        // No model loaded (or loading right now): pass the signal through.
        std::copy (monoIn.begin(), monoIn.begin() + numSamples, monoOut.begin());
    }

    updateToneStack();
    outGain.setTargetValue (dsp::dbToGain (p (pOutput)) * normGain);

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        float s = monoOut[(size_t) i];
        s = trebleF.processSample (midF.processSample (bassF.processSample (s)));
        if (lastPresence != 0.0f)
            s = presenceF.processSample (s);
        s *= outGain.getNextValue();
        l[i] = r[i] = s;
    }
}

bool NamBlock::loadFile (const juce::File& file, juce::String& error)
{
    std::unique_ptr<nam::DSP> newModel;
    nam::dspData conf;
    try
    {
        namutil::ensureArchitectures();
        newModel = nam::get_dsp (std::filesystem::path (file.getFullPathName().toWideCharPointer()), conf);
    }
    catch (const std::exception& e)
    {
        error = e.what();
        return false;
    }

    if (newModel == nullptr)
    {
        error = "Could not load model";
        return false;
    }

    // Slimmable models (several sizes in one file): use the full-size, best-sounding one.
    if (auto* slim = dynamic_cast<nam::SlimmableModel*> (newModel.get()))
        slim->SetSlimmableSize (1.0);

    // Level / cab / effects: from the cache (by file hash), else measured now with test signals.
    // The model is not playing yet, so the analysis can drive it freely.
    auto prof = ModelProfileStore::instance().resolve (file, *newModel, conf);
    conf.weights.clear();

    newModel->ResetAndPrewarm (sampleRate, maxBlockSize);
    const double modelSr = newModel->GetExpectedSampleRate();
    const auto norm = prof.normalisationDb (normaliseTargetDb);

    {
        const juce::SpinLock::ScopedLockType sl (modelLock);
        std::swap (model, newModel);
        modelSampleRate = modelSr;
        normDb.store (norm.value_or (0.0f));
        hasNorm.store (norm.has_value());
    }
    newModel.reset(); // old model freed outside the lock, off the audio thread

    const juce::ScopedLock il (infoLock);
    profile = std::move (prof);
    loadedFile = file;
    modelInfo = modelSr > 0 ? juce::String (modelSr / 1000.0, 1) + " kHz model" : juce::String();
    return true;
}

void NamBlock::clearFile()
{
    std::unique_ptr<nam::DSP> old;
    {
        const juce::SpinLock::ScopedLockType sl (modelLock);
        std::swap (model, old);
        hasNorm.store (false);
        modelSampleRate = -1.0;
    }
    const juce::ScopedLock il (infoLock);
    profile = {};
    loadedFile = juce::File();
    modelInfo = {};
}

juce::File NamBlock::getLoadedFile() const
{
    const juce::ScopedLock il (infoLock);
    return loadedFile;
}

juce::String NamBlock::getStatusText() const
{
    const juce::ScopedLock il (infoLock);
    if (loadedFile == juce::File())
        return "No model - drop a .nam file";
    // the file name is already in the model list above: say what the capture is instead
    if (const auto sum = profile.friendlySummary(); sum.isNotEmpty())
        return sum;
    return typeId == "nam_amp" ? juce::String ("NAM amp capture") : juce::String ("NAM pedal capture");
}

juce::String NamBlock::getDetailsText() const
{
    const juce::ScopedLock il (infoLock);
    if (loadedFile == juce::File())
        return {};
    juce::String s = loadedFile.getFullPathName();
    if (const auto sum = profile.summary(); sum.isNotEmpty())
        s << "\n" << sum;
    return s;
}

juce::String NamBlock::getWarningText() const
{
    double msr, sr;
    {
        const juce::ScopedLock il (infoLock);
        if (loadedFile == juce::File())
            return {};
        sr = sampleRate;
    }
    {
        const juce::SpinLock::ScopedLockType sl (modelLock);
        msr = modelSampleRate;
    }
    if (msr > 0 && std::abs (msr - sr) > 1.0)
        return "This capture was made at " + juce::String (msr / 1000.0, 1) + " kHz, your session runs at "
             + juce::String (sr / 1000.0, 1) + " kHz.\nIt works, but the tone can differ slightly from the original. "
             + "Set the session (or the standalone audio settings) to " + juce::String (msr / 1000.0, 1) + " kHz for an exact match.";
    return {};
}

ModelProfile NamBlock::getProfile() const
{
    const juce::ScopedLock il (infoLock);
    return profile;
}

void NamBlock::setOverrides (const ModelOverrides& ov)
{
    juce::String hash, name;
    std::optional<float> norm;
    {
        const juce::ScopedLock il (infoLock);
        if (! profile.isValid())
            return;
        profile.overrides = ov;
        hash = profile.hash;
        name = loadedFile.getFileName();
        norm = profile.normalisationDb (normaliseTargetDb);
    }
    ModelProfileStore::instance().setOverrides (hash, ov, name);
    normDb.store (norm.value_or (0.0f));
    hasNorm.store (norm.has_value());
}

} // namespace vfx
