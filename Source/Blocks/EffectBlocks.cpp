#include "EffectBlocks.h"

namespace vfx
{

using namespace vfx::dsp;

static void prepareStereoFilter (std::array<IIRFilter, 2>& f, IIRCoeffs::Ptr c)
{
    for (auto& x : f)
    {
        x.coefficients = c;
        x.reset();
    }
}

// ===========================================================================
// Cab (impulse response)
// ===========================================================================
CabBlock::CabBlock() : Block ("cab", "Cab (IR)", juce::Colour (0xff8a6a4a))
{
    addParam ("level", "Level", -24.0f, 24.0f, 0.0f, " dB");
    addParam ("lowcut", "Low Cut", 20.0f, 400.0f, 70.0f, " Hz", 100.0f);
    addParam ("highcut", "High Cut", 2000.0f, 20000.0f, 9000.0f, " Hz", 8000.0f);
    addHidden ("sim", 0.0f, 1.0f, 0.0f); // stock 4x12-ish cab sim when no IR is loaded
}

void CabBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    conv.prepare ({ spec.sampleRate, spec.maximumBlockSize, 1 });
    mono.assign ((size_t) spec.maximumBlockSize, 0.0f);
    lowCutC = IIRCoeffs::makeHighPass (spec.sampleRate, 70.0f);
    highCutC = IIRCoeffs::makeLowPass (spec.sampleRate, 9000.0f);
    prepareStereoFilter (lowCut, lowCutC);
    prepareStereoFilter (highCut, highCutC);
    lastLow = lastHigh = -1.0f;
    const double sr = spec.sampleRate;
    const float nyq = (float) sr * 0.45f;
    simC[0] = IIRCoeffs::makeHighPass (sr, 85.0f, 0.9f);
    simC[1] = IIRCoeffs::makePeakFilter (sr, 115.0f, 1.2f, dbToGain (3.5f));
    simC[2] = IIRCoeffs::makePeakFilter (sr, 2300.0f, 1.3f, dbToGain (4.0f));
    simC[3] = IIRCoeffs::makeLowPass (sr, juce::jmin (4800.0f, nyq), 0.75f);
    simC[4] = IIRCoeffs::makeLowPass (sr, juce::jmin (6500.0f, nyq), 0.6f);
    for (size_t i = 0; i < simFilters.size(); ++i)
    {
        simFilters[i].coefficients = simC[i];
        simFilters[i].reset();
    }
    level.reset (spec.sampleRate, 0.03);
    level.setCurrentAndTargetValue (dbToGain (p (pLevel)));
}

void CabBlock::reset()
{
    conv.reset();
    for (auto& f : lowCut) f.reset();
    for (auto& f : highCut) f.reset();
}

void CabBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    sumToMono (buffer, numSamples, mono.data());

    if (hasIR.load (std::memory_order_acquire))
    {
        float* ch[] = { mono.data() };
        juce::dsp::AudioBlock<float> block (ch, 1, (size_t) numSamples);
        conv.process (juce::dsp::ProcessContextReplacing<float> (block));
    }
    else if (p (pSim) > 0.5f)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            float s = mono[(size_t) i];
            for (auto& f : simFilters)
                s = f.processSample (s);
            mono[(size_t) i] = s * 0.8f;
        }
    }

    if (p (pLowCut) != lastLow)
    {
        lastLow = p (pLowCut);
        *lowCutC = IIRArray::makeHighPass (sampleRate, lastLow, 0.707f);
    }
    if (p (pHighCut) != lastHigh)
    {
        lastHigh = juce::jmin (p (pHighCut), (float) sampleRate * 0.45f);
        *highCutC = IIRArray::makeLowPass (sampleRate, lastHigh, 0.707f);
    }

    level.setTargetValue (dbToGain (p (pLevel)));
    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        const float s = highCut[0].processSample (lowCut[0].processSample (mono[(size_t) i])) * level.getNextValue();
        l[i] = r[i] = s;
    }
}

bool CabBlock::loadFile (const juce::File& file, juce::String& error)
{
    if (! file.existsAsFile())
    {
        error = "File not found";
        return false;
    }
    conv.loadImpulseResponse (file, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes,
                              0, juce::dsp::Convolution::Normalise::yes);
    hasIR.store (true, std::memory_order_release);
    const juce::ScopedLock sl (fileLock);
    irFile = file;
    return true;
}

void CabBlock::clearFile()
{
    hasIR.store (false);
    const juce::ScopedLock sl (fileLock);
    irFile = juce::File();
}

juce::File CabBlock::getLoadedFile() const
{
    const juce::ScopedLock sl (fileLock);
    return irFile;
}

juce::String CabBlock::getStatusText() const
{
    const juce::ScopedLock sl (fileLock);
    if (irFile == juce::File())
        return p (pSim) > 0.5f ? juce::String ("Stock cab sim - load an IR for a real cab") : juce::String ("No IR - drop a .wav file");
    return irFile.getFileNameWithoutExtension();
}

// ===========================================================================
// Noise gate
// ===========================================================================
GateBlock::GateBlock() : Block ("gate", "Noise Gate", juce::Colour (0xff5b6c7d))
{
    addParam ("threshold", "Threshold", -96.0f, 0.0f, -60.0f, " dB");
    addParam ("release", "Release", 5.0f, 500.0f, 80.0f, " ms", 80.0f);
    addParam ("hold", "Hold", 0.0f, 250.0f, 20.0f, " ms");
}

void GateBlock::prepare (const juce::dsp::ProcessSpec&) { reset(); }

void GateBlock::reset()
{
    env = 0.0f;
    gain = 0.0f;
    holdCounter = 0;
    open = false;
}

void GateBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    const float thrOpen = dbToGain (p (pThreshold));
    const float thrClose = thrOpen * 0.5f; // 6 dB hysteresis
    const float envDecay = timeCoef (8.0f, sampleRate);
    const float attack = timeCoef (0.5f, sampleRate);
    const float release = timeCoef (p (pRelease), sampleRate);
    const int holdSamples = (int) (p (pHold) * 0.001f * (float) sampleRate);

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        const float x = std::max (std::abs (l[i]), std::abs (r[i]));
        env = std::max (x, env * envDecay);

        if (env > thrOpen)
        {
            open = true;
            holdCounter = holdSamples;
        }
        else if (env < thrClose)
        {
            if (holdCounter > 0) --holdCounter;
            else open = false;
        }

        if (open) gain = 1.0f + (gain - 1.0f) * attack;
        else gain *= release;

        l[i] *= gain;
        r[i] *= gain;
    }
}

