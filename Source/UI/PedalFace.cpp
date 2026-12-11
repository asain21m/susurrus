#include "PedalFace.h"
#include "Carpet.h"
#include "Ornaments.h"
#include "LookAndFeel.h"
#include "../Chain.h"
#include "../Pedals/PedalBlock.h"

#include <map>

namespace vfx::ui
{

namespace
{
const juce::Colour ink   { 0xff1b140f };
const juce::Colour cream { 0xffefe2bd };
constexpr float facePad = 22.0f; // room around the body for jacks and the shadow

juce::Colour hex (juce::uint32 argb) { return juce::Colour (argb); }

juce::Font faceFont (float size, bool heavy)
{
    juce::Font f (juce::FontOptions (heavy ? "Arial Black" : "Arial", size, heavy ? juce::Font::plain : juce::Font::bold));
    return f.withExtraKerningFactor (heavy ? 0.05f : 0.03f);
}

float textWidth (const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth (f, s); }

// Text centred on c (or starting at c when left), shrunk to fit maxWidth.
void drawText (juce::Graphics& g, const juce::String& s, juce::Point<float> c, float size, juce::Colour col,
               bool heavy, float maxWidth = 0, bool left = false)
{
    auto f = faceFont (size, heavy);
    if (maxWidth > 0)
        while (size > 4.5f && textWidth (f, s) > maxWidth)
            f = faceFont (size -= 0.5f, heavy);
    g.setFont (f);
    const float w = textWidth (f, s) + 6.0f;
    const juce::Rectangle<float> r (left ? c.x : c.x - w * 0.5f, c.y - size, w, size * 2.0f);
    const auto just = left ? juce::Justification::centredLeft : juce::Justification::centred;
    if (size < 10.0f && col.getAlpha() > 100)
    {
        // small print: a soft contrasting edge keeps it crisp on any paint
        const bool light = col.getPerceivedBrightness() > 0.5f;
        g.setColour ((light ? juce::Colours::black : juce::Colours::white).withAlpha (light ? 0.45f : 0.3f));
        g.drawText (s, r.translated (0.0f, light ? 0.55f : -0.45f), just, false);
    }
    g.setColour (col);
    g.drawText (s, r, just, false);
}

juce::Point<float> polar (juce::Point<float> c, float r, float degrees)
{
    const float a = juce::degreesToRadians (degrees);
    return { c.x + r * std::sin (a), c.y - r * std::cos (a) };
}

void softShadow (juce::Graphics& g, const juce::Path& p, float radius, juce::Point<int> offset, float alpha)
{
    juce::DropShadow (juce::Colours::black.withAlpha (alpha), (int) radius, offset).drawForPath (g, p);
}

juce::ColourGradient vertical (juce::Colour top, juce::Colour bottom, juce::Rectangle<float> r)
{
    return juce::ColourGradient (top, r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false);
}

// Enclosure / panel: die-cast box - a sliver of side wall, key light from the top left,
// a rounded bevel along the rim and a fine finish texture.
void bodyShape (juce::Graphics& g, juce::Rectangle<float> r, float corner, juce::Colour c, Finish finish, bool shadow)
{
    juce::Path p;
    p.addRoundedRectangle (r, corner);
    const bool shiny = finish == Finish::metal || finish == Finish::gold;
    if (shadow)
    {
        softShadow (g, p, 24, { 0, 12 }, 0.55f);
        softShadow (g, p, 5, { 0, 3 }, 0.75f);
        // side wall seen under the front edge
        juce::Path side;
        side.addRoundedRectangle (r.translated (0.0f, 2.4f), corner);
        g.setGradientFill (juce::ColourGradient (c.darker (0.5f), 0, r.getBottom() - 6.0f, c.darker (1.4f), 0, r.getBottom() + 2.4f, false));
        g.fillPath (side);
    }
    const float lift = shiny ? 0.22f : 0.1f;
    auto grad = vertical (c.brighter (lift), c.darker (0.25f), r);
    grad.addColour (0.45, c);
    if (shiny)
    {
        grad.addColour (0.2, c.brighter (0.35f));
        grad.addColour (0.62, c.darker (0.12f));
        grad.addColour (0.8, c.brighter (0.08f));
    }
    g.setGradientFill (grad);
    g.fillPath (p);

    g.saveState();
    g.reduceClipRegion (p);
    // key light
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (shiny ? 0.2f : 0.14f), r.getX() + r.getWidth() * 0.22f, r.getY() + r.getHeight() * 0.1f,
                                             juce::Colours::white.withAlpha (0.0f), r.getX() + r.getWidth() * 0.95f, r.getY() + r.getHeight() * 0.62f, true));
    g.fillRect (r);
    juce::Random rnd (7);
    if (shiny) // brushed lines
    {
        for (float y = r.getY(); y < r.getBottom(); y += 1.6f)
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.035f));
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        }
    }
    else // paint grain (textured finish: coarse wrinkle paint)
    {
        const bool wrinkle = finish == Finish::textured;
        const int n = (int) (r.getWidth() * r.getHeight() * (wrinkle ? 0.3f : 0.12f));
        const float sz = wrinkle ? 0.9f : 0.6f, a = wrinkle ? 0.07f : 0.035f;
        for (int i = 0; i < n; ++i)
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (a));
            g.fillRect (r.getX() + rnd.nextFloat() * r.getWidth(), r.getY() + rnd.nextFloat() * r.getHeight(), sz, sz);
        }
    }
    g.restoreState();

    // rounded die-cast edge: light falls on the top rim, the bottom rim turns away
    for (int i = 0; i < 6; ++i)
    {
        const float inset = 0.6f + (float) i * 0.85f;
        const float a = 0.24f * (1.0f - (float) i / 6.0f);
        juce::Path rim;
        rim.addRoundedRectangle (r.reduced (inset), juce::jmax (1.0f, corner - inset));
        juce::ColourGradient eg (juce::Colours::white.withAlpha (a * 1.5f), 0, r.getY(), juce::Colours::black.withAlpha (a * 1.4f), 0, r.getBottom(), false);
        eg.addColour (0.12, juce::Colours::white.withAlpha (a * 0.5f));
        eg.addColour (0.5, juce::Colours::transparentBlack);
        eg.addColour (0.9, juce::Colours::black.withAlpha (a * 0.5f));
        g.setGradientFill (eg);
        g.strokePath (rim, juce::PathStrokeType (1.0f));
    }
    g.setColour (c.darker (0.9f).withAlpha (0.9f));
    g.drawRoundedRectangle (r, corner, 1.4f);
}

// Years on a pedalboard: grime in the corners, rub marks, scratches and paint chipped off the
// rim. Seeded by the pedal, so each one keeps its own wear.
void bodyWear (juce::Graphics& g, const FaceSpec& s)
{
    const juce::Rectangle<float> r (0, 0, s.width, s.height);
    juce::Path body;
    body.addRoundedRectangle (r, s.corner);
    g.saveState();
    g.reduceClipRegion (body);
    juce::Random rnd ((juce::int64) (s.key.hashCode() ^ 0x5eed1234));
    const bool light = s.body.getPerceivedBrightness() > 0.55f;
    const bool shiny = s.finish == Finish::metal || s.finish == Finish::gold;
    const juce::Colour bare (0xffcfcac0), dirt = light ? juce::Colour (0xff5a4a34) : juce::Colours::black;

    // grime collects in the corners
    for (auto c : { r.getTopLeft(), r.getTopRight(), r.getBottomLeft(), r.getBottomRight() })
    {
        g.setGradientFill (juce::ColourGradient (dirt.withAlpha (light ? 0.16f : 0.22f), c.x, c.y, dirt.withAlpha (0.0f), c.x + 38.0f, c.y, true));
        g.fillEllipse (juce::Rectangle<float> (76, 76).withCentre (c));
    }
    // blotchy dirt
    for (int i = 0; i < 16; ++i)
    {
        const juce::Point<float> c (rnd.nextFloat() * s.width, rnd.nextFloat() * s.height);
        const float rad = 6.0f + rnd.nextFloat() * 22.0f;
        g.setGradientFill (juce::ColourGradient (dirt.withAlpha (0.03f + rnd.nextFloat() * (light ? 0.05f : 0.04f)), c.x, c.y, dirt.withAlpha (0.0f), c.x + rad, c.y, true));
        g.fillEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c));
    }
    // rub marks (boots, cables): matte streaks in the lower half
    for (int i = 0; i < 6; ++i)
    {
        const juce::Point<float> c (rnd.nextFloat() * s.width, s.height * (0.45f + rnd.nextFloat() * 0.55f));
        juce::Path e;
        const float w = 8.0f + rnd.nextFloat() * 16.0f, h = 1.5f + rnd.nextFloat() * 3.0f;
        e.addEllipse (-w, -h, w * 2, h * 2);
        g.setColour ((light ? juce::Colours::black : juce::Colours::white).withAlpha (0.035f + rnd.nextFloat() * 0.035f));
        g.fillPath (e, juce::AffineTransform::rotation (rnd.nextFloat() * 3.1416f).translated (c));
    }
    // scratches: a dark groove with a bright metal glint next to it
    const int scratches = shiny ? 38 : 24;
    for (int i = 0; i < scratches; ++i)
    {
        const juce::Point<float> a (rnd.nextFloat() * s.width, rnd.nextFloat() * s.height);
        const float ang = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
        const float len = 3.0f + std::pow (rnd.nextFloat(), 2.0f) * 30.0f;
        const juce::Point<float> b (a.x + std::cos (ang) * len, a.y + std::sin (ang) * len);
        const juce::Point<float> m ((a.x + b.x) / 2 + (rnd.nextFloat() - 0.5f) * len * 0.25f, (a.y + b.y) / 2 + (rnd.nextFloat() - 0.5f) * len * 0.25f);
        juce::Path sp;
        sp.startNewSubPath (a);
        sp.quadraticTo (m, b);
        const float alpha = 0.08f + rnd.nextFloat() * 0.14f;
        g.setColour (juce::Colours::black.withAlpha (alpha * (light ? 0.9f : 0.7f)));
        g.strokePath (sp, juce::PathStrokeType (0.45f));
        g.setColour ((shiny || ! light ? bare : juce::Colours::white).withAlpha (alpha * 1.3f));
        g.strokePath (sp, juce::PathStrokeType (0.35f), juce::AffineTransform::translation (0.3f, 0.35f));
    }
    // chipped paint, mostly along the rim and at the corners
    if (! shiny)
    {
        auto chip = [&] (juce::Point<float> c, float size)
        {
            juce::Path p;
            const int n = 6 + rnd.nextInt (4);
            for (int k = 0; k < n; ++k)
            {
                const float ang = juce::MathConstants<float>::twoPi * (float) k / (float) n;
                const float rr = size * (0.5f + rnd.nextFloat() * 0.7f);
                const juce::Point<float> v (c.x + std::cos (ang) * rr, c.y + std::sin (ang) * rr * (0.6f + rnd.nextFloat() * 0.6f));
                if (k == 0) p.startNewSubPath (v); else p.lineTo (v);
            }
            p.closeSubPath();
            g.setColour (s.body.darker (0.8f).withAlpha (0.55f));
            g.fillPath (p, juce::AffineTransform::translation (0.25f, 0.35f));
            g.setColour (bare.withAlpha (0.92f));
            g.fillPath (p);
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.strokePath (p, juce::PathStrokeType (0.25f));
        };
        int placed = 0;
        for (int tries = 0; tries < 4000 && placed < 46; ++tries)
        {
            const juce::Point<float> c (rnd.nextFloat() * s.width, rnd.nextFloat() * s.height);
            const float dx = juce::jmin (c.x, s.width - c.x), dy = juce::jmin (c.y, s.height - c.y);
            const float d = juce::jmin (dx, dy);
            const bool nearCorner = dx < s.corner + 14.0f && dy < s.corner + 14.0f;
            if (d > 3.2f || (! nearCorner && rnd.nextFloat() > 0.4f))
                continue;
            chip (c, 0.5f + std::pow (rnd.nextFloat(), 3.0f) * (nearCorner ? 3.2f : 2.0f));
            ++placed;
        }
        for (int i = 0; i < 9; ++i) // knocks on the face
            chip ({ rnd.nextFloat() * s.width, rnd.nextFloat() * s.height }, 0.35f + rnd.nextFloat() * 0.8f);
    }
    g.restoreState();
}

