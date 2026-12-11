#pragma once

#include "../Blocks/Block.h"
#include "../UI/PedalFace.h"

// Pedal models: each pedal is its own block type with the controls of the real unit, its own
// DSP engine and its own face. Pedals show up as models of their category (model selector);
// they are not listed in the "Add block" menu.
namespace vfx::pedals
{

struct PedalContext
{
    double sampleRate = 48000.0, bpm = 120.0, ppq = 0.0;
    bool playing = false;
    bool tails = false; // bypassed with trails on: feed silence, keep the dry, let the wet ring out
};

class PedalEngine
{
public:
    virtual ~PedalEngine() = default;
    virtual void prepare (double sampleRate, int maxBlock) = 0;
    virtual void reset() {}
    // In place, stereo. v = current parameter values in the pedal's declaration order.
    virtual void process (float* L, float* R, int n, const float* v, const PedalContext& ctx) = 0;
};

struct ParamDef
{
    juce::String id, name;
    float minV = 0, maxV = 1, defV = 0.5f;
    juce::String suffix;
    float centre = -1.0f, step = 0.0f;
    bool toggle = false, hidden = false;
    juce::StringArray choices;
};

// helpers for declaring params
ParamDef knob (juce::String id, juce::String name, float defV = 0.5f);
ParamDef range (juce::String id, juce::String name, float minV, float maxV, float defV, juce::String suffix = {}, float centre = -1.0f);
ParamDef choice (juce::String id, juce::String name, juce::StringArray choices, int defIndex = 0);
ParamDef toggle (juce::String id, juce::String name, bool defV = false);

struct PedalDef
{
    juce::String typeId, name, category, info;
    juce::Colour colour;
    std::vector<ParamDef> params;
    std::function<std::unique_ptr<PedalEngine>()> make;
    std::function<ui::FaceSpec()> face;
    std::vector<std::pair<juce::String, float>> preset; // values applied by the model (others = defaults)
    juce::String tailsParam; // id of a toggle that keeps trails when bypassed ("" = none)
};

const std::vector<PedalDef>& getPedals();
const PedalDef* findPedal (const juce::String& typeId);
BlockPtr createPedal (const juce::String& typeId); // nullptr if typeId is not a pedal

// registration (one per source file)
void addReverbPedals (std::vector<PedalDef>&);
void addDelayPedals (std::vector<PedalDef>&);
void addModPedals (std::vector<PedalDef>&);
void addDrivePedals (std::vector<PedalDef>&);

class PedalBlock : public Block
{
public:
    explicit PedalBlock (const PedalDef& d);
    const PedalDef& def;

    bool keepsTails() const override;
    void processTails (juce::AudioBuffer<float>& buffer, int numSamples) override;

protected:
    void prepare (const juce::dsp::ProcessSpec& spec) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buffer, int numSamples) override;

private:
    void run (juce::AudioBuffer<float>& buffer, int numSamples, bool tails);
    std::unique_ptr<PedalEngine> engine;
    std::vector<float> values;
    int tailsIndex = -1;
};

} // namespace vfx::pedals