// ===========================================================================
// Compressor (feed-forward, soft knee, stereo linked, parallel mix)
// ===========================================================================
CompressorBlock::CompressorBlock() : Block ("comp", "Compressor", juce::Colour (0xff3f7fbf))
{
    addParam ("threshold", "Threshold", -60.0f, 0.0f, -24.0f, " dB");
    addParam ("ratio", "Ratio", 1.0f, 20.0f, 4.0f, ":1", 4.0f);
    addParam ("attack", "Attack", 0.1f, 100.0f, 8.0f, " ms", 10.0f);
    addParam ("release", "Release", 10.0f, 1000.0f, 150.0f, " ms", 150.0f);
    addParam ("makeup", "Makeup", 0.0f, 24.0f, 6.0f, " dB");
    addParam ("mix", "Mix", 0.0f, 1.0f, 1.0f);
    addHidden ("mode", 0.0f, 1.0f, 0.0f);
}

void CompressorBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    makeup.reset (spec.sampleRate, 0.03);
    mix.reset (spec.sampleRate, 0.03);
    makeup.setCurrentAndTargetValue (dbToGain (p (pMakeup)));
    mix.setCurrentAndTargetValue (p (pMix));
    reset();
}

void CompressorBlock::reset() { env = 0.0f; }

void CompressorBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    const float thr = p (pThreshold);
    const float slope = 1.0f - 1.0f / p (pRatio);
    const bool opto = p (pMode) > 0.5f;
    const float knee = opto ? 12.0f : 6.0f;
    const float att = timeCoef (opto ? juce::jmax (10.0f, p (pAttack)) : p (pAttack), sampleRate);
    const float relFast = timeCoef (p (pRelease), sampleRate);
    const float relSlow = timeCoef (p (pRelease) * 4.0f, sampleRate); // optical cell: slower the harder it was hit
    makeup.setTargetValue (dbToGain (p (pMakeup)));
    mix.setTargetValue (p (pMix));

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        const float over = gainToDb (std::max (std::abs (l[i]), std::abs (r[i]))) - thr;
        float gr;
        if (over <= -knee * 0.5f) gr = 0.0f;
        else if (over >= knee * 0.5f) gr = over * slope;
        else { const float k = over + knee * 0.5f; gr = slope * k * k / (2.0f * knee); }

        const float rel = opto ? relFast + (relSlow - relFast) * juce::jlimit (0.0f, 1.0f, env / 12.0f) : relFast;
        env = gr + (gr > env ? att : rel) * (env - gr);

        const float g = dbToGain (-env) * makeup.getNextValue();
        const float m = mix.getNextValue();
        const float wetGain = 1.0f - m + m * g;
        l[i] *= wetGain;
        r[i] *= wetGain;
    }
}

// ===========================================================================
// Parametric EQ
// ===========================================================================
EqBlock::EqBlock() : Block ("eq", "Parametric EQ", juce::Colour (0xff6b8fd6))
{
    addParam ("lowcut", "Low Cut", 20.0f, 500.0f, 20.0f, " Hz", 100.0f);
    addParam ("low", "Low", -15.0f, 15.0f, 0.0f, " dB");
    addParam ("lmfreq", "Lo-Mid Hz", 150.0f, 2000.0f, 400.0f, " Hz", 500.0f);
    addParam ("lowmid", "Lo-Mid", -15.0f, 15.0f, 0.0f, " dB");
    addParam ("hmfreq", "Hi-Mid Hz", 800.0f, 8000.0f, 2000.0f, " Hz", 2500.0f);
    addParam ("highmid", "Hi-Mid", -15.0f, 15.0f, 0.0f, " dB");
    addParam ("high", "High", -15.0f, 15.0f, 0.0f, " dB");
    addParam ("highcut", "High Cut", 1000.0f, 20000.0f, 20000.0f, " Hz", 6000.0f);
    addParam ("level", "Level", -24.0f, 24.0f, 0.0f, " dB");
}

void EqBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    for (auto& c : coeffs)
        c = IIRCoeffs::makeAllPass (spec.sampleRate, 1000.0f);
    for (auto& ch : filters)
        for (int b = 0; b < numBands; ++b)
        {
            ch[(size_t) b].coefficients = coeffs[(size_t) b];
            ch[(size_t) b].reset();
        }
    level.reset (spec.sampleRate, 0.03);
    level.setCurrentAndTargetValue (dbToGain (p (pLevel)));
    updateCoefficients (true);
}

void EqBlock::reset()
{
    for (auto& ch : filters)
        for (auto& f : ch)
            f.reset();
}

void EqBlock::updateCoefficients (bool force)
{
    bool changed = force;
    for (int i = 0; i < 8; ++i)
        changed |= (last[(size_t) i] != p (i));
    if (! changed)
        return;
    for (int i = 0; i < 8; ++i)
        last[(size_t) i] = p (i);

    const double sr = sampleRate;
    const float nyq = (float) sr * 0.45f;
    *coeffs[0] = IIRArray::makeHighPass (sr, p (pLowCut), 0.707f);
    *coeffs[1] = IIRArray::makeLowShelf (sr, 100.0f, 0.707f, dbToGain (p (pLow)));
    *coeffs[2] = IIRArray::makePeakFilter (sr, p (pLowMidFreq), 1.0f, dbToGain (p (pLowMid)));
    *coeffs[3] = IIRArray::makePeakFilter (sr, juce::jmin (p (pHighMidFreq), nyq), 1.0f, dbToGain (p (pHighMid)));
    *coeffs[4] = IIRArray::makeHighShelf (sr, juce::jmin (6000.0f, nyq), 0.707f, dbToGain (p (pHigh)));
    *coeffs[5] = IIRArray::makeLowPass (sr, juce::jmin (p (pHighCut), nyq), 0.707f);
}

void EqBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    updateCoefficients (false);
    level.setTargetValue (dbToGain (p (pLevel)));

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        float a = l[i], b = r[i];
        for (int band = 0; band < numBands; ++band)
        {
            a = filters[0][(size_t) band].processSample (a);
            b = filters[1][(size_t) band].processSample (b);
        }
        const float g = level.getNextValue();
        l[i] = a * g;
        r[i] = b * g;
    }
}

// ===========================================================================
// Graphic EQ (7 fixed bands)
// ===========================================================================
namespace
{
constexpr float geqFreqs[GraphicEqBlock::numBands] { 100.0f, 200.0f, 400.0f, 800.0f, 1600.0f, 3200.0f, 6400.0f };
}

GraphicEqBlock::GraphicEqBlock() : Block ("geq", "Graphic EQ", juce::Colour (0xff5f86c9))
{
    for (auto f : geqFreqs)
    {
        const auto label = f >= 1000.0f ? juce::String (f / 1000.0f, 1).trimCharactersAtEnd (".0") + "k" : juce::String ((int) f);
        addParam ("b" + juce::String ((int) f), label, -12.0f, 12.0f, 0.0f, " dB");
    }
    addParam ("level", "Level", -24.0f, 24.0f, 0.0f, " dB");
}

void GraphicEqBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    for (int b = 0; b < numBands; ++b)
    {
        coeffs[(size_t) b] = IIRCoeffs::makePeakFilter (spec.sampleRate, geqFreqs[b], 1.1f, 1.0f);
        for (auto& ch : filters)
            ch[(size_t) b].coefficients = coeffs[(size_t) b];
    }
    last.fill (1000.0f);
    level.reset (spec.sampleRate, 0.03);
    level.setCurrentAndTargetValue (dbToGain (p (numBands)));
    reset();
}

void GraphicEqBlock::reset()
{
    for (auto& ch : filters)
        for (auto& f : ch)
            f.reset();
}

void GraphicEqBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    for (int b = 0; b < numBands; ++b)
        if (p (b) != last[(size_t) b])
        {
            last[(size_t) b] = p (b);
            *coeffs[(size_t) b] = IIRArray::makePeakFilter (sampleRate, geqFreqs[b], 1.1f, dbToGain (last[(size_t) b]));
        }

    level.setTargetValue (dbToGain (p (numBands)));
    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        float sl = l[i], sr = r[i];
        for (int b = 0; b < numBands; ++b)
        {
            if (last[(size_t) b] == 0.0f)
                continue;
            sl = filters[0][(size_t) b].processSample (sl);
            sr = filters[1][(size_t) b].processSample (sr);
        }
        const float g = level.getNextValue();
        l[i] = sl * g;
        r[i] = sr * g;
    }
}

// ===========================================================================
// Delay (digital / analog flavour, ping-pong)
// ===========================================================================
DelayBlock::DelayBlock() : Block ("delay", "Delay", juce::Colour (0xff3fa7a7))
{
    addParam ("time", "Time", 20.0f, 2000.0f, 380.0f, " ms", 400.0f);
    addParam ("feedback", "Feedback", 0.0f, 95.0f, 35.0f, " %");
    addParam ("mix", "Mix", 0.0f, 1.0f, 0.3f);
    addParam ("tone", "Tone", 800.0f, 16000.0f, 5000.0f, " Hz", 4000.0f);
    addParam ("lowcut", "Low Cut", 20.0f, 1000.0f, 120.0f, " Hz", 150.0f);
    addParam ("mod", "Mod", 0.0f, 1.0f, 0.15f);
    addToggle ("pingpong", "Ping-Pong", false);
    addToggle ("analog", "Analog", true);
    addTempoSync (4); // 1/4
}

void DelayBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    for (auto& l : lines)
        l.allocate ((int) (4.1 * spec.sampleRate) + 64); // synced 1/1 at 60 BPM = 4 s
    timeSamples.reset (spec.sampleRate, 0.25);
    mix.reset (spec.sampleRate, 0.03);
    feedback.reset (spec.sampleRate, 0.03);
    timeSamples.setCurrentAndTargetValue (p (pTime) * 0.001f * (float) spec.sampleRate);
    mix.setCurrentAndTargetValue (p (pMix));
    feedback.setCurrentAndTargetValue (p (pFeedback) * 0.01f);
    reset();
}

void DelayBlock::reset()
{
    for (auto& l : lines) l.clear();
    for (auto& f : toneLP) f.reset();
    for (auto& f : lowCutHP) f.reset();
    lfoPhase = 0.0f;
}

void DelayBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    const float timeMs = isSynced() ? (float) (beatsToSeconds (syncedBeats()) * 1000.0) : p (pTime);
    timeSamples.setTargetValue (timeMs * 0.001f * (float) sampleRate);
    mix.setTargetValue (p (pMix));
    feedback.setTargetValue (p (pFeedback) * 0.01f);
    for (auto& f : toneLP) f.setCutoff (juce::jmin (p (pTone), (float) sampleRate * 0.45f), sampleRate);
    for (auto& f : lowCutHP) f.setCutoff (p (pLowCut), sampleRate);

    const bool pingPong = p (pPingPong) > 0.5f;
    const bool analog = p (pAnalog) > 0.5f;
    const float modDepth = p (pMod) * 0.004f * (float) sampleRate; // up to ~4 ms wow
    const float lfoInc = kTwoPi * 0.6f / (float) sampleRate;
    const float maxDelay = (float) (lines[0].capacity() - 8);

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        lfoPhase += lfoInc;
        if (lfoPhase > kTwoPi) lfoPhase -= kTwoPi;

        const float t = juce::jlimit (2.0f, maxDelay, timeSamples.getNextValue() + modDepth * (1.0f + std::sin (lfoPhase)) * 0.5f);
        float dl = lines[0].readCubic (t);
        float dr = lines[1].readCubic (t);

        float fl = lowCutHP[0].process (toneLP[0].process (dl));
        float fr = lowCutHP[1].process (toneLP[1].process (dr));
        if (analog)
        {
            fl = softClip (fl);
            fr = softClip (fr);
        }

        const float fb = feedback.getNextValue();
        const float inL = l[i], inR = r[i];
        if (pingPong)
        {
            lines[0].push (0.5f * (inL + inR) + fr * fb);
            lines[1].push (fl * fb);
        }
        else
        {
            lines[0].push (inL + fl * fb);
            lines[1].push (inR + fr * fb);
        }

        const float m = mix.getNextValue();
        l[i] = inL + dl * m;
        r[i] = inR + dr * m;
    }
}

// ===========================================================================
// Reverb (FDN)
// ===========================================================================
ReverbBlock::ReverbBlock() : Block ("reverb", "Reverb", juce::Colour (0xff8b5fbf))
{
    addParam ("mix", "Mix", 0.0f, 1.0f, 0.25f);
    addParam ("decay", "Decay", 0.3f, 15.0f, 2.5f, " s", 2.5f);
    addParam ("size", "Size", 0.0f, 1.0f, 0.6f);
    addParam ("predelay", "Pre-Delay", 0.0f, 200.0f, 20.0f, " ms", 40.0f);
    addParam ("damping", "Damping", 1000.0f, 16000.0f, 6500.0f, " Hz", 5000.0f);
    addParam ("lowcut", "Low Cut", 20.0f, 600.0f, 150.0f, " Hz", 150.0f);
    addParam ("mod", "Mod", 0.0f, 1.0f, 0.3f);
    addParam ("diffusion", "Diffusion", 0.0f, 1.0f, 0.7f);
    addParam ("shimmer", "Shimmer", 0.0f, 1.0f, 0.0f);
}

void ReverbBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    reverb.prepare (spec.sampleRate);
    wet.setSize (2, (int) spec.maximumBlockSize, false, true, false);
    input.setSize (2, (int) spec.maximumBlockSize, false, true, false);
    for (auto& h : wetHistory) h.allocate ((int) spec.maximumBlockSize + 8);
    for (auto& s : shifters) s.prepare (spec.sampleRate);
    for (auto& f : shimmerLP) f.setCutoff (6000.0f, spec.sampleRate);
    mix.reset (spec.sampleRate, 0.03);
    mix.setCurrentAndTargetValue (p (pMix));
    shimmer.reset (spec.sampleRate, 0.05);
    shimmer.setCurrentAndTargetValue (p (pShimmer));
    last.fill (-1.0f);
}

void ReverbBlock::reset()
{
    reverb.reset();
    for (auto& h : wetHistory) h.clear();
    for (auto& s : shifters) s.reset();
    for (auto& f : shimmerLP) f.reset();
}

void ReverbBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    bool changed = false;
    for (int i = 1; i < 8; ++i)
        changed |= last[(size_t) i] != p (i);
    if (changed)
    {
        for (int i = 1; i < 8; ++i)
            last[(size_t) i] = p (i);
        reverb.setParameters (p (pDecay), p (pSize), p (pPredelay), juce::jmin (p (pDamping), (float) sampleRate * 0.45f),
                              p (pMod), p (pLowCut), p (pDiffusion));
    }

    // Shimmer: the wet signal from one buffer ago, pitched up an octave, is fed back into the input.
    shimmer.setTargetValue (p (pShimmer));
    const float* inL = buffer.getReadPointer (0);
    const float* inR = buffer.getReadPointer (1);
    if (shimmer.getTargetValue() > 0.0f || shimmer.isSmoothing())
    {
        auto* il = input.getWritePointer (0);
        auto* ir = input.getWritePointer (1);
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = shimmer.getNextValue() * 0.45f;
            const int back = numSamples - i; // >= 1: always a sample from the previous buffer
            il[i] = inL[i] + dsp::softClip (shimmerLP[0].process (shifters[0].process (wetHistory[0].readInt (back), 2.0f)) * g);
            ir[i] = inR[i] + dsp::softClip (shimmerLP[1].process (shifters[1].process (wetHistory[1].readInt (back), 2.0f)) * g);
        }
        inL = il;
        inR = ir;
    }

    reverb.process (inL, inR, wet.getWritePointer (0), wet.getWritePointer (1), numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        wetHistory[0].push (wet.getSample (0, i));
        wetHistory[1].push (wet.getSample (1, i));
    }

    mix.setTargetValue (p (pMix));
    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    auto* wl = wet.getReadPointer (0);
    auto* wr = wet.getReadPointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        const float m = mix.getNextValue();
        l[i] += wl[i] * m;
        r[i] += wr[i] * m;
    }
}

// ===========================================================================
// Stereo chorus
// ===========================================================================
ChorusBlock::ChorusBlock() : Block ("chorus", "Chorus", juce::Colour (0xff4f9fd0))
{
    addParam ("rate", "Rate", 0.05f, 5.0f, 0.8f, " Hz", 1.0f);
    addParam ("depth", "Depth", 0.0f, 1.0f, 0.4f);
    addParam ("delay", "Delay", 2.0f, 25.0f, 7.0f, " ms");
    addParam ("mix", "Mix", 0.0f, 1.0f, 0.5f);
    addParam ("width", "Width", 0.0f, 1.0f, 1.0f);
    addHidden ("mode", 0.0f, 2.0f, 0.0f);
}

void ChorusBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    for (auto& l : lines)
        l.allocate ((int) (0.04 * spec.sampleRate) + 16);
    mix.reset (spec.sampleRate, 0.03);
    mix.setCurrentAndTargetValue (p (pMix));
    reset();
}

void ChorusBlock::reset()
{
    for (auto& l : lines) l.clear();
    phase = 0.0f;
}

void ChorusBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    const float inc = kTwoPi * p (pRate) / (float) sampleRate;
    const float centre = p (pDelay) * 0.001f * (float) sampleRate;
    const float depth = p (pDepth) * centre * 0.8f;
    const float offset = p (pWidth) * kTwoPi * 0.25f; // up to 90 degrees between sides
    const int mode = juce::roundToInt (p (pMode));
    mix.setTargetValue (p (pMix));

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        phase += inc;
        if (phase > kTwoPi) phase -= kTwoPi;

        lines[0].push (l[i]);
        lines[1].push (r[i]);
        float wl, wr;
        if (mode == 1)
        {
            // tri-chorus: three voices 120 degrees apart per side
            wl = wr = 0.0f;
            for (int v = 0; v < 3; ++v)
            {
                const float ph = phase + (float) v * kTwoPi / 3.0f;
                wl += lines[0].readCubic (std::max (2.0f, centre + depth * std::sin (ph)));
                wr += lines[1].readCubic (std::max (2.0f, centre + depth * std::sin (ph + offset)));
            }
            wl *= 0.45f;
            wr *= 0.45f;
        }
        else
        {
            wl = lines[0].readCubic (std::max (2.0f, centre + depth * std::sin (phase)));
            wr = lines[1].readCubic (std::max (2.0f, centre + depth * std::sin (phase + offset)));
        }

        const float m = mix.getNextValue();
        if (mode == 2)
        {
            // vibrato: wet only, mix blends towards the dry signal
            l[i] = l[i] * (1.0f - m) + wl * m;
            r[i] = r[i] * (1.0f - m) + wr * m;
        }
        else
        {
            l[i] = l[i] * (1.0f - 0.5f * m) + wl * m * 0.7f;
            r[i] = r[i] * (1.0f - 0.5f * m) + wr * m * 0.7f;
        }
    }
}

// ===========================================================================
// Clean boost with tightening high-pass (great in front of NAM amps)
// ===========================================================================
BoostBlock::BoostBlock() : Block ("boost", "Boost", juce::Colour (0xffc9b037))
{
    addParam ("gain", "Gain", 0.0f, 24.0f, 6.0f, " dB");
    addParam ("tight", "Tight", 20.0f, 1000.0f, 20.0f, " Hz", 200.0f);
}

void BoostBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    gain.reset (spec.sampleRate, 0.03);
    gain.setCurrentAndTargetValue (dbToGain (p (pGain)));
    hpC = IIRCoeffs::makeHighPass (spec.sampleRate, 20.0f);
    prepareStereoFilter (hp, hpC);
    lastTight = -1.0f;
}

void BoostBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    if (p (pTight) != lastTight)
    {
        lastTight = p (pTight);
        *hpC = IIRArray::makeHighPass (sampleRate, lastTight, 0.707f);
    }
    gain.setTargetValue (dbToGain (p (pGain)));
    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = gain.getNextValue();
        l[i] = hp[0].processSample (l[i]) * g;
        r[i] = hp[1].processSample (r[i]) * g;
    }
}

