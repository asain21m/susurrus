#include "PedalBlock.h"

namespace vfx::pedals
{

ParamDef knob (juce::String id, juce::String name, float defV)
{
    ParamDef p;
    p.id = std::move (id); p.name = std::move (name); p.defV = defV;
    return p;
}

ParamDef range (juce::String id, juce::String name, float minV, float maxV, float defV, juce::String suffix, float centre)
{
    ParamDef p;
    p.id = std::move (id); p.name = std::move (name);
    p.minV = minV; p.maxV = maxV; p.defV = defV; p.suffix = std::move (suffix); p.centre = centre;
    return p;
}

ParamDef choice (juce::String id, juce::String name, juce::StringArray choices, int defIndex)
{
    ParamDef p;
    p.id = std::move (id); p.name = std::move (name);
    p.minV = 0; p.maxV = (float) juce::jmax (1, choices.size() - 1); p.defV = (float) defIndex; p.step = 1;
    p.choices = std::move (choices);
    return p;
}

ParamDef toggle (juce::String id, juce::String name, bool defV)
{
    ParamDef p;
    p.id = std::move (id); p.name = std::move (name);
    p.minV = 0; p.maxV = 1; p.defV = defV ? 1.0f : 0.0f; p.toggle = true;
    return p;
}

const std::vector<PedalDef>& getPedals()
{
    static const std::vector<PedalDef> all = []
    {
        std::vector<PedalDef> v;
        addReverbPedals (v);
        addDelayPedals (v);
        addModPedals (v);
        addDrivePedals (v);
        return v;
    }();
    return all;
}

const PedalDef* findPedal (const juce::String& typeId)
{
    if (! typeId.startsWith ("p_"))
        return nullptr;
    for (auto& d : getPedals())
        if (d.typeId == typeId)
            return &d;
    return nullptr;
}

BlockPtr createPedal (const juce::String& typeId)
{
    if (auto* d = findPedal (typeId))
        return std::make_shared<PedalBlock> (*d);
    return nullptr;
}

// ---------------------------------------------------------------------------
PedalBlock::PedalBlock (const PedalDef& d)
    : Block (d.typeId, d.name, d.colour), def (d)
{
    for (auto& p : d.params)
    {
        BlockParam* prm;
        if (p.toggle)
            prm = &addToggle (p.id, p.name, p.defV > 0.5f);
        else
            prm = &addParam (p.id, p.name, p.minV, p.maxV, p.defV, p.suffix, p.centre);
        prm->step = p.step;
        prm->choices = p.choices;
        prm->hidden = p.hidden;
        if (p.id == d.tailsParam)
            tailsIndex = (int) params.size() - 1;
    }
    values.resize (params.size());
    engine = d.make();
}

bool PedalBlock::keepsTails() const
{
    return tailsIndex >= 0 && p (tailsIndex) > 0.5f;
}

void PedalBlock::prepare (const juce::dsp::ProcessSpec& spec)
{
    engine->prepare (spec.sampleRate, (int) spec.maximumBlockSize);
}

void PedalBlock::reset()
{
    if (! keepsTails())
        engine->reset();
}

void PedalBlock::process (juce::AudioBuffer<float>& buffer, int numSamples)
{
    run (buffer, numSamples, false);
}

void PedalBlock::processTails (juce::AudioBuffer<float>& buffer, int numSamples)
{
    run (buffer, numSamples, true);
}

void PedalBlock::run (juce::AudioBuffer<float>& buffer, int numSamples, bool tails)
{
    for (size_t i = 0; i < values.size(); ++i)
        values[i] = params[i]->get();
    PedalContext ctx;
    ctx.sampleRate = sampleRate;
    ctx.bpm = transport.bpm;
    ctx.ppq = transport.ppq;
    ctx.playing = transport.playing;
    ctx.tails = tails;
    engine->process (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples, values.data(), ctx);
}

} // namespace vfx::pedals