void insetPanel (juce::Graphics& g, const FPanel& pnl)
{
    juce::Path p;
    p.addRoundedRectangle (pnl.r, pnl.corner);
    g.setGradientFill (vertical (pnl.colour.darker (0.15f), pnl.colour.brighter (0.06f), pnl.r));
    g.fillPath (p);
    if (pnl.inset)
    {
        g.saveState();
        g.reduceClipRegion (p);
        softShadow (g, [&] { juce::Path o; o.addRectangle (pnl.r.expanded (20)); o.addRoundedRectangle (pnl.r, pnl.corner); o.setUsingNonZeroWinding (false); return o; }(),
                    6, { 0, 2 }, 0.55f);
        g.restoreState();
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawRoundedRectangle (pnl.r.translated (0, 0.8f), pnl.corner, 0.8f);
    }
    g.setColour (pnl.colour.darker (0.7f));
    g.drawRoundedRectangle (pnl.r, pnl.corner, 1.0f);
}

void footPlate (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour body, float padBottom)
{
    juce::Path p;
    p.addRoundedRectangle (r, 7);
    softShadow (g, p, 6, { 0, 3 }, 0.45f);
    auto grad = vertical (body.brighter (0.22f), body.darker (0.2f), r);
    grad.addColour (0.12, body.brighter (0.1f));
    g.setGradientFill (grad);
    g.fillPath (p);
    g.setColour (juce::Colours::white.withAlpha (0.4f));
    g.drawLine (r.getX() + 8, r.getY() + 1.5f, r.getRight() - 8, r.getY() + 1.5f, 1.0f);
    g.setColour (body.darker (0.8f));
    g.drawRoundedRectangle (r, 7, 1.4f);
    // hinge groove
    g.setColour (body.darker (0.5f).withAlpha (0.6f));
    g.drawLine (r.getX() + 6, r.getY() + 10, r.getRight() - 6, r.getY() + 10, 1.0f);

    // rubber pad
    const juce::Rectangle<float> pad (r.getX() + 10, r.getBottom() - padBottom - 26, r.getWidth() - 20, 26);
    g.setGradientFill (vertical (hex (0xff2d2b29), hex (0xff151413), pad));
    g.fillRoundedRectangle (pad, 4);
    for (int s = 0; s < 5; ++s)
    {
        const float y = pad.getY() + 4.5f + (float) s * 4.4f;
        g.setColour (hex (0xff4a4744));
        g.drawLine (pad.getX() + 6, y, pad.getRight() - 6, y, 1.2f);
        g.setColour (hex (0xff0b0a0a));
        g.drawLine (pad.getX() + 6, y + 1.3f, pad.getRight() - 6, y + 1.3f, 1.0f);
    }
}

void knobBody (juce::Graphics& g, const FKnob& k, juce::Colour tickCol)
{
    const juce::Point<float> c (k.x, k.y);
    const float r = k.r;
    if (k.ticks)
        for (int i = 0; i <= 10; ++i)
        {
            const float a = -150.0f + 30.0f * (float) i;
            g.setColour (tickCol.withAlpha (0.85f));
            g.drawLine ({ polar (c, r + 3.5f, a), polar (c, r + (i % 5 ? 5.5f : 7.5f), a) }, i % 5 ? 1.0f : 1.6f);
        }

    juce::Path disc;
    disc.addEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
    softShadow (g, disc, r * 0.6f, { 0, (int) std::ceil (r * 0.22f) }, 0.65f);

    const auto bounds = juce::Rectangle<float> (r * 2, r * 2).withCentre (c);
    switch (k.style)
    {
        case KnobStyle::boss:
        case KnobStyle::black:
        case KnobStyle::skirt:
        case KnobStyle::mini:
        {
            // knurled black skirt + domed cap
            g.setGradientFill (juce::ColourGradient (hex (0xff3a3a3a), c.x, c.y - r, hex (0xff0c0c0c), c.x, c.y + r, false));
            g.fillEllipse (bounds);
            const int ridges = k.style == KnobStyle::mini ? 14 : 24;
            for (int i = 0; i < ridges; ++i)
            {
                const float a = (float) i * 360.0f / (float) ridges;
                g.setColour (hex (0xff505050).withAlpha (0.7f));
                g.drawLine ({ polar (c, r - 0.6f, a), polar (c, r * (k.style == KnobStyle::boss ? 0.72f : 0.8f), a) }, 0.9f);
            }
            g.setColour (hex (0xff050505));
            g.drawEllipse (bounds, 1.0f);
            const float cr = r * (k.style == KnobStyle::boss ? 0.66f : k.style == KnobStyle::skirt ? 0.58f : 0.74f);
            const auto cap = juce::Rectangle<float> (cr * 2, cr * 2).withCentre (c);
            juce::ColourGradient cg (hex (0xff4a4a4a), c.x - cr * 0.4f, c.y - cr * 0.6f, hex (0xff121212), c.x + cr * 0.5f, c.y + cr, true);
            g.setGradientFill (cg);
            g.fillEllipse (cap);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.3f), c.x - cr * 0.3f, c.y - cr * 0.5f,
                                                     juce::Colours::white.withAlpha (0.0f), c.x - cr * 0.3f, c.y + cr * 0.25f, true));
            g.fillEllipse (cap);
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawEllipse (cap.reduced (0.6f), 0.8f);
            if (k.style == KnobStyle::skirt) // flat metal skirt ring with numbers feel
            {
                g.setColour (hex (0xffb8b8b8).withAlpha (0.5f));
                g.drawEllipse (bounds.reduced (r * 0.14f), 0.6f);
            }
            break;
        }
        case KnobStyle::metal:
        {
            juce::ColourGradient mg (hex (0xfff2f2f2), c.x - r * 0.5f, c.y - r * 0.7f, hex (0xff6c6c6c), c.x + r * 0.6f, c.y + r, true);
            mg.addColour (0.5, hex (0xffbdbdbd));
            g.setGradientFill (mg);
            g.fillEllipse (bounds);
            for (float rr = r * 0.25f; rr < r; rr += 1.3f)
            {
                g.setColour (juce::Colours::black.withAlpha (0.05f));
                g.drawEllipse (juce::Rectangle<float> (rr * 2, rr * 2).withCentre (c), 0.5f);
            }
            g.setColour (juce::Colours::white.withAlpha (0.55f));
            g.fillEllipse (juce::Rectangle<float> (r * 0.7f, r * 0.32f).withCentre (c.translated (-r * 0.2f, -r * 0.5f)));
            g.setColour (hex (0xff3c3c3c));
            g.drawEllipse (bounds, 1.0f);
            break;
        }
        case KnobStyle::cream:
        {
            juce::ColourGradient cg (hex (0xfffaf3dc), c.x - r * 0.5f, c.y - r * 0.6f, hex (0xffb9ab86), c.x + r * 0.6f, c.y + r, true);
            g.setGradientFill (cg);
            g.fillEllipse (bounds);
            g.setColour (juce::Colours::white.withAlpha (0.4f));
            g.fillEllipse (juce::Rectangle<float> (r * 0.7f, r * 0.32f).withCentre (c.translated (-r * 0.2f, -r * 0.5f)));
            g.setColour (hex (0xff7d6f50));
            g.drawEllipse (bounds, 1.0f);
            break;
        }
        case KnobStyle::chicken:
        {
            // round base, the pointer head is drawn live
            g.setGradientFill (juce::ColourGradient (hex (0xff383838), c.x, c.y - r, hex (0xff0e0e0e), c.x, c.y + r, false));
            g.fillEllipse (bounds.reduced (r * 0.18f));
            break;
        }
    }
}