// ===========================================================================
// Drive: tube overdrive / transparent overdrive / fuzz / distortion
// ===========================================================================
DriveBlock::DriveBlock (juce::String type, juce::String displayName, juce::Colour c) : Block (std::move (type), std::move (displayName), c)
{
    addParam ("drive", "Drive", 0.0f, 1.0f, 0.5f);
    addParam ("tone", "Tone", 0.0f, 1.0f, 0.5f);
    addParam ("level", "Level", -24.0f, 12.0f, 0.0f, " dB");
    addParam ("mix", "Mix", 0.0f, 1.0f, 1.0f);
    addHidden ("mode", 0.0f, 3.0f, 0.0f);
}

void DriveBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    level.reset (spec.sampleRate, 0.03);
    mix.reset (spec.sampleRate, 0.03);
    level.setCurrentAndTargetValue (dbToGain (p (pLevel)));
    mix.setCurrentAndTargetValue (p (pMix));
    for (auto& f : dcBlock) f.setCutoff (15.0f, spec.sampleRate);
    dryBuf.setSize (2, (int) spec.maximumBlockSize, false, true, false);
    reset();
}

void DriveBlock::reset()
{
    for (auto& f : preHP) f.reset();
    for (auto& f : preLP) f.reset();
    for (auto& f : toneA) f.reset();
    for (auto& f : toneB) f.reset();
    for (auto& f : dcBlock) f.reset();
}

void DriveBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    const int mode = juce::roundToInt (p (pMode));
    const float drive = p (pDrive);
    // per mode: clipping-path high-pass (mid hump / tightness), pre low-pass, gain range in dB
    const float hpHz[] = { 720.0f, 350.0f, 60.0f, 250.0f };
    const float lpHz[] = { 9000.0f, 12000.0f, 5000.0f, 7000.0f };
    const float gainDb[] = { 36.0f, 30.0f, 52.0f, 46.0f };
    const float gain = dbToGain (4.0f + drive * gainDb[mode]);
    const float toneHz = 600.0f * std::pow (2.0f, p (pTone) * 4.2f); // ~600 Hz .. 11 kHz
    for (int ch = 0; ch < 2; ++ch)
    {
        preHP[(size_t) ch].setCutoff (hpHz[mode], sampleRate);
        preLP[(size_t) ch].setCutoff (juce::jmin (lpHz[mode], (float) sampleRate * 0.45f), sampleRate);
        toneA[(size_t) ch].setCutoff (juce::jmin (toneHz, (float) sampleRate * 0.45f), sampleRate);
        toneB[(size_t) ch].setCutoff (juce::jmin (toneHz * 1.6f, (float) sampleRate * 0.45f), sampleRate);
    }
    level.setTargetValue (dbToGain (p (pLevel)));
    mix.setTargetValue (p (pMix));
    const int n = juce::jmin (numSamples, dryBuf.getNumSamples());
    for (int ch = 0; ch < 2; ++ch)
        dryBuf.copyFrom (ch, 0, buffer, ch, 0, n);

    for (int ch = 0; ch < 2; ++ch)
    {
        auto* x = buffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
        {
            const float in = x[i];
            const float path = preLP[(size_t) ch].process (preHP[(size_t) ch].process (in)) * gain;
            float y;
            switch (mode)
            {
                case 0: // tube screamer style: asymmetric soft clip + clean low end kept
                    y = (path > 0.0f ? std::tanh (path) : std::tanh (path * 0.8f) * 1.1f) * 0.6f + in * 0.5f;
                    break;
                case 1: // transparent (klon-style): diode clip blended with lots of clean signal
                    y = (path / (1.0f + std::abs (path))) * (0.3f + 0.5f * drive) + in * (1.1f - 0.6f * drive);
                    break;
                case 2: // fuzz: biased hard clip, gated feel
                {
                    const float b = path + 0.25f;
                    y = (juce::jlimit (-0.7f, 1.0f, b) - 0.15f) * 0.7f;
                    break;
                }
                default: // distortion: hard-ish symmetric clip
                    y = softClip (path * 1.5f) * 0.55f;
                    break;
            }
            y = dcBlock[(size_t) ch].process (y);
            y = toneB[(size_t) ch].process (toneA[(size_t) ch].process (y));
            x[i] = y; // level & mix applied below
        }
    }

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    auto* dl = dryBuf.getReadPointer (0);
    auto* dr = dryBuf.getReadPointer (1);
    for (int i = 0; i < n; ++i)
    {
        const float g = level.getNextValue();
        const float mm = mix.getNextValue();
        l[i] = dl[i] * (1.0f - mm) + l[i] * g * mm;
        r[i] = dr[i] * (1.0f - mm) + r[i] * g * mm;
    }
}

// ===========================================================================
// Flanger (jet / thru-zero tape)
// ===========================================================================
FlangerBlock::FlangerBlock() : Block ("flanger", "Flanger", juce::Colour (0xff4a86c8))
{
    addParam ("rate", "Rate", 0.03f, 5.0f, 0.25f, " Hz", 0.5f);
    addParam ("depth", "Depth", 0.0f, 1.0f, 0.7f);
    addParam ("manual", "Manual", 0.3f, 8.0f, 2.5f, " ms", 2.0f);
    addParam ("feedback", "Feedback", -95.0f, 95.0f, 60.0f, " %");
    addParam ("mix", "Mix", 0.0f, 1.0f, 0.5f);
    addHidden ("mode", 0.0f, 1.0f, 0.0f);
}

void FlangerBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    for (auto& l : lines) l.allocate ((int) (0.02 * spec.sampleRate) + 16);
    for (auto& l : dryLines) l.allocate ((int) (0.01 * spec.sampleRate) + 16);
    manual.reset (spec.sampleRate, 0.05);
    manual.setCurrentAndTargetValue (p (pManual));
    reset();
}

void FlangerBlock::reset()
{
    for (auto& l : lines) l.clear();
    for (auto& l : dryLines) l.clear();
    fbState = {};
    phase = 0.0f;
}

void FlangerBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    const float inc = p (pRate) / (float) sampleRate;
    const float depth = p (pDepth);
    const float fb = p (pFeedback) * 0.01f;
    const float m = p (pMix);
    const bool thruZero = p (pMode) > 0.5f;
    const float msToS = 0.001f * (float) sampleRate;
    manual.setTargetValue (p (pManual));

    for (int i = 0; i < numSamples; ++i)
    {
        phase += inc;
        if (phase >= 1.0f) phase -= 1.0f;
        const float man = manual.getNextValue();

        for (int ch = 0; ch < 2; ++ch)
        {
            float ph = phase + (ch == 1 ? 0.25f : 0.0f);
            if (ph >= 1.0f) ph -= 1.0f;
            const float tri = ph < 0.5f ? ph * 2.0f : 2.0f - ph * 2.0f; // 0..1

            auto* x = buffer.getWritePointer (ch);
            const float in = x[i];
            auto& line = lines[(size_t) ch];
            line.push (in + fbState[(size_t) ch] * fb);

            float d, dry;
            if (thruZero)
            {
                // dry is delayed by `manual`; the wet tap sweeps around it and crosses zero
                dryLines[(size_t) ch].push (in);
                dry = dryLines[(size_t) ch].readCubic (std::max (2.0f, man * msToS));
                d = std::max (2.0f, man * msToS * (1.0f + depth * (tri * 2.0f - 1.0f)));
            }
            else
            {
                dry = in;
                d = std::max (2.0f, (0.15f + man * (1.0f - depth + depth * tri)) * msToS);
            }
            const float wet = line.readCubic (d);
            fbState[(size_t) ch] = wet;
            x[i] = (dry + (thruZero ? -wet : wet) * m) / (1.0f + 0.5f * m);
        }
    }
}

// ===========================================================================
// Phaser (2..12 first-order allpass stages, feedback)
// ===========================================================================
// ===========================================================================
PitchBlock::PitchBlock() : Block ("pitch", "Pitch", juce::Colour (0xffb06ad0))
{
    addParam ("semis", "Semitones", -24.0f, 24.0f, 0.0f, " st").step = 1.0f;
    addParam ("fine", "Fine", -50.0f, 50.0f, 0.0f, " ct");
    addParam ("mix", "Mix", 0.0f, 1.0f, 1.0f);
    addParam ("level", "Level", -12.0f, 12.0f, 0.0f, " dB");
}

void PitchBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    const double fs = spec.sampleRate;
    for (auto& l : lines)
        l.allocate ((int) (0.15 * fs) + 16);
    monoLine.allocate ((int) (0.15 * fs) + 16);
    windowClean = cleanChords.load();
    applyWindow (windowClean);
    ratio.reset (fs, 0.05);
    active.reset (fs, 0.03);
    mix.reset (fs, 0.03);
    level.reset (fs, 0.03);
    reset();
}

void PitchBlock::applyWindow (bool clean)
{
    const double fs = sampleRate;
    if (clean)
    {
        // measured: a ~30 ms search with a 10 ms correlation finds splice points that keep low
        // chords (several periods of the lowest notes) together; the line then needs ~60 ms
        corrLen = (int) (0.010 * fs);
        dMin = (float) (0.0105 * fs);  // >= corrLen: the search compares samples already in the line
        range = (float) (0.050 * fs);
        search = (float) (0.030 * fs);
    }
    else
    {
        corrLen = (int) (0.0033 * fs);
        dMin = (float) (0.005 * fs);
        range = (float) (0.030 * fs);  // a head travels this far before handing over
        search = (float) (0.015 * fs); // covers one period down to ~66 Hz
    }
}

void PitchBlock::reset()
{
    for (auto& l : lines) l.clear();
    monoLine.clear();
    headA = dMin + range * 0.5f;
    fadePos = -1;
    const float semis = p (pSemis) + p (pFine) * 0.01f;
    ratio.setCurrentAndTargetValue (std::pow (2.0f, semis / 12.0f));
    active.setCurrentAndTargetValue (std::abs (semis) > 0.001f ? 1.0f : 0.0f);
    mix.setCurrentAndTargetValue (p (pMix));
    level.setCurrentAndTargetValue (dsp::dbToGain (p (pLevel)));
}

// Delay in [from, to] whose waveform best continues what head A plays now.
float PitchBlock::bestSpliceDelay (float from, float to, float current) const
{
    const int a = juce::roundToInt (current);
    float best = (from + to) * 0.5f;
    double bestScore = -1.0e30;
    for (int c = (int) from; c <= (int) to; c += 2)
    {
        double dot = 0.0, energy = 1.0e-9;
        for (int j = 0; j < corrLen; j += 2)
        {
            const float xb = monoLine.readInt (c - j);
            dot += (double) monoLine.readInt (a - j) * xb;
            energy += (double) xb * xb;
        }
        const double score = dot / std::sqrt (energy);
        if (score > bestScore) { bestScore = score; best = (float) c; }
    }
    return best;
}

void PitchBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    if (const bool clean = cleanChords.load (std::memory_order_relaxed); clean != windowClean)
    {
        windowClean = clean;
        applyWindow (clean);
        headA = dMin + range * 0.5f; // restart the heads inside the new window
        fadePos = -1;
    }
    const float semis = p (pSemis) + p (pFine) * 0.01f;
    ratio.setTargetValue (std::pow (2.0f, semis / 12.0f));
    active.setTargetValue (std::abs (semis) > 0.001f ? 1.0f : 0.0f); // 0 st: clean dry
    mix.setTargetValue (p (pMix));
    level.setTargetValue (dsp::dbToGain (p (pLevel)));

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    const float dMax = dMin + range;

    for (int i = 0; i < numSamples; ++i)
    {
        lines[0].push (l[i]);
        lines[1].push (r[i]);
        monoLine.push (0.5f * (l[i] + r[i]));

        const float rt = ratio.getNextValue();
        const float drift = 1.0f - rt; // delay change per sample: + when going down, - when going up

        // hand over before head A leaves its range
        if (fadePos < 0 && std::abs (drift) > 1.0e-5f
            && ((drift > 0.0f && headA >= dMax) || (drift < 0.0f && headA <= dMin)))
        {
            headB = drift > 0.0f ? bestSpliceDelay (dMin, dMin + search, headA)
                                 : bestSpliceDelay (dMax - search, dMax, headA);
            // crossfade must finish well before B reaches the other end
            const float travel = (range - search) / std::abs (drift);
            fadeLen = juce::jlimit (32, (int) (0.010 * sampleRate), (int) (travel * 0.5f));
            fadePos = 0;
        }

        float wl = lines[0].readCubic (headA), wr = lines[1].readCubic (headA);
        if (fadePos >= 0)
        {
            const float t = (float) fadePos / (float) fadeLen;
            const float ga = std::cos (t * juce::MathConstants<float>::halfPi);
            const float gb = std::sin (t * juce::MathConstants<float>::halfPi);
            wl = wl * ga + lines[0].readCubic (headB) * gb;
            wr = wr * ga + lines[1].readCubic (headB) * gb;
        }

        headA = juce::jlimit (2.0f, (float) (lines[0].capacity() - 8), headA + drift);
        if (fadePos >= 0)
        {
            headB = juce::jlimit (2.0f, (float) (lines[0].capacity() - 8), headB + drift);
            if (++fadePos >= fadeLen)
            {
                headA = headB;
                fadePos = -1;
            }
        }

        const float g = level.getNextValue();
        const float m = mix.getNextValue() * active.getNextValue();
        l[i] = l[i] * (1.0f - m) + wl * g * m;
        r[i] = r[i] * (1.0f - m) + wr * g * m;
    }
}

