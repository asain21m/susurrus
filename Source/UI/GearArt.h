#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Vector illustrations of amps and cabs for the chain strip and the model list. The look (tolex,
// grille, panel) is picked from the capture / IR name, so a "Twin" looks like a blackface combo,
// a "JCM" like a British head, and so on.
namespace vfx::ui
{

enum class AmpLook { blackface, tweed, british, orange, vox, modern, boutique };
AmpLook ampLookFor (const juce::String& name);

// Combo / head illustration fitted into area. active=false draws it dimmed (bypassed);
// empty=true draws a dashed outline placeholder (no capture loaded).
// knobNorms: 0..1 positions of the panel knobs (in ampKnobParams() order) to draw them live;
// nullptr draws them at rest as part of the picture.
void paintAmp (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& name, bool active, bool empty,
               const std::vector<float>* knobNorms = nullptr);

// The amp's panel knobs: parameter ids (gain, bass, mid, treble, presence, master) and where
// each knob lands when the amp is painted into area.
struct AmpKnobSpot { juce::String param; juce::Point<float> centre; float radius; };
const juce::StringArray& ampKnobParams();
std::vector<AmpKnobSpot> ampKnobSpots (juce::Rectangle<float> area, const juce::String& name);
// The power / standby switches with the pilot jewel (param empty): clicking them turns the amp on / off.
AmpKnobSpot ampPowerSpot (juce::Rectangle<float> area, const juce::String& name);
void paintCab (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& name, bool active, bool empty);

} // namespace vfx::ui