void knobPointer (juce::Graphics& g, const FKnob& k, float norm)
{
    const juce::Point<float> c (k.x, k.y);
    const float a = -150.0f + 300.0f * norm;
    const float r = k.r;
    switch (k.style)
    {
        case KnobStyle::chicken:
        {
            juce::Path head;
            head.startNewSubPath (0, -r * 1.12f);
            head.lineTo (r * 0.36f, -r * 0.1f);
            head.quadraticTo (r * 0.62f, r * 0.62f, 0, r * 0.7f);
            head.quadraticTo (-r * 0.62f, r * 0.62f, -r * 0.36f, -r * 0.1f);
            head.closeSubPath();
            const auto t = juce::AffineTransform::rotation (juce::degreesToRadians (a)).translated (c);
            softShadow (g, head, r * 0.4f, { 0, 2 }, 0.6f);
            g.setGradientFill (juce::ColourGradient (hex (0xff4a4a4a), c.x - r * 0.4f, c.y - r * 0.5f, hex (0xff0d0d0d), c.x + r * 0.6f, c.y + r * 0.7f, true));
            g.fillPath (head, t);
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawLine ({ polar (c, r * 0.15f, a), polar (c, r * 1.0f, a) }, 1.4f);
            break;
        }
        case KnobStyle::metal:
            g.setColour (hex (0xff1c1c1c));
            g.drawLine ({ polar (c, r * 0.25f, a), polar (c, r * 0.95f, a) }, juce::jmax (1.4f, r * 0.12f));
            break;
        case KnobStyle::cream:
            g.setColour (hex (0xff2a2418));
            g.drawLine ({ polar (c, r * 0.2f, a), polar (c, r * 0.95f, a) }, juce::jmax (1.4f, r * 0.12f));
            break;
        default:
            g.setColour (hex (0xfff2f0ea));
            g.drawLine ({ polar (c, r * 0.12f, a), polar (c, r * 0.92f, a) }, juce::jmax (1.3f, r * 0.13f));
            break;
    }
}

void toggleBody (juce::Graphics& g, juce::Point<float> c)
{
    juce::Path nut;
    nut.addPolygon (c, 6, 6.2f, juce::MathConstants<float>::pi / 6.0f);
    softShadow (g, nut, 3, { 0, 1 }, 0.5f);
    g.setGradientFill (juce::ColourGradient (hex (0xffe6e6e6), c.x - 4, c.y - 5, hex (0xff7a7a7a), c.x + 4, c.y + 5, false));
    g.fillPath (nut);
    g.setColour (hex (0xff4a4a4a));
    g.strokePath (nut, juce::PathStrokeType (0.7f));
    g.setColour (hex (0xff2a2a2a));
    g.fillEllipse (juce::Rectangle<float> (5.2f, 5.2f).withCentre (c));
}

void toggleBat (juce::Graphics& g, juce::Point<float> c, float lean)
{
    const auto tip = c.translated (lean * 6.5f, -13.0f);
    juce::Path bat;
    bat.startNewSubPath (c);
    bat.lineTo (tip);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.strokePath (bat, juce::PathStrokeType (3.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (1.2f, 1.8f));
    g.setGradientFill (juce::ColourGradient (hex (0xfff5f5f5), c.x - 2, c.y, hex (0xff8a8a8a), c.x + 2, c.y, false));
    g.strokePath (bat, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (hex (0xfff8f8f8));
    g.fillEllipse (juce::Rectangle<float> (4.4f, 4.4f).withCentre (tip));
    g.setColour (hex (0xff6a6a6a));
    g.drawEllipse (juce::Rectangle<float> (4.4f, 4.4f).withCentre (tip), 0.6f);
}

void stompBody (juce::Graphics& g, juce::Point<float> c, float r)
{
    juce::Path ring;
    ring.addPolygon (c, 6, r * 1.18f, juce::MathConstants<float>::pi / 6.0f);
    softShadow (g, ring, 6, { 0, 3 }, 0.55f);
    g.setGradientFill (juce::ColourGradient (hex (0xffdcdcdc), c.x - r, c.y - r, hex (0xff5c5c5c), c.x + r, c.y + r, false));
    g.fillPath (ring);
    g.setColour (hex (0xff3a3a3a));
    g.strokePath (ring, juce::PathStrokeType (0.8f));

    const auto dome = juce::Rectangle<float> (r * 1.6f, r * 1.6f).withCentre (c);
    juce::ColourGradient dg (hex (0xffffffff), c.x - r * 0.35f, c.y - r * 0.45f, hex (0xff6e6e6e), c.x + r * 0.5f, c.y + r * 0.7f, true);
    dg.addColour (0.45, hex (0xffc9c9c9));
    g.setGradientFill (dg);
    g.fillEllipse (dome);
    g.setColour (hex (0xff4a4a4a));
    g.drawEllipse (dome, 0.9f);
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.fillEllipse (juce::Rectangle<float> (r * 0.42f, r * 0.26f).withCentre (c.translated (-r * 0.25f, -r * 0.35f)));
}

void ledLamp (juce::Graphics& g, juce::Point<float> c, juce::Colour col, bool on)
{
    if (on)
    {
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.55f), c.x, c.y, col.withAlpha (0.0f), c.x + 11, c.y, true));
        g.fillEllipse (juce::Rectangle<float> (22, 22).withCentre (c));
    }
    const auto r = juce::Rectangle<float> (8, 8).withCentre (c);
    g.setColour (hex (0xff2a2a2a));
    g.fillEllipse (r.expanded (1.4f));
    g.setGradientFill (juce::ColourGradient (on ? col.brighter (0.6f) : col.darker (0.75f), c.x - 1.5f, c.y - 1.5f,
                                             on ? col : col.darker (0.95f), c.x + 3, c.y + 3, true));
    g.fillEllipse (r);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.85f : 0.35f));
    g.fillEllipse (juce::Rectangle<float> (2.4f, 2.0f).withCentre (c.translated (-1.4f, -1.6f)));
}

void jacks (juce::Graphics& g, float w)
{
    auto chrome = [] (juce::Rectangle<float> r, float dark)
    {
        juce::ColourGradient cg (hex (0xff4a4a4a).darker (dark), 0, r.getY(), hex (0xff3a3a3a).darker (dark), 0, r.getBottom(), false);
        cg.addColour (0.18, hex (0xfff2f2f2).darker (dark));
        cg.addColour (0.34, hex (0xffb8b8b8).darker (dark));
        cg.addColour (0.5, hex (0xff8a8a8a).darker (dark));
        cg.addColour (0.68, hex (0xffd8d8d8).darker (dark));
        return cg;
    };
    for (bool left : { true, false })
    {
        const juce::Rectangle<float> nut (left ? -6.5f : w, 52, 6.5f, 22);
        const juce::Rectangle<float> barrel (left ? -10.5f : w + 6.5f, 56.5f, 4, 13);
        for (auto [r, d] : { std::pair { barrel, 0.35f }, std::pair { nut, 0.0f } })
        {
            juce::Path p;
            p.addRoundedRectangle (r, 1.2f);
            softShadow (g, p, 3, { 0, 2 }, 0.5f);
            g.setGradientFill (chrome (r, d));
            g.fillPath (p);
            g.setColour (hex (0xff1e1e1e));
            g.strokePath (p, juce::PathStrokeType (0.6f));
        }
        for (float y = 58.0f; y < 69.0f; y += 2.0f) // thread
        {
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawLine (barrel.getX() + 0.4f, y, barrel.getRight() - 0.4f, y, 0.5f);
        }
    }
}

void screenGlass (juce::Graphics& g, const FScreen& s)
{
    g.setColour (hex (0xff0a0a0a));
    g.fillRoundedRectangle (s.r.expanded (2.5f), 3.5f);
    g.setGradientFill (vertical (hex (0xff1c1712), hex (0xff0e0b08), s.r));
    g.fillRoundedRectangle (s.r, 2);
}

void faderSlot (juce::Graphics& g, const FFader& f)
{
    const juce::Rectangle<float> slot (f.x - 2.5f, f.y, 5, f.length);
    g.setColour (hex (0xff0d0d0d));
    g.fillRoundedRectangle (slot, 2.5f);
    g.setColour (juce::Colours::white.withAlpha (0.2f));
    g.drawLine (slot.getX(), slot.getBottom() + 0.6f, slot.getRight(), slot.getBottom() + 0.6f, 0.6f);
    for (int i = 0; i <= 10; ++i)
    {
        const float y = f.y + f.length * (float) i / 10.0f;
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawLine (f.x - 9, y, f.x - 5, y, 0.8f);
    }
}

void faderCap (juce::Graphics& g, const FFader& f, float norm)
{
    const float y = f.y + f.length * (1.0f - norm);
    const juce::Rectangle<float> cap (f.x - 9, y - 6, 18, 12);
    juce::Path p;
    p.addRoundedRectangle (cap, 2);
    softShadow (g, p, 4, { 0, 2 }, 0.6f);
    g.setGradientFill (vertical (hex (0xff4a4a4a), hex (0xff141414), cap));
    g.fillPath (p);
    g.setColour (hex (0xffe8e8e8));
    g.drawLine (cap.getX() + 2, y, cap.getRight() - 2, y, 1.4f);
}

// Paint chips: a few lighter specks (bare metal) on the painted surfaces.
float hash2 (int x, int y, int seed)
{
    juce::uint32 h = (juce::uint32) x * 374761393u + (juce::uint32) y * 668265263u + (juce::uint32) seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float) (h & 0xffffffu) / 16777216.0f;
}