// ===========================================================================
PhaserBlock::PhaserBlock() : Block ("phaser", "Phaser", juce::Colour (0xff5a7fd0))
{
    addParam ("rate", "Rate", 0.03f, 8.0f, 0.5f, " Hz", 0.8f);
    addParam ("depth", "Depth", 0.0f, 1.0f, 0.7f);
    addParam ("feedback", "Feedback", 0.0f, 90.0f, 30.0f, " %");
    addParam ("stages", "Stages", 2.0f, 12.0f, 4.0f).step = 2.0f;
    addParam ("mix", "Mix", 0.0f, 1.0f, 1.0f);
    addTempoSync (0); // 1/1 - one sweep per bar
}

void PhaserBlock::prepare (const juce::dsp::ProcessSpec&) { reset(); }

void PhaserBlock::reset()
{
    for (auto& ch : apState) ch.fill (0.0f);
    fbState = {};
    phase = 0.0f;
}

void PhaserBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    const float inc = lfoRateHz (p (pRate)) / (float) sampleRate;
    lockLfoPhase (phase);
    const float depth = p (pDepth);
    const float fb = p (pFeedback) * 0.01f;
    const int stages = juce::jlimit (2, maxStages, 2 * juce::roundToInt (p (pStages) * 0.5f));
    const float m = p (pMix);
    const float fMin = 250.0f, octaves = 1.0f + depth * 4.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        phase += inc;
        if (phase >= 1.0f) phase -= 1.0f;

        if ((i & 15) == 0) // coefficients every 16 samples
            for (int ch = 0; ch < 2; ++ch)
            {
                const float lfo = 0.5f - 0.5f * std::cos (kTwoPi * (phase + (ch == 1 ? 0.25f : 0.0f)));
                const float f = juce::jmin (fMin * std::pow (2.0f, octaves * lfo), (float) sampleRate * 0.45f);
                const float t = std::tan (3.14159265f * f / (float) sampleRate);
                coef[(size_t) ch] = (t - 1.0f) / (t + 1.0f);
            }

        for (int ch = 0; ch < 2; ++ch)
        {
            auto* x = buffer.getWritePointer (ch);
            const float in = x[i];
            float s = in + fbState[(size_t) ch] * fb;
            const float a = coef[(size_t) ch];
            auto& st = apState[(size_t) ch];
            for (int k = 0; k < stages; ++k)
            {
                const float y = a * s + st[(size_t) k];
                st[(size_t) k] = s - a * y;
                s = y;
            }
            fbState[(size_t) ch] = s;
            x[i] = in * (1.0f - 0.5f * m) + s * 0.5f * m;
        }
    }
}

// ===========================================================================
// Tremolo (optical / bias / harmonic)
// ===========================================================================
TremoloBlock::TremoloBlock() : Block ("tremolo", "Tremolo", juce::Colour (0xff4fa0b8))
{
    addParam ("rate", "Rate", 0.5f, 15.0f, 4.5f, " Hz", 4.0f);
    addParam ("depth", "Depth", 0.0f, 1.0f, 0.6f);
    addParam ("shape", "Shape", 0.0f, 1.0f, 0.2f);
    addParam ("mix", "Mix", 0.0f, 1.0f, 1.0f);
    addHidden ("mode", 0.0f, 2.0f, 0.0f);
    addTempoSync (7); // 1/8
}

void TremoloBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    for (auto& f : split) f.setCutoff (800.0f, spec.sampleRate);
    reset();
}

void TremoloBlock::reset()
{
    for (auto& f : split) f.reset();
    phase = 0.0f;
    cell = 1.0f;
}

void TremoloBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    const float inc = lfoRateHz (p (pRate)) / (float) sampleRate;
    lockLfoPhase (phase);
    const float depth = p (pDepth);
    const float k = 1.0f + p (pShape) * 12.0f;
    const float norm = 1.0f / std::tanh (k);
    const float m = p (pMix);
    const int mode = juce::roundToInt (p (pMode));
    const float cellUp = timeCoef (4.0f, sampleRate), cellDown = timeCoef (35.0f, sampleRate);

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        phase += inc;
        if (phase >= 1.0f) phase -= 1.0f;
        const float shaped = std::tanh (k * std::sin (kTwoPi * phase)) * norm; // -1..1, sine -> square
        float g = 1.0f - depth * (0.5f - 0.5f * shaped);                      // 1-depth .. 1

        if (mode == 0)
        {
            // optical: the photocell reacts fast to light, slowly to dark
            cell = g + (g > cell ? cellUp : cellDown) * (cell - g);
            g = cell;
        }

        float outL, outR;
        if (mode == 2)
        {
            // harmonic: lows and highs pulse in opposite phase
            const float g2 = 1.0f - depth * (0.5f + 0.5f * shaped);
            const float lowL = split[0].process (l[i]), lowR = split[1].process (r[i]);
            outL = lowL * g + (l[i] - lowL) * g2;
            outR = lowR * g + (r[i] - lowR) * g2;
        }
        else if (mode == 1)
        {
            // bias: the gain swing also changes how hard the "tube" clips
            outL = softClip (l[i] * (0.6f + 0.8f * g)) * g;
            outR = softClip (r[i] * (0.6f + 0.8f * g)) * g;
        }
        else
        {
            outL = l[i] * g;
            outR = r[i] * g;
        }
        l[i] = l[i] * (1.0f - m) + outL * m;
        r[i] = r[i] * (1.0f - m) + outR * m;
    }
}

// ===========================================================================
// Rotary speaker (horn with doppler + drum, slow / fast with inertia)
// ===========================================================================
RotaryBlock::RotaryBlock() : Block ("rotary", "Rotary", juce::Colour (0xff6c8fb5))
{
    addToggle ("fast", "Fast", false);
    addParam ("balance", "Horn/Drum", 0.0f, 1.0f, 0.5f);
    addParam ("drive", "Drive", 0.0f, 1.0f, 0.2f);
    addParam ("width", "Width", 0.0f, 1.0f, 0.8f);
    addParam ("mix", "Mix", 0.0f, 1.0f, 1.0f);
}

void RotaryBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    xoverA.setCutoff (800.0f, spec.sampleRate);
    xoverB.setCutoff (800.0f, spec.sampleRate);
    hornLine.allocate ((int) (0.005 * spec.sampleRate) + 16);
    reset();
}

