#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Art-nouveau plant ornaments drawn in code: vines with leaves, tendrils and small flowers.
// Used tone-on-tone in the interface and as thin painted decals on pedal enclosures.
namespace vfx::ui::ornaments
{
struct Inks
{
    juce::Colour stem, leaf, flower, centre;
    Inks withAlpha (float a) const { return { stem.withMultipliedAlpha (a), leaf.withMultipliedAlpha (a), flower.withMultipliedAlpha (a), centre.withMultipliedAlpha (a) }; }
};

// sage leaves, rust / cream flowers - for the UI
Inks uiInks();
// one colour family derived from a pedal's body, so the pedal keeps its own shade
Inks decalInks (juce::Colour body, juce::Colour ink);

// One vine spray from start, heading `angle` (radians), curling at the end. curl > 0 curls clockwise.
void spray (juce::Graphics& g, juce::Point<float> start, float angle, float length, float curl, float scale,
            const Inks& inks, int seed, bool flowerAtEnd = true);

// Corner flourish: two sprays running along both edges of the corner, curling inward.
// corner: 0 top-left, 1 top-right, 2 bottom-right, 3 bottom-left
void cornerFlourish (juce::Graphics& g, juce::Rectangle<float> r, int corner, float size, const Inks& inks, int seed);

// Horizontal vine band: a wavy stem with leaves and flowers in the troughs.
void vineBand (juce::Graphics& g, juce::Rectangle<float> r, const Inks& inks, int seed);

// A living branch: a meandering, tapering stem from start along angle, leaves that shrink towards
// the tip, side sprays, a few flowers on short stalks and a curled tendril at the end.
void branch (juce::Graphics& g, juce::Point<float> start, float angle, float length, float scale, const Inks& inks, int seed);

// A bouquet rising from base: three to five branches fanned around `angle`, a flower in the middle.
void bouquet (juce::Graphics& g, juce::Point<float> base, float angle, float size, const Inks& inks, int seed);

// Seamless tone-on-tone damask tile (cached per colour / scale) for large backgrounds.
juce::Image damaskTile (juce::Colour base, float dpi);
void fillDamask (juce::Graphics& g, juce::Rectangle<int> area, juce::Colour base);
} // namespace vfx::ui::ornaments