float valueNoise (float x, float y, int seed)
{
    const int xi = (int) std::floor (x), yi = (int) std::floor (y);
    float fx = x - (float) xi, fy = y - (float) yi;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    return juce::jmap (fy, juce::jmap (fx, hash2 (xi, yi, seed), hash2 (xi + 1, yi, seed)),
                       juce::jmap (fx, hash2 (xi, yi + 1, seed), hash2 (xi + 1, yi + 1, seed)));
}

void paintWear (juce::Image& img, float pxPerUnit, int seed)
{
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
    const juce::Colour metal (0xffc9c4ba);
    for (int y = 0; y < bd.height; ++y)
        for (int x = 0; x < bd.width; ++x)
        {
            const float u = (float) x / pxPerUnit, v = (float) y / pxPerUnit;
            const float coarse = valueNoise (u / 18.0f, v / 18.0f, seed);
            const float density = 0.0005f + 0.008f * juce::jlimit (0.0f, 1.0f, (coarse - 0.7f) / 0.3f);
            if (hash2 ((int) std::floor (u * 1.5f), (int) std::floor (v * 1.5f), seed + 7) < density)
            {
                const auto c = bd.getPixelColour (x, y);
                if (c.getAlpha() > 250)
                    bd.setPixelColour (x, y, c.interpolatedWith (metal, c.getPerceivedBrightness() < 0.3f ? 0.18f : 0.5f));
            }
        }
}

int positionIndex (const std::vector<LeverPosition>& positions, const vfx::Block& block)
{
    int best = 0;
    float bestErr = 1.0e9f;
    for (int i = 0; i < (int) positions.size(); ++i)
    {
        float err = 0.0f;
        for (auto& [id, val] : positions[(size_t) i].values)
            if (auto* p = block.findParam (id))
                err += std::abs (p->get() - val) / juce::jmax (1.0e-6f, p->maxValue - p->minValue);
        if (err < bestErr)
        {
            bestErr = err;
            best = i;
        }
    }
    return best;
}

juce::Colour vintage (juce::Colour c) { return c.withSaturation (c.getSaturation() * 0.85f).interpolatedWith (cream, 0.08f); }
} // namespace

// ===========================================================================
// FaceSpec builders
// ===========================================================================
FKnob& FaceSpec::knob (juce::String param, juce::String label, float x, float y, float r, KnobStyle s)
{
    FKnob k;
    k.param = std::move (param); k.label = std::move (label);
    k.x = x; k.y = y; k.r = r; k.style = s;
    knobs.push_back (k);
    return knobs.back();
}

void FaceSpec::knobRow (float y, float r, KnobStyle s, std::vector<std::pair<juce::String, juce::String>> params, float x0, float x1)
{
    if (x0 < 0) x0 = 0;
    if (x1 < 0) x1 = width;
    const int n = (int) params.size();
    for (int i = 0; i < n; ++i)
        knob (params[(size_t) i].first, params[(size_t) i].second, x0 + (x1 - x0) * ((float) i + 0.5f) / (float) n, y, r, s);
}

FSwitch& FaceSpec::toggle (juce::String label, float x, float y, std::vector<LeverPosition> positions)
{
    FSwitch s;
    s.label = std::move (label); s.x = x; s.y = y; s.positions = std::move (positions);
    switches.push_back (s);
    return switches.back();
}

FStomp& FaceSpec::stomp (float x, float y, float r, juce::String label)
{
    stomps.push_back ({ x, y, r, std::move (label), true });
    return stomps.back();
}

FLed& FaceSpec::led (float x, float y, juce::Colour c)
{
    leds.push_back ({ x, y, c, true });
    return leds.back();
}

FText& FaceSpec::text (juce::String t, float x, float y, float size, juce::Colour c, bool heavy)
{
    FText tx;
    tx.text = std::move (t); tx.x = x; tx.y = y; tx.size = size; tx.colour = c; tx.heavy = heavy;
    texts.push_back (tx);
    return texts.back();
}

FText& FaceSpec::title (juce::String t, float x, float y, float size, float maxWidth)
{
    auto& tx = text (std::move (t), x, y, size, ink, true);
    tx.shadow = true;
    tx.maxWidth = maxWidth;
    return tx;
}

void FaceSpec::dialLabels (const FKnob& k, const juce::StringArray& labels, float size, float gap)
{
    const int n = labels.size();
    for (int i = 0; i < n; ++i)
    {
        const float a = n > 1 ? -150.0f + 300.0f * (float) i / (float) (n - 1) : 0.0f;
        const auto p = polar ({ k.x, k.y }, k.r + gap, a);
        auto& t = text (labels[i], p.x, p.y, size, juce::Colour(), true);
        t.maxWidth = 40;
    }
}

FaceSpec bossCompact (juce::Colour body, juce::Colour inkCol, const juce::String& title,
                      std::vector<std::pair<juce::String, juce::String>> knobs)
{
    FaceSpec s;
    s.width = 150; s.height = 262; s.corner = 12;
    s.body = body; s.ink = inkCol; s.key = title;
    const int n = (int) knobs.size();
    s.knobRow (40, n >= 4 ? 11.5f : 13.5f, KnobStyle::boss, knobs, 4, 146);
    s.plates.push_back ({ 9, 104, 132, 146 });
    auto& l = s.led (75, 90);
    juce::ignoreUnused (l);
    auto& chk = s.text ("CHECK", 84, 90.5f, 6.5f, inkCol, true);
    chk.left = true;
    s.title (title, 75, 140, 12.5f, 118);
    return s;
}

FaceSpec bossTwin (juce::Colour body, juce::Colour inkCol, const juce::String& title, juce::Colour panel,
                   std::vector<std::pair<juce::String, juce::String>> top,
                   std::vector<std::pair<juce::String, juce::String>> bottom)
{
    // knob panel (labels under each knob), a strip with LED + title, then the two pedals:
    // nothing crosses a panel edge or the gap between the pedals
    FaceSpec s;
    s.width = 300; s.height = 336; s.corner = 12;
    s.body = body; s.ink = inkCol; s.key = title;
    s.panels.push_back ({ { 9, 9, 282, 134 }, panel, 6, true });
    const auto panelInk = panel.getPerceivedBrightness() > 0.5f ? ink : cream;
    const size_t first = s.knobs.size();
    s.knobRow (36, 11.5f, KnobStyle::boss, top, 12, 288);
    s.knobRow (100, 11.5f, KnobStyle::boss, bottom, 12, 288);
    juce::ignoreUnused (first, panelInk);
    s.led (28, 160);
    auto& chk = s.text ("CHECK", 37, 160.5f, 6.5f, inkCol, true);
    chk.left = true;
    s.title (title, 150, 161, 14.5f, 180);
    s.plates.push_back ({ 9, 181, 132, 143 });
    s.plates.push_back ({ 159, 181, 132, 143 });
    return s;
}

FaceSpec box (float w, float h, juce::Colour body, juce::Colour inkCol, float corner)
{
    FaceSpec s;
    s.width = w; s.height = h; s.corner = corner;
    s.body = body; s.ink = inkCol;
    return s;
}

std::vector<LeverPosition> choicePositions (const juce::String& param, const juce::StringArray& labels)
{
    std::vector<LeverPosition> out;
    for (int i = 0; i < labels.size(); ++i)
        out.push_back ({ labels[i], { { param, (float) i } } });
    return out;
}

std::vector<LeverPosition> togglePositions (const juce::String& param, const juce::String& off, const juce::String& on)
{
    return { { off, { { param, 0.0f } } }, { on, { { param, 1.0f } } } };
}

// ===========================================================================
std::optional<FaceSpec> faceFor (const vfx::Block& block)
{
    if (block.acceptsFiles())
        return std::nullopt;
    if (auto* def = vfx::pedals::findPedal (block.typeId); def != nullptr && def->face)
    {
        auto s = def->face();
        if (s.key.isEmpty()) s.key = def->name;
        return s;
    }

    // Generated face for other stock blocks: their colour, their knobs and switches.
    std::vector<std::pair<juce::String, juce::String>> knobs;
    std::vector<FSwitch> switches;
    for (auto& prmPtr : block.params)
    {
        auto& p = *prmPtr;
        if (p.hidden)
            continue;
        if (p.isToggle)
            switches.push_back ({ p.name.toUpperCase(), 0, 0, togglePositions (p.id, "OFF", "ON") });
        else if (! p.choices.isEmpty() && p.choices.size() <= 3)
            switches.push_back ({ p.name.toUpperCase(), 0, 0, choicePositions (p.id, p.choices) });
        else
            knobs.push_back ({ p.id, p.name.toUpperCase() });
    }
    const auto body = vintage (block.colour);
    const auto inkCol = body.getPerceivedBrightness() > 0.55f ? ink : cream;
    const auto modelName = (block.modelName.isNotEmpty() ? block.modelName : block.name).toUpperCase();

    if (knobs.size() <= 4 && switches.size() <= 1)
    {
        auto s = bossCompact (body, inkCol, modelName, knobs);
        for (auto& k : s.knobs) k.style = KnobStyle::black;
        if (! switches.empty())
        {
            auto& sw = s.toggle (switches[0].label, 75, 182, switches[0].positions);
            juce::ignoreUnused (sw);
        }
        return s;
    }

    const int rows = ((int) knobs.size() + 4) / 5;
    const float h = 112.0f + (float) rows * 56.0f + (switches.empty() ? 0.0f : 46.0f) + 50.0f;
    auto s = box (360, h, body.darker (0.45f), cream, 10);
    s.key = modelName;
    s.screens.push_back ({ { 106, 14, 148, 28 }, modelName, {}, juce::Colour (0xfff3b33d) });
    auto& t = s.text (vfx::getCategoryShort (vfx::findBlockType (block.typeId) != nullptr ? vfx::findBlockType (block.typeId)->category : juce::String()),
                      18, 28, 9.5f, juce::Colour (0xffe8b53c), true);
    t.left = true;
    for (int row = 0; row < rows; ++row)
    {
        std::vector<std::pair<juce::String, juce::String>> part (knobs.begin() + row * 5,
                                                                 knobs.begin() + juce::jmin ((int) knobs.size(), row * 5 + 5));
        const float span = 72.0f * (float) part.size();
        s.knobRow (84.0f + (float) row * 56.0f, 13, KnobStyle::black, part, 180 - span / 2, 180 + span / 2);
    }
    float y = 84.0f + (float) rows * 56.0f;
    if (! switches.empty())
    {
        const int ns = (int) switches.size();
        for (int i = 0; i < ns; ++i)
            s.toggle (switches[(size_t) i].label, 360.0f * ((float) i + 0.5f) / (float) ns, y + 6, switches[(size_t) i].positions);
        y += 46;
    }
    s.led (180, y + 2);
    s.stomp (180, y + 30, 14);
    return s;
}

