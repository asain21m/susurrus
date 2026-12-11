#pragma once

#include "Block.h"
#include "../Dsp/DspUtils.h"
#include "../Nam/ModelProfile.h"

namespace nam { class DSP; }

namespace vfx
{

// Neural Amp Modeler block: loads .nam captures from TONE3000 (amps, pedals, mod/delay pedals, outboard).
class NamBlock : public Block
{
public:
    enum Kind { Amp, Pedal, Mod, Delay, Eq, Dyn, Dist };

    explicit NamBlock (Kind kind);
    ~NamBlock() override;

    bool acceptsFiles() const override { return true; }
    juce::String getFileWildcard() const override { return "*.nam"; }
    bool loadFile (const juce::File& file, juce::String& error) override;
    juce::File getLoadedFile() const override;
    void clearFile() override;
    juce::String getStatusText() const override;
    juce::String getDetailsText() const override;
    juce::String getWarningText() const override;

    // What the analyser found for the loaded model (level, cab, effects) + the user's overrides.
    ModelProfile getProfile() const;
    // Saves manual corrections for the loaded model (kept per model, by file hash) and applies them.
    void setOverrides (const ModelOverrides& ov);
    static constexpr float normaliseTargetDb = -18.0f;

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    enum ParamIndex { pInput, pBass, pMid, pTreble, pPresence, pOutput, pGate, pNormalize };

    void updateToneStack();

    mutable juce::SpinLock modelLock;
    std::unique_ptr<nam::DSP> model;     // guarded by modelLock
    std::atomic<float> normDb { 0.0f };  // gain that levels the model (analysis + trim)
    std::atomic<bool> hasNorm { false };
    double modelSampleRate = -1.0;       // guarded by modelLock

    mutable juce::CriticalSection infoLock;
    juce::File loadedFile;
    juce::String modelInfo;
    ModelProfile profile; // guarded by infoLock

    std::vector<float> monoIn, monoOut;
    float gateEnv = 0.0f, gateGain = 1.0f;
    bool gateOpen = true;
    juce::SmoothedValue<float> inGain, outGain;

    using Filter = juce::dsp::IIR::Filter<float>;
    using Coeffs = juce::dsp::IIR::Coefficients<float>;
    Filter bassF, midF, trebleF, presenceF;
    Coeffs::Ptr bassC, midC, trebleC, presenceC;
    float lastBass = 1000.0f, lastMid = 1000.0f, lastTreble = 1000.0f, lastPresence = 1000.0f;
};

} // namespace vfx
