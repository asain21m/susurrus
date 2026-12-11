#pragma once

#include "Block.h"
#include "../Dsp/DspUtils.h"
#include "../Dsp/FdnReverb.h"

#include <array>

namespace vfx
{

using IIRFilter = juce::dsp::IIR::Filter<float>;
using IIRCoeffs = juce::dsp::IIR::Coefficients<float>;
using IIRArray = juce::dsp::IIR::ArrayCoefficients<float>;

// ---------------------------------------------------------------------------
class CabBlock : public Block
{
public:
    CabBlock();
    bool acceptsFiles() const override { return true; }
    juce::String getFileWildcard() const override { return "*.wav;*.aif;*.aiff"; }
    bool loadFile (const juce::File& file, juce::String& error) override;
    juce::File getLoadedFile() const override;
    void clearFile() override;
    juce::String getStatusText() const override;

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pLevel, pLowCut, pHighCut, pSim };
    juce::dsp::Convolution conv { juce::dsp::Convolution::NonUniform { 512 } };
    std::array<IIRFilter, 5> simFilters; // stock cab sim, used when no IR is loaded
    std::array<IIRCoeffs::Ptr, 5> simC;
    std::atomic<bool> hasIR { false };
    mutable juce::CriticalSection fileLock;
    juce::File irFile;
    std::vector<float> mono;
    std::array<IIRFilter, 2> lowCut, highCut;
    IIRCoeffs::Ptr lowCutC, highCutC;
    float lastLow = -1.0f, lastHigh = -1.0f;
    juce::SmoothedValue<float> level;
};

// ---------------------------------------------------------------------------
class GateBlock : public Block
{
public:
    GateBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pThreshold, pRelease, pHold };
    float env = 0.0f, gain = 0.0f;
    int holdCounter = 0;
    bool open = false;
};

// ---------------------------------------------------------------------------
class CompressorBlock : public Block
{
public:
    CompressorBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pThreshold, pRatio, pAttack, pRelease, pMakeup, pMix, pMode }; // mode: 0 VCA, 1 optical
    float env = 0.0f;
    juce::SmoothedValue<float> makeup, mix;
};

// ---------------------------------------------------------------------------
class EqBlock : public Block
{
public:
    EqBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pLowCut, pLow, pLowMidFreq, pLowMid, pHighMidFreq, pHighMid, pHigh, pHighCut, pLevel };
    static constexpr int numBands = 6;
    void updateCoefficients (bool force);
    std::array<std::array<IIRFilter, numBands>, 2> filters;
    std::array<IIRCoeffs::Ptr, numBands> coeffs;
    std::array<float, 9> last {};
    juce::SmoothedValue<float> level;
};

// ---------------------------------------------------------------------------
class GraphicEqBlock : public Block
{
public:
    GraphicEqBlock();
    static constexpr int numBands = 7;

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    std::array<std::array<IIRFilter, numBands>, 2> filters;
    std::array<IIRCoeffs::Ptr, numBands> coeffs;
    std::array<float, numBands> last {};
    juce::SmoothedValue<float> level;
};

// ---------------------------------------------------------------------------
class DelayBlock : public Block
{
public:
    DelayBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pTime, pFeedback, pMix, pTone, pLowCut, pMod, pPingPong, pAnalog };
    std::array<dsp::DelayBuffer, 2> lines;
    std::array<dsp::OnePoleLP, 2> toneLP;
    std::array<dsp::OnePoleHP, 2> lowCutHP;
    juce::SmoothedValue<float> timeSamples, mix, feedback;
    float lfoPhase = 0.0f;
};

// ---------------------------------------------------------------------------
class ReverbBlock : public Block
{
public:
    ReverbBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pMix, pDecay, pSize, pPredelay, pDamping, pLowCut, pMod, pDiffusion, pShimmer };
    dsp::FdnReverb reverb;
    juce::AudioBuffer<float> wet, input;
    std::array<dsp::DelayBuffer, 2> wetHistory;
    std::array<dsp::PitchShifter, 2> shifters;
    std::array<dsp::OnePoleLP, 2> shimmerLP;
    juce::SmoothedValue<float> shimmer;
    juce::SmoothedValue<float> mix;
    std::array<float, 8> last {};
};

// ---------------------------------------------------------------------------
class ChorusBlock : public Block
{
public:
    ChorusBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pRate, pDepth, pDelay, pMix, pWidth, pMode }; // mode: 0 chorus, 1 tri-chorus, 2 vibrato
    std::array<dsp::DelayBuffer, 2> lines;
    float phase = 0.0f;
    juce::SmoothedValue<float> mix;
};

// ---------------------------------------------------------------------------
class BoostBlock : public Block
{
public:
    BoostBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pGain, pTight };
    juce::SmoothedValue<float> gain;
    std::array<IIRFilter, 2> hp;
    IIRCoeffs::Ptr hpC;
    float lastTight = -1.0f;
};

