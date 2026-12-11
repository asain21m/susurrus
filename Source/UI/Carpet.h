#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Pedalboard rug drawn in code (no bitmap asset): a Persian-style medallion rug in the Susurrus
// palette - terracotta field, dark brown borders, cream and taupe ornaments - with pile grain,
// fibre streaks and a soft spotlight so the gear on top stays the brightest thing.
namespace vfx::ui
{

enum class CarpetStyle
{
    medallion, // inspector stage: borders, corner spandrels and a central medallion
    runner     // chain strip: a long runner with repeated guls between two borders
};

// Rendered once per size / scale and cached. size in logical pixels; dpi = physical pixel scale.
juce::Image carpetImage (CarpetStyle style, int width, int height, float dpi);

// Backdrop for amps and cabs: a plain brown studio backdrop with a faint vine damask and a
// darker floor band from floorFrac down, under a warm light. Cached like the rugs.
juce::Image wallImage (int width, int height, float dpi, float floorFrac);

} // namespace vfx::ui