// ===========================================================================
float paramToNorm (const vfx::BlockParam& p)
{
    juce::NormalisableRange<float> r (p.minValue, p.maxValue);
    if (p.skewCentre > p.minValue && p.skewCentre < p.maxValue)
        r.setSkewForCentre (p.skewCentre);
    return r.convertTo0to1 (juce::jlimit (p.minValue, p.maxValue, p.get()));
}

float normToParam (const vfx::BlockParam& p, float norm)
{
    juce::NormalisableRange<float> r (p.minValue, p.maxValue);
    if (p.skewCentre > p.minValue && p.skewCentre < p.maxValue)
        r.setSkewForCentre (p.skewCentre);
    float v = r.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, norm));
    if (p.step > 0.0f)
        v = p.minValue + std::round ((v - p.minValue) / p.step) * p.step;
    return v;
}

juce::String formatParam (const vfx::BlockParam& p)
{
    const float v = p.get();
    if (! p.choices.isEmpty())
        return p.choices[juce::jlimit (0, p.choices.size() - 1, juce::roundToInt (v))];
    if (p.isToggle)
        return v > 0.5f ? "On" : "Off";
    if (p.id == "gate" && v <= -95.5f)
        return "Off";
    if (p.display != vfx::BlockParam::Display::raw)
        return vfx::scaledDisplayText (p.display, vfx::paramToNorm (p.minValue, p.maxValue, p.skewCentre, v));
    if (p.step >= 1.0f)
        return juce::String (juce::roundToInt (v)) + p.suffix;
    if (p.minValue == 0.0f && p.maxValue == 1.0f && p.suffix.isEmpty())
        return juce::String (juce::roundToInt (v * 100.0f)) + " %";
    return juce::String (v, std::abs (v) >= 100.0f ? 0 : 1) + p.suffix;
}

// Thin painted plant decal in the pedal's own colour family (a shade of the body, flowers in a mix
// of body and ink), so every pedal keeps its natural colours. Seeded from the title.
static void floralDecal (juce::Graphics& g, const FaceSpec& s)
{
    namespace orn = vfx::ui::ornaments;
    const auto inks = orn::decalInks (s.body, s.ink);
    const int seed = s.key.hashCode() & 0xff;
    if (! s.plates.empty())
    {
        // vines climbing out of the footplate's top corners, curling towards the title
        for (auto& pl : s.plates)
        {
            const float sz = juce::jmin (pl.getWidth() * 0.5f, 44.0f);
            orn::spray (g, { pl.getX() + 4.0f, pl.getY() - 3.0f }, -1.25f, sz, 1.9f, sz / 70.0f, inks, seed);
            orn::spray (g, { pl.getRight() - 4.0f, pl.getY() - 3.0f }, 1.25f - juce::MathConstants<float>::pi,
                        sz, -1.9f, sz / 70.0f, inks, seed + 5);
        }
    }
    else
    {
        // boxes without a plate: corner flourishes low on the body
        const juce::Rectangle<float> r (0, 0, s.width, s.height);
        const float sz = juce::jmin (s.width, s.height) * 0.16f;
        orn::cornerFlourish (g, r.reduced (s.corner + 3.0f), 3, sz, inks, seed);
        orn::cornerFlourish (g, r.reduced (s.corner + 3.0f), 2, sz, inks, seed + 2);
    }
}

// ===========================================================================
void paintFaceArt (juce::Graphics& g, const FaceSpec& s)
{
    if (s.jacks)
        jacks (g, s.width);
    bodyShape (g, { 0, 0, s.width, s.height }, s.corner, s.body, s.finish, true);
    for (auto& p : s.panels)
        insetPanel (g, p);
    for (auto& pl : s.plates)
        footPlate (g, pl, s.body, 10);
    floralDecal (g, s);
    bodyWear (g, s);
    for (auto& sc : s.screens)
        screenGlass (g, sc);
    for (auto& f : s.faders)
        faderSlot (g, f);

    for (auto& k : s.knobs)
    {
        // ticks in the colour of what the knob sits on
        auto tickCol = s.ink;
        for (auto& p : s.panels)
            if (p.r.contains (k.x, k.y))
                tickCol = p.colour.getPerceivedBrightness() > 0.5f ? ink : cream;
        knobBody (g, k, tickCol);
    }
    for (auto& sw : s.switches)
        toggleBody (g, { sw.x, sw.y });
    for (auto& b : s.buttons)
        for (size_t i = 0; i < b.positions.size(); ++i)
        {
            const juce::Point<float> c (b.x + (float) i * b.spacing, b.y);
            juce::Path p;
            p.addRoundedRectangle (juce::Rectangle<float> (14, 10).withCentre (c), 2.5f);
            softShadow (g, p, 3, { 0, 1 }, 0.55f);
            g.setGradientFill (vertical (hex (0xff4a4a4a), hex (0xff1a1a1a), p.getBounds()));
            g.fillPath (p);
        }
    for (auto& st : s.stomps)
        stompBody (g, { st.x, st.y }, st.r);
}

void paintFaceLive (juce::Graphics& g, const FaceSpec& s, const vfx::Block& block, bool labels)
{
    const bool on = ! block.bypassed.load();
    const auto* sync = block.findParam ("sync");
    const bool synced = sync != nullptr && sync->get() > 0.5f;
    auto inkAt = [&] (float x, float y)
    {
        for (auto& p : s.panels)
            if (p.r.contains (x, y))
                return p.colour.getPerceivedBrightness() > 0.5f ? ink : cream;
        return s.ink;
    };

    for (auto& k : s.knobs)
    {
        auto* p = block.findParam (k.param);
        float norm = p != nullptr ? paramToNorm (*p) : 0.5f;
        if (k.inverted) norm = 1.0f - norm;
        knobPointer (g, k, norm);
        juce::String label = k.label;
        bool unused = false;
        if (k.labelParam.isNotEmpty())
            if (auto* lp = block.findParam (k.labelParam))
                if (const int ci = juce::roundToInt (lp->get()); juce::isPositiveAndBelow (ci, k.labelsByChoice.size()))
                {
                    label = k.labelsByChoice[ci];
                    unused = label == "-";
                    if (unused) label = juce::String::fromUTF8 ("\xe2\x80\x94");
                }
        if (labels && label.isNotEmpty())
        {
            const bool idle = unused || (p != nullptr && sync != nullptr
                              && ((p->id == "note" && ! synced) || (vfx::isSyncedTimeParam (p->id) && synced)));
            const float y = k.labelAbove ? k.y - k.r - (k.ticks ? 13.0f : 8.0f) : k.y + k.r + (k.ticks ? 14.0f : 10.0f);
            drawText (g, label, { k.x, y }, juce::jlimit (7.0f, 8.5f, k.r * 0.5f + 2.5f), inkAt (k.x, k.y).withAlpha (idle ? 0.4f : 1.0f),
                      true, k.r * 2.0f + 22.0f);
        }
    }

    for (auto& f : s.faders)
    {
        auto* p = block.findParam (f.param);
        faderCap (g, f, p != nullptr ? paramToNorm (*p) : 0.5f);
        if (labels)
            drawText (g, f.label, { f.x, f.y + f.length + 12 }, 7.0f, inkAt (f.x, f.y), true, 44);
    }

    for (auto& sw : s.switches)
    {
        const int n = (int) sw.positions.size();
        const int idx = positionIndex (sw.positions, block);
        toggleBat (g, { sw.x, sw.y }, n > 1 ? ((float) idx / (float) (n - 1)) * 2.0f - 1.0f : 0.0f);
        if (labels)
        {
            const auto col = inkAt (sw.x, sw.y);
            const float spacing = n <= 2 ? 24.0f : 22.0f;
            for (int j = 0; j < n; ++j)
                drawText (g, sw.positions[(size_t) j].label, { sw.x + ((float) j - (float) (n - 1) / 2.0f) * spacing, sw.y + 14 },
                          6.8f, col.withAlpha (j == idx ? 1.0f : 0.6f), true, spacing + 4);
            if (sw.label.isNotEmpty())
                drawText (g, sw.label, { sw.x, sw.y - 21 }, 6.8f, col, true, 64);
        }
    }

    for (auto& b : s.buttons)
    {
        const int idx = positionIndex (b.positions, block);
        for (size_t i = 0; i < b.positions.size(); ++i)
        {
            const juce::Point<float> c (b.x + (float) i * b.spacing, b.y);
            ledLamp (g, c.translated (0, -11), juce::Colour (0xff4fe06a), (int) i == idx);
            if (labels)
                drawText (g, b.positions[i].label, c.translated (0, 14), 6.2f, inkAt (c.x, c.y), true, b.spacing + 1);
        }
        if (labels && b.label.isNotEmpty())
            drawText (g, b.label, { b.x + b.spacing * (float) (b.positions.size() - 1) / 2.0f, b.y - 23 }, 7.0f, inkAt (b.x, b.y), true, 120);
    }

    for (auto& l : s.leds)
    {
        bool lit = l.bypass ? on : true;
        if (l.param.isNotEmpty())
            if (auto* p = block.findParam (l.param)) lit = p->get() > 0.5f;
        ledLamp (g, { l.x, l.y }, l.colour, lit);
    }

    if (! labels)
        return;

    for (auto& sc : s.screens)
    {
        juce::String txt = sc.text;
        if (sc.param.isNotEmpty())
            if (auto* p = block.findParam (sc.param))
            {
                txt = formatParam (*p).toUpperCase();
                if (synced && vfx::isSyncedTimeParam (p->id))
                    if (auto* note = block.findParam ("note"))
                        txt = "SYNC " + formatParam (*note);
            }
        g.saveState();
        g.reduceClipRegion (sc.r.toNearestInt());
        drawText (g, txt, sc.r.getCentre().translated (0, 0.5f), juce::jmin (12.0f, sc.r.getHeight() * 0.48f), sc.glow, true, sc.r.getWidth() - 8);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (sc.r.withHeight (sc.r.getHeight() * 0.4f));
        g.restoreState();
    }

    for (auto& t : s.texts)
    {
        if (t.shadow)
            drawText (g, t.text, { t.x + 0.9f, t.y + 1.1f }, t.size, juce::Colours::black.withAlpha (0.35f), t.heavy, t.maxWidth, t.left);
        drawText (g, t.text, { t.x, t.y }, t.size, t.colour.isTransparent() ? s.ink : t.colour, t.heavy, t.maxWidth, t.left);
    }
    for (auto& st : s.stomps)
        if (st.label.isNotEmpty())
            drawText (g, st.label, { st.x, st.y + st.r + 11 }, 7.0f, inkAt (st.x, st.y), true, 60);
}