void RotaryBlock::reset()
{
    xoverA.reset();
    xoverB.reset();
    hornLine.clear();
    hornPhase = drumPhase = 0.0f;
    const bool fast = p (pFast) > 0.5f;
    hornRate = fast ? 6.8f : 0.8f;
    drumRate = fast ? 5.9f : 0.7f;
}

void RotaryBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    const bool fast = p (pFast) > 0.5f;
    const float hornTarget = fast ? 6.8f : 0.8f, drumTarget = fast ? 5.9f : 0.7f;
    const float hornAcc = timeCoef (fast ? 600.0f : 900.0f, sampleRate);   // horn spins up quickly
    const float drumAcc = timeCoef (fast ? 3500.0f : 5000.0f, sampleRate); // heavy drum is slow
    const float bal = p (pBalance), drive = p (pDrive), width = p (pWidth), m = p (pMix);
    const float hornG = 0.5f + bal, drumG = 1.5f - bal;
    const float msToS = 0.001f * (float) sampleRate;
    const float driveGain = 1.0f + drive * 6.0f, driveNorm = 1.0f / softClip (driveGain);

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        hornRate = hornTarget + hornAcc * (hornRate - hornTarget);
        drumRate = drumTarget + drumAcc * (drumRate - drumTarget);
        hornPhase += hornRate / (float) sampleRate;
        drumPhase += drumRate / (float) sampleRate;
        if (hornPhase >= 1.0f) hornPhase -= 1.0f;
        if (drumPhase >= 1.0f) drumPhase -= 1.0f;

        const float dryL = l[i], dryR = r[i];
        float x = 0.5f * (dryL + dryR);
        x = softClip (x * driveGain) * driveNorm;
        const float low = xoverB.process (xoverA.process (x));
        const float high = x - low;

        hornLine.push (high);
        const float hs = std::sin (kTwoPi * hornPhase);
        const float hc = std::cos (kTwoPi * hornPhase);
        const float hornL = hornLine.readCubic (2.0f + (1.2f + 0.8f * hs) * msToS) * (1.0f - 0.35f * (0.5f - 0.5f * hs));
        const float hornR = hornLine.readCubic (2.0f + (1.2f + 0.8f * hc * width) * msToS) * (1.0f - 0.35f * (0.5f - 0.5f * hc * width));
        const float ds = std::sin (kTwoPi * drumPhase), dc = std::cos (kTwoPi * drumPhase);
        const float drumL = low * (1.0f - 0.22f * (0.5f - 0.5f * ds));
        const float drumR = low * (1.0f - 0.22f * (0.5f - 0.5f * dc * width));

        const float outL = hornL * hornG + drumL * drumG;
        const float outR = hornR * hornG + drumR * drumG;
        l[i] = dryL * (1.0f - m) + outL * m;
        r[i] = dryR * (1.0f - m) + outR * m;
    }
}

// ===========================================================================
// IR reverb / delay (stereo convolution)
// ===========================================================================
IrFxBlock::IrFxBlock (juce::String type, juce::String displayName, juce::Colour c)
    : Block (std::move (type), std::move (displayName), c)
{
    addParam ("mix", "Mix", 0.0f, 1.0f, 0.3f);
    addParam ("predelay", "Pre-Delay", 0.0f, 200.0f, 0.0f, " ms", 40.0f);
    addParam ("lowcut", "Low Cut", 20.0f, 1000.0f, 120.0f, " Hz", 200.0f);
    addParam ("highcut", "High Cut", 1000.0f, 20000.0f, 12000.0f, " Hz", 6000.0f);
    addParam ("level", "Level", -24.0f, 12.0f, 0.0f, " dB");
}

void IrFxBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    conv.prepare ({ spec.sampleRate, spec.maximumBlockSize, 2 });
    wet.setSize (2, (int) spec.maximumBlockSize, false, true, false);
    for (auto& d : pre) d.allocate ((int) (0.21 * spec.sampleRate) + 16);
    mix.reset (spec.sampleRate, 0.03);
    level.reset (spec.sampleRate, 0.03);
    mix.setCurrentAndTargetValue (p (pMix));
    level.setCurrentAndTargetValue (dbToGain (p (pLevel)));
    reset();
}

void IrFxBlock::reset()
{
    conv.reset();
    for (auto& d : pre) d.clear();
    for (auto& f : lowCut) f.reset();
    for (auto& f : highCut) f.reset();
}

void IrFxBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    if (! hasIR.load (std::memory_order_acquire))
        return; // nothing loaded: pass through

    const float preSamples = p (pPredelay) * 0.001f * (float) sampleRate;
    for (int ch = 0; ch < 2; ++ch)
    {
        lowCut[(size_t) ch].setCutoff (p (pLowCut), sampleRate);
        highCut[(size_t) ch].setCutoff (juce::jmin (p (pHighCut), (float) sampleRate * 0.45f), sampleRate);
        auto* in = buffer.getReadPointer (ch);
        auto* w = wet.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
        {
            pre[(size_t) ch].push (in[i]);
            w[i] = preSamples < 1.0f ? in[i] : pre[(size_t) ch].readLinear (preSamples);
        }
    }

    float* chans[] = { wet.getWritePointer (0), wet.getWritePointer (1) };
    juce::dsp::AudioBlock<float> block (chans, 2, (size_t) numSamples);
    conv.process (juce::dsp::ProcessContextReplacing<float> (block));

    mix.setTargetValue (p (pMix));
    level.setTargetValue (dbToGain (p (pLevel)));
    for (int i = 0; i < numSamples; ++i)
    {
        const float mm = mix.getNextValue() * level.getNextValue();
        for (int ch = 0; ch < 2; ++ch)
        {
            const float w = highCut[(size_t) ch].process (lowCut[(size_t) ch].process (wet.getSample (ch, i)));
            buffer.setSample (ch, i, buffer.getSample (ch, i) + w * mm);
        }
    }
}

bool IrFxBlock::loadFile (const juce::File& file, juce::String& error)
{
    if (! file.existsAsFile())
    {
        error = "File not found";
        return false;
    }
    conv.loadImpulseResponse (file, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no,
                              0, juce::dsp::Convolution::Normalise::yes);
    hasIR.store (true, std::memory_order_release);
    const juce::ScopedLock sl (fileLock);
    irFile = file;
    return true;
}

void IrFxBlock::clearFile()
{
    hasIR.store (false);
    const juce::ScopedLock sl (fileLock);
    irFile = juce::File();
}

juce::File IrFxBlock::getLoadedFile() const
{
    const juce::ScopedLock sl (fileLock);
    return irFile;
}

juce::String IrFxBlock::getStatusText() const
{
    const juce::ScopedLock sl (fileLock);
    return irFile == juce::File() ? juce::String ("No IR - pick a reverb / delay IR from TONE3000 or your library")
                                  : irFile.getFileNameWithoutExtension();
}

} // namespace vfx