// ---------------------------------------------------------------------------
// Stock overdrive / distortion / fuzz (mode set by the model).
class DriveBlock : public Block
{
public:
    DriveBlock (juce::String type = "drive", juce::String displayName = "Drive", juce::Colour c = juce::Colour (0xff3fa35f));

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pDrive, pTone, pLevel, pMix, pMode }; // mode: 0 tube, 1 transparent, 2 fuzz, 3 distortion
    std::array<dsp::OnePoleHP, 2> preHP;
    std::array<dsp::OnePoleLP, 2> preLP, toneA, toneB;
    std::array<dsp::OnePoleHP, 2> dcBlock;
    juce::AudioBuffer<float> dryBuf;
    juce::SmoothedValue<float> level, mix;
};

// ---------------------------------------------------------------------------
class FlangerBlock : public Block
{
public:
    FlangerBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pRate, pDepth, pManual, pFeedback, pMix, pMode }; // mode: 0 jet, 1 thru-zero (tape)
    std::array<dsp::DelayBuffer, 2> lines, dryLines;
    std::array<float, 2> fbState {};
    float phase = 0.0f;
    juce::SmoothedValue<float> manual;
};

// ---------------------------------------------------------------------------
class PhaserBlock : public Block
{
public:
    PhaserBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pRate, pDepth, pFeedback, pStages, pMix };
    static constexpr int maxStages = 12;
    std::array<std::array<float, maxStages>, 2> apState {};
    std::array<float, 2> fbState {}, coef {};
    float phase = 0.0f;
};

// ---------------------------------------------------------------------------
class TremoloBlock : public Block
{
public:
    TremoloBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pRate, pDepth, pShape, pMix, pMode }; // mode: 0 optical, 1 bias, 2 harmonic
    std::array<dsp::OnePoleLP, 2> split;
    float phase = 0.0f, cell = 1.0f;
};

// ---------------------------------------------------------------------------
// Archetype-style pitch module: transposes the whole guitar (tune down / up without retuning) or adds
// a harmony / octave. Time-domain shifter: a read head runs through a short delay line at the shifted
// speed; when it reaches the end of its range a second head takes over, started at the position
// where the waveform matches best (cross-correlation, like WSOLA), and the two crossfade. Matching
// the phase is what keeps chords and low notes clean. Latency ~10-20 ms.
class PitchBlock : public Block
{
public:
    PitchBlock();
    // Clean chords (default): wider splice search and correlation window, cleaner low chords,
    // ~15 ms more delay while shifting. Off: the short low-latency window. Any thread.
    void setCleanChords (bool shouldBeClean) noexcept { cleanChords.store (shouldBeClean); }

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pSemis, pFine, pMix, pLevel };
    float bestSpliceDelay (float from, float to, float current) const;
    void applyWindow (bool clean);
    std::atomic<bool> cleanChords { true };
    bool windowClean = true;

    std::array<dsp::DelayBuffer, 2> lines;
    dsp::DelayBuffer monoLine;        // for the splice search
    float headA = 0.0f, headB = 0.0f; // read delays in samples
    int fadePos = -1, fadeLen = 256;  // crossfade A -> B in progress when fadePos >= 0
    float dMin = 240.0f, range = 1440.0f, search = 720.0f;
    int corrLen = 160;
    juce::SmoothedValue<float> ratio, active, mix, level;
};

// ---------------------------------------------------------------------------
class RotaryBlock : public Block
{
public:
    RotaryBlock();

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pFast, pBalance, pDrive, pWidth, pMix };
    dsp::OnePoleLP xoverA, xoverB;
    dsp::DelayBuffer hornLine;
    float hornPhase = 0.0f, drumPhase = 0.0f, hornRate = 0.8f, drumRate = 0.7f;
};

// ---------------------------------------------------------------------------
// Stereo convolution for reverb / delay impulse responses (TONE3000 "space" IRs).
class IrFxBlock : public Block
{
public:
    IrFxBlock (juce::String type, juce::String displayName, juce::Colour c);
    bool acceptsFiles() const override { return true; }
    juce::String getFileWildcard() const override { return "*.wav;*.aif;*.aiff"; }
    bool loadFile (const juce::File& file, juce::String& error) override;
    juce::File getLoadedFile() const override;
    void clearFile() override;
    juce::String getStatusText() const override;

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum { pMix, pPredelay, pLowCut, pHighCut, pLevel };
    juce::dsp::Convolution conv { juce::dsp::Convolution::NonUniform { 512 } };
    std::atomic<bool> hasIR { false };
    mutable juce::CriticalSection fileLock;
    juce::File irFile;
    juce::AudioBuffer<float> wet;
    std::array<dsp::DelayBuffer, 2> pre;
    std::array<dsp::OnePoleHP, 2> lowCut;
    std::array<dsp::OnePoleLP, 2> highCut;
    juce::SmoothedValue<float> mix, level;
};

} // namespace vfx