void paintFaceIcon (juce::Graphics& g, const FaceSpec& spec, const vfx::Block& block, juce::Rectangle<float> area)
{
    const float pad = 8.0f;
    const float sc = juce::jmin (area.getWidth() / (spec.width + pad * 2), area.getHeight() / (spec.height + pad * 2));
    if (sc <= 0.0f)
        return;
    const auto t = juce::AffineTransform::translation (-spec.width / 2, -spec.height / 2)
                       .scaled (sc)
                       .translated (area.getCentreX(), area.getCentreY());

    // the static art (with its wear) is rendered once per pedal and size
    static std::map<juce::String, juce::Image> cache;
    const float px = sc * g.getInternalContext().getPhysicalPixelScaleFactor();
    const juce::String key = spec.key + "|" + juce::String::toHexString ((int) spec.body.getARGB()) + "|" + juce::String (spec.width) + "x"
                           + juce::String (spec.height) + "|" + juce::String ((int) spec.finish) + "|" + juce::String ((int) spec.knobs.size())
                           + "|" + juce::String ((int) spec.plates.size()) + "|" + juce::String ((int) spec.panels.size())
                           + "|" + juce::String ((int) spec.stomps.size()) + "|" + juce::String (juce::roundToInt (px * 1000.0f));
    auto it = cache.find (key);
    if (it == cache.end())
    {
        if (cache.size() > 400)
            cache.clear();
        const int w = (int) std::ceil ((spec.width + facePad * 2) * px), h = (int) std::ceil ((spec.height + facePad * 2) * px);
        juce::Image img (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), true);
        {
            juce::Graphics ag (img);
            ag.addTransform (juce::AffineTransform::translation (facePad, facePad).scaled (px));
            paintFaceArt (ag, spec);
        }
        if (px >= 1.0f) // on miniatures the specks would read as dots
            paintWear (img, px, spec.key.hashCode() & 0xffff);
        it = cache.emplace (key, img).first;
    }
    const float phys = px / sc;
    auto origin = juce::Point<float> (-facePad, -facePad).transformedBy (t);
    origin = { std::round (origin.x * phys) / phys, std::round (origin.y * phys) / phys };
    g.drawImageTransformed (it->second, juce::AffineTransform::scale (1.0f / phys).translated (origin));

    g.saveState();
    g.addTransform (t);
    paintFaceLive (g, spec, block, false);
    g.restoreState();
}

// ===========================================================================
// PedalFaceView
// ===========================================================================
PedalFaceView::PedalFaceView() = default;
PedalFaceView::~PedalFaceView() = default;

void PedalFaceView::setBlock (vfx::BlockPtr b, FaceSpec s)
{
    block = std::move (b);
    spec = std::move (s);
    gear = nullptr;
    art = {};
    hover = drag = {};
    pressStomp = animStomp = -1;
    pressAmt = flash = 0.0f;
    lastSnapshot = snapshot();
    if (block != nullptr) startTimerHz (15); else stopTimer();
    repaint();
}

void PedalFaceView::animate()
{
    if (getTimerInterval() != 16)
        startTimer (16);
}

void PedalFaceView::paintStompFeedback (juce::Graphics& g) const
{
    if (animStomp < 0 || (pressAmt <= 0.0f && flash <= 0.0f))
        return;
    const int np = (int) spec.plates.size();
    const bool isPlate = animStomp < np;
    if (! isPlate && ! juce::isPositiveAndBelow (animStomp - np, (int) spec.stomps.size()))
        return;

    if (isPlate)
    {
        const auto pl = spec.plates[(size_t) animStomp];
        if (pressAmt > 0.0f)
        {
            // the rubber pad goes down: darker, with the shadow of the top edge falling inside
            g.setColour (juce::Colours::black.withAlpha (0.22f * pressAmt));
            g.fillRoundedRectangle (pl, 6.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.45f * pressAmt), pl.getX(), pl.getY(),
                                                     juce::Colours::transparentBlack, pl.getX(), pl.getY() + pl.getHeight() * 0.18f, false));
            g.fillRoundedRectangle (pl, 6.0f);
        }
        if (flash > 0.0f)
        {
            g.setColour ((flashOn ? hex (0xff8fd36a) : hex (0xffd07a5a)).withAlpha (0.75f * flash));
            g.drawRoundedRectangle (pl.expanded (3.0f + 8.0f * (1.0f - flash)), 8.0f, 2.0f);
        }
    }
    else
    {
        const auto& st = spec.stomps[(size_t) (animStomp - np)];
        const juce::Point<float> c { st.x, st.y };
        if (pressAmt > 0.0f)
        {
            // the metal button sinks: inner shadow, the cap looks a little smaller
            const float r = st.r;
            g.setColour (juce::Colours::black.withAlpha (0.35f * pressAmt));
            g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
            g.setColour (juce::Colours::black.withAlpha (0.5f * pressAmt));
            g.drawEllipse (juce::Rectangle<float> (r * 2 - 2.0f, r * 2 - 2.0f).withCentre (c.translated (0.0f, 0.8f)), 2.2f * pressAmt);
        }
        if (flash > 0.0f)
        {
            const float rr = st.r + 4.0f + 10.0f * (1.0f - flash);
            g.setColour ((flashOn ? hex (0xff8fd36a) : hex (0xffd07a5a)).withAlpha (0.75f * flash));
            g.drawEllipse (juce::Rectangle<float> (rr * 2, rr * 2).withCentre (c), 2.0f);
        }
    }

    // bypass LEDs light up with a short glow when the pedal comes on
    if (flash > 0.0f && flashOn && (isPlate || spec.stomps[(size_t) (animStomp - np)].param.isEmpty()))
        for (auto& led : spec.leds)
            if (led.bypass)
            {
                const float r = 9.0f + 6.0f * flash;
                g.setGradientFill (juce::ColourGradient (led.colour.withAlpha (0.7f * flash), led.x, led.y,
                                                         led.colour.withAlpha (0.0f), led.x + r, led.y, true));
                g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre ({ led.x, led.y }));
            }
}

void PedalFaceView::setGear (vfx::BlockPtr b, GearPainter painter, GearKnobs knobs)
{
    setBlock (std::move (b), {});
    gear = std::move (painter);
    gearKnobs = std::move (knobs);
    gearHover = gearDrag = -1;
    repaint();
}

juce::Rectangle<float> PedalFaceView::gearArea() const
{
    const auto bounds = getLocalBounds().toFloat();
    auto area = bounds.reduced (bounds.getWidth() * 0.03f, bounds.getHeight() * 0.05f);
    return area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 980.0f), juce::jmin (area.getHeight(), 640.0f));
}

int PedalFaceView::gearKnobAt (juce::Point<float> p) const
{
    if (! gear || ! gearKnobs)
        return -1;
    const auto knobs = gearKnobs (gearArea());
    for (size_t i = 0; i < knobs.size(); ++i)
        if (p.getDistanceFrom (knobs[i].centre) < knobs[i].radius * 1.35f + 2.0f && gearParam ((int) i) != nullptr)
            return (int) i;
    return -1;
}

vfx::BlockParam* PedalFaceView::gearParam (int index) const
{
    if (block == nullptr || ! gearKnobs || index < 0)
        return nullptr;
    const auto knobs = gearKnobs (gearArea());
    if (index >= (int) knobs.size())
        return nullptr;
    auto* p = block->findParam (knobs[(size_t) index].param);
    return p != nullptr && ! p->hidden ? p : nullptr;
}

void PedalFaceView::resized()
{
    art = {};
    stage = {};
}

juce::AffineTransform PedalFaceView::faceTransform() const
{
    const auto area = getLocalBounds().toFloat().reduced (10.0f);
    const float sc = juce::jmin (2.6f, area.getWidth() / (spec.width + facePad * 2), area.getHeight() / (spec.height + facePad * 2));
    return juce::AffineTransform::translation (-spec.width / 2, -spec.height / 2 - 3.0f)
        .scaled (sc)
        .translated (area.getCentreX(), area.getCentreY());
}

juce::Point<float> PedalFaceView::toFace (juce::Point<float> p) const
{
    return p.transformedBy (faceTransform().inverted());
}

