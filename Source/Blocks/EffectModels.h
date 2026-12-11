#pragma once

#include "Block.h"

namespace vfx
{

// A built-in model of an effect: a named voicing of one block type (parameter values plus
// internal mode switches). Models of a category may use different block types - choosing
// "Graphic EQ" while a Parametric EQ is selected replaces the block in the same slot.
struct EffectModel
{
    juce::String name, typeId, category, info;
    std::vector<std::pair<juce::String, float>> values; // param id -> value; others = defaults
};

const std::vector<EffectModel>& getEffectModels();
std::vector<const EffectModel*> getModelsForCategory (const juce::String& category);
const EffectModel* getDefaultModel (const juce::String& typeId); // nullptr for file-based blocks
const EffectModel* findModel (const juce::String& category, const juce::String& name);

// Resets the block's params to defaults, applies the model's values and sets block.modelName.
void applyModelParams (Block& block, const EffectModel& model);

} // namespace vfx