void PedalFaceView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const float dpi = g.getInternalContext().getPhysicalPixelScaleFactor();

    // stage: pedals stand on a rug, amps and cabs in front of a basement wall on a concrete floor
    // (both drawn in code, see Carpet.cpp), rounded like the panel
    const bool wantWall = (bool) gear;
    if (stage.isValid() && (stageIsWall != wantWall
                            || stage.getWidth() != juce::jmax (1, juce::roundToInt ((float) getWidth() * dpi))
                            || stage.getHeight() != juce::jmax (1, juce::roundToInt ((float) getHeight() * dpi))))
        stage = {}; // wrong kind, size or scale (layout change, another monitor, snapshot)
    if (! stage.isValid() && getWidth() > 0 && getHeight() > 0)
    {
        stageIsWall = wantWall;
        const float floorFrac = 0.8f;
        const auto back = wantWall ? wallImage (getWidth(), getHeight(), dpi, floorFrac)
                                   : carpetImage (CarpetStyle::medallion, getWidth(), getHeight(), dpi);
        stage = juce::Image (juce::Image::ARGB, back.getWidth(), back.getHeight(), true);
        juce::Graphics sg (stage);
        juce::Path frame;
        frame.addRoundedRectangle (juce::Rectangle<float> ((float) back.getWidth(), (float) back.getHeight()), 12.0f * dpi);
        sg.reduceClipRegion (frame);
        sg.drawImageAt (back, 0, 0);
        if (! wantWall)
        {
            // the rug is dimmed (~40 %) so the pedal on it stays the brightest thing
            sg.setColour (juce::Colour ((juce::uint8) 28, (juce::uint8) 14, (juce::uint8) 11, 0.45f));
            sg.fillAll();
        }
        {
            // the stage is cut into the panel: shadow from the top and sides, baked into the image
            // (plain gradients - a DropShadow here broke the pedal art cache)
            const float w = (float) back.getWidth(), h = (float) back.getHeight(), e = 16.0f * dpi;
            auto edge = [&] (float x0, float y0, float x1, float y1, juce::Rectangle<float> area, float a)
            {
                sg.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (a), x0, y0, juce::Colours::transparentBlack, x1, y1, false));
                sg.fillRect (area);
            };
            edge (0, 0, 0, e, { 0, 0, w, e }, 0.65f);
            edge (0, 0, e * 0.8f, 0, { 0, 0, e * 0.8f, h }, 0.4f);
            edge (w, 0, w - e * 0.8f, 0, { w - e * 0.8f, 0, e * 0.8f, h }, 0.4f);
            edge (0, h, 0, h - e * 0.6f, { 0, h - e * 0.6f, w, e * 0.6f }, 0.3f);
        }
        if (wantWall)
        {
            // contact shadow on the floor under the gear
            const float w = (float) back.getWidth(), h = (float) back.getHeight();
            const juce::Point<float> c (w * 0.5f, h * 0.88f);
            sg.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.55f), c.x, c.y,
                                                      juce::Colours::transparentBlack, c.x + w * 0.36f, c.y, true));
            sg.fillEllipse (c.x - w * 0.36f, c.y - h * 0.08f, w * 0.72f, h * 0.16f);
        }
        else
        {
            // a soft shadow pooled under the pedal
            const auto c = juce::Point<float> ((float) back.getWidth() * 0.5f, (float) back.getHeight() * 0.56f);
            sg.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.28f), c.x, c.y,
                                                      juce::Colours::transparentBlack, c.x + (float) back.getWidth() * 0.32f, c.y, true));
            sg.fillPath (frame);
        }
        // thin rounded frame, baked in
        sg.setColour (juce::Colour (0xff5c4638));
        sg.strokePath (frame, juce::PathStrokeType (2.0f * dpi)); // half of it is clipped: 1 px inside
    }
    g.drawImageTransformed (stage, juce::AffineTransform::scale (1.0f / dpi));

    if (block == nullptr)
        return;

    if (gear)
    {
        const auto area = gearArea();
        gear (g, area, *block);
        const int shown = gearDrag >= 0 ? gearDrag : gearHover;
        if (auto* p = gearParam (shown))
        {
            const auto k = gearKnobs (area)[(size_t) shown];
            const auto txt = p->name + "  " + formatParam (*p);
            const auto f = juce::Font (juce::FontOptions ("Segoe UI", 13.0f, juce::Font::bold));
            const float w = textWidth (f, txt) + 16.0f;
            const juce::Rectangle<float> tag (k.centre.x - w / 2, k.centre.y - k.radius - 30.0f, w, 22.0f);
            juce::Path tp;
            tp.addRoundedRectangle (tag, 4.0f);
            softShadow (g, tp, 6, { 0, 2 }, 0.5f);
            g.setColour (hex (0xfff6efd9)); g.fillPath (tp);
            g.setColour (hex (0xff3a3226)); g.strokePath (tp, juce::PathStrokeType (1.0f));
            g.setFont (f);
            g.drawText (txt, tag, juce::Justification::centred, false);
        }
        return;
    }

    const auto t = faceTransform();
    const float sc = std::sqrt (std::abs (t.getDeterminant()));

    if (! art.isValid() || ! juce::approximatelyEqual (artScale, sc * dpi))
    {
        artScale = sc * dpi;
        const int w = (int) std::ceil ((spec.width + facePad * 2) * artScale), h = (int) std::ceil ((spec.height + facePad * 2) * artScale);
        art = juce::Image (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), true);
        {
            juce::Graphics ag (art);
            ag.addTransform (juce::AffineTransform::translation (facePad, facePad).scaled (artScale));
            paintFaceArt (ag, spec);
        }
        paintWear (art, artScale, spec.key.hashCode() & 0xffff);
    }
    if (! block->bypassed.load())
    {
        // a very light glow in the pedal's colour under it (alpha <= 0.16)
        const auto pr = juce::Rectangle<float> (spec.width, spec.height).transformedBy (t);
        const auto c = pr.getCentre();
        const float rad = juce::jmax (pr.getWidth(), pr.getHeight()) * 0.85f;
        g.setGradientFill (juce::ColourGradient (block->colour.withAlpha (0.16f), c.x, c.y, block->colour.withAlpha (0.0f), c.x + rad, c.y, true));
        g.fillEllipse (juce::Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (c));
    }
    auto origin = juce::Point<float> (-facePad, -facePad).transformedBy (t);
    origin = { std::round (origin.x * dpi) / dpi, std::round (origin.y * dpi) / dpi }; // whole device pixels: no resampling blur
    g.drawImageTransformed (art, juce::AffineTransform::scale (1.0f / dpi).translated (origin));

    g.saveState();
    g.addTransform (t);
    paintFaceLive (g, spec, *block, true);
    paintStompFeedback (g);

    // value tag over the control under the mouse
    const auto& h = drag.kind != Hit::none ? drag : hover;
    if (h.kind == Hit::knob || h.kind == Hit::fader)
        if (auto* p = controlParam (h))
        {
            const auto txt = formatParam (*p);
            juce::Point<float> c;
            float top;
            if (h.kind == Hit::knob) { const auto& k = spec.knobs[(size_t) h.index]; c = { k.x, k.y }; top = k.y - k.r - 22.0f; }
            else { const auto& f = spec.faders[(size_t) h.index]; c = { f.x, f.y }; top = f.y - 20.0f; }
            const auto f = faceFont (8.0f, false);
            const float w = textWidth (f, txt) + 10.0f;
            const juce::Rectangle<float> tag (c.x - w / 2, top, w, 14.0f);
            juce::Path tp;
            tp.addRoundedRectangle (tag, 3.0f);
            softShadow (g, tp, 4, { 0, 2 }, 0.5f);
            g.setColour (hex (0xfff6efd9)); g.fillPath (tp);
            g.setColour (hex (0xff3a3226)); g.strokePath (tp, juce::PathStrokeType (0.8f));
            g.setFont (f);
            g.drawText (txt, tag, juce::Justification::centred, false);
        }
    g.restoreState();
}

PedalFaceView::Hit PedalFaceView::hitTest (juce::Point<float> fp) const
{
    for (size_t i = 0; i < spec.knobs.size(); ++i)
        if (fp.getDistanceFrom ({ spec.knobs[i].x, spec.knobs[i].y }) < spec.knobs[i].r + 5.0f)
            return { Hit::knob, (int) i };
    for (size_t i = 0; i < spec.faders.size(); ++i)
    {
        const auto& f = spec.faders[i];
        if (juce::Rectangle<float> (f.x - 11, f.y - 8, 22, f.length + 16).contains (fp))
            return { Hit::fader, (int) i };
    }
    for (size_t i = 0; i < spec.switches.size(); ++i)
    {
        const auto& sw = spec.switches[i];
        const float half = 12.0f * (float) juce::jmax ((size_t) 2, sw.positions.size());
        if (juce::Rectangle<float> (sw.x - half, sw.y - 18, half * 2, 38).contains (fp))
            return { Hit::toggle, (int) i };
    }
    for (size_t i = 0; i < spec.buttons.size(); ++i)
        for (size_t j = 0; j < spec.buttons[i].positions.size(); ++j)
            if (juce::Rectangle<float> (16, 14).withCentre ({ spec.buttons[i].x + (float) j * spec.buttons[i].spacing, spec.buttons[i].y }).contains (fp))
                return { Hit::button, (int) i, (int) j };
    for (size_t i = 0; i < spec.plates.size(); ++i)
        if (spec.plates[i].contains (fp))
            return { Hit::stomp, (int) i };
    for (size_t i = 0; i < spec.stomps.size(); ++i)
        if ((spec.stomps[i].bypass || spec.stomps[i].param.isNotEmpty())
            && fp.getDistanceFrom ({ spec.stomps[i].x, spec.stomps[i].y }) < spec.stomps[i].r + 5.0f)
            return { Hit::stomp, (int) (spec.plates.size() + i) };
    return {};
}

vfx::BlockParam* PedalFaceView::controlParam (const Hit& h) const
{
    if (block == nullptr) return nullptr;
    if (h.kind == Hit::knob)  return block->findParam (spec.knobs[(size_t) h.index].param);
    if (h.kind == Hit::fader) return block->findParam (spec.faders[(size_t) h.index].param);
    return nullptr;
}

float PedalFaceView::controlNorm (const Hit& h) const
{
    auto* p = controlParam (h);
    if (p == nullptr) return 0.0f;
    const float n = paramToNorm (*p);
    return h.kind == Hit::knob && spec.knobs[(size_t) h.index].inverted ? 1.0f - n : n;
}

void PedalFaceView::setControlNorm (const Hit& h, float norm)
{
    if (auto* p = controlParam (h))
    {
        norm = juce::jlimit (0.0f, 1.0f, norm);
        if (h.kind == Hit::knob && spec.knobs[(size_t) h.index].inverted)
            norm = 1.0f - norm;
        p->set (normToParam (*p, norm));
        changed();
    }
}

void PedalFaceView::applyPosition (const LeverPosition& pos)
{
    for (auto& [id, v] : pos.values)
        if (auto* p = block->findParam (id))
            p->set (v);
    changed();
}

void PedalFaceView::changed()
{
    lastSnapshot = snapshot();
    repaint();
    if (onParamChanged) onParamChanged();
}

bool PedalFaceView::gearPowerAt (juce::Point<float> p) const
{
    if (! gear || ! gearKnobs)
        return false;
    for (auto& k : gearKnobs (gearArea()))
        if (k.param == powerSpot && p.getDistanceFrom (k.centre) < k.radius)
            return true;
    return false;
}

void PedalFaceView::mouseMove (const juce::MouseEvent& e)
{
    if (gear)
    {
        const int k = gearKnobAt (e.position);
        setMouseCursor (k >= 0 ? juce::MouseCursor::UpDownResizeCursor
                        : gearPowerAt (e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        if (k != gearHover) { gearHover = k; repaint(); }
        return;
    }
    const auto h = hitTest (toFace (e.position));
    setMouseCursor (h.kind == Hit::knob || h.kind == Hit::fader ? juce::MouseCursor::UpDownResizeCursor
                    : h.kind != Hit::none ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (h.kind != hover.kind || h.index != hover.index)
    {
        hover = h;
        repaint();
    }
}

void PedalFaceView::mouseExit (const juce::MouseEvent&)
{
    if (gear && gearDrag < 0 && gearHover >= 0) { gearHover = -1; repaint(); }
    if (hover.kind != Hit::none && drag.kind == Hit::none)
    {
        hover = {};
        repaint();
    }
}

void PedalFaceView::mouseDown (const juce::MouseEvent& e)
{
    if (block == nullptr)
        return;
    if (gear)
    {
        if (gearPowerAt (e.position))
        {
            gearDrag = -1;
            block->bypassed = ! block->bypassed.load();
            lastSnapshot = snapshot();
            repaint();
            if (onBypassChanged) onBypassChanged();
            return;
        }
        gearDrag = gearKnobAt (e.position);
        if (auto* p = gearParam (gearDrag))
            dragStartNorm = paramToNorm (*p);
        return;
    }
    const auto h = hitTest (toFace (e.position));
    switch (h.kind)
    {
        case Hit::knob:
        case Hit::fader:
            drag = h;
            dragStartNorm = controlNorm (h);
            break;
        case Hit::toggle:
        {
            const auto& sw = spec.switches[(size_t) h.index];
            const int n = (int) sw.positions.size();
            const float rel = toFace (e.position).x - sw.x;
            int next = (positionIndex (sw.positions, *block) + 1) % juce::jmax (1, n);
            if (n > 2) // click left / right of the bat moves it that way
                next = juce::jlimit (0, n - 1, positionIndex (sw.positions, *block) + (rel < 0 ? -1 : 1));
            applyPosition (sw.positions[(size_t) next]);
            break;
        }
        case Hit::button:
            applyPosition (spec.buttons[(size_t) h.index].positions[(size_t) h.sub]);
            break;
        case Hit::stomp:
            // switches on the press, like a real footswitch: every click counts, also fast ones
            pressStomp = animStomp = h.index;
            flash = 1.0f;
            animate();
            if (const int si = h.index - (int) spec.plates.size(); si >= 0 && spec.stomps[(size_t) si].param.isNotEmpty())
            {
                if (auto* p = block->findParam (spec.stomps[(size_t) si].param))
                {
                    flashOn = p->get() <= 0.5f;
                    applyPosition ({ {}, { { p->id, p->get() > 0.5f ? p->minValue : p->maxValue } } });
                }
                break;
            }
            block->bypassed = ! block->bypassed.load();
            flashOn = ! block->bypassed.load();
            lastSnapshot = snapshot();
            repaint();
            if (onBypassChanged) onBypassChanged();
            break;
        case Hit::none:
            break;
    }
}

// pixels of vertical drag for the whole range: selectors (a few positions) step every ~36 px,
// continuous knobs keep the usual 220 px (900 with Shift)
static float knobDragRange (const vfx::BlockParam* p, bool fine)
{
    if (p != nullptr && p->step > 0.0f)
    {
        const float steps = (p->maxValue - p->minValue) / p->step;
        if (steps >= 1.0f && steps <= 12.0f)
            return juce::jmax (60.0f, steps * 36.0f) * (fine ? 3.0f : 1.0f);
    }
    return fine ? 900.0f : 220.0f;
}

std::vector<PedalFaceView::DevControl> PedalFaceView::devControls() const
{
    std::vector<DevControl> out;
    if (gear)
    {
        if (gearKnobs)
            for (auto& k : gearKnobs (gearArea()))
                out.push_back ({ k.param == powerSpot ? juce::String() : k.param, k.centre });
        return out;
    }
    const auto t = faceTransform();
    for (auto& k : spec.knobs)
        out.push_back ({ k.param, juce::Point<float> (k.x, k.y).transformedBy (t) });
    for (auto& pl : spec.plates) // footswitch plates (bypass): param left empty
        out.push_back ({ {}, pl.getCentre().transformedBy (t) });
    for (auto& st : spec.stomps)
        if (st.bypass && st.param.isEmpty())
            out.push_back ({ {}, juce::Point<float> (st.x, st.y).transformedBy (t) });
    return out;
}

void PedalFaceView::mouseDrag (const juce::MouseEvent& e)
{
    if (gear)
    {
        if (auto* p = gearParam (gearDrag))
        {
            p->set (normToParam (*p, dragStartNorm - (float) e.getDistanceFromDragStartY() / knobDragRange (p, e.mods.isShiftDown())));
            changed();
        }
        return;
    }
    if (drag.kind == Hit::none)
        return;
    const float range = drag.kind == Hit::fader ? spec.faders[(size_t) drag.index].length * std::sqrt (std::abs (faceTransform().getDeterminant()))
                                                : knobDragRange (controlParam (drag), e.mods.isShiftDown());
    setControlNorm (drag, dragStartNorm - (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() && drag.kind == Hit::fader ? range * 4 : range));
}

void PedalFaceView::mouseUp (const juce::MouseEvent& e)
{
    if (gear)
    {
        gearDrag = -1;
        gearHover = gearKnobAt (e.position);
        repaint();
        return;
    }
    drag = {};
    if (pressStomp >= 0)
    {
        pressStomp = -1; // the switch springs back
        animate();
    }
    hover = hitTest (toFace (e.position));
    repaint();
}

void PedalFaceView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (gear)
    {
        if (auto* p = gearParam (gearKnobAt (e.position)))
        {
            p->set (p->defaultValue);
            changed();
        }
        return;
    }
    if (auto* p = controlParam (hitTest (toFace (e.position))))
    {
        p->set (p->defaultValue);
        changed();
    }
}

void PedalFaceView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (gear)
    {
        if (auto* p = gearParam (gearKnobAt (e.position)))
        {
            const float stepN = p->step > 0.0f ? p->step / (p->maxValue - p->minValue) : 0.02f;
            p->set (normToParam (*p, paramToNorm (*p) + (w.deltaY > 0 ? stepN : -stepN) * (e.mods.isShiftDown() ? 0.25f : 1.0f)));
            changed();
        }
        return;
    }
    const auto h = hitTest (toFace (e.position));
    if (auto* p = controlParam (h))
    {
        const float stepN = p->step > 0.0f ? p->step / (p->maxValue - p->minValue) : 0.02f;
        setControlNorm (h, controlNorm (h) + (w.deltaY > 0 ? stepN : -stepN) * (e.mods.isShiftDown() ? 0.25f : 1.0f));
    }
}

float PedalFaceView::snapshot() const
{
    if (block == nullptr)
        return 0.0f;
    float h = block->bypassed.load() ? 0.5f : 0.0f;
    float w = 1.0f;
    for (auto& p : block->params)
        h += p->get() * (w += 0.618f);
    return h;
}

void PedalFaceView::timerCallback()
{
    if (getTimerInterval() == 16) // footswitch animation
    {
        const float want = pressStomp >= 0 ? 1.0f : 0.0f;
        pressAmt += (want - pressAmt) * (want > pressAmt ? 0.65f : 0.3f); // fast dip, softer return
        if (std::abs (want - pressAmt) < 0.01f) pressAmt = want;
        flash = juce::jmax (0.0f, flash - 0.05f);                        // ~330 ms
        repaint();
        if (pressAmt == want && flash <= 0.0f && pressStomp < 0)
        {
            animStomp = -1;
            startTimerHz (15);
        }
        return;
    }
    if (const float s = snapshot(); ! juce::approximatelyEqual (s, lastSnapshot))
    {
        lastSnapshot = s;
        repaint();
    }
}

} // namespace vfx::ui
