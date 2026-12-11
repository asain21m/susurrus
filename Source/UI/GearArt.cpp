#include "GearArt.h"

#include <map>

// Amps and cabs drawn as realistic front views: textured tolex, piping, woven grille cloth with the
// speakers showing through, a printed control panel with skirted knobs, jewel lamp, corners,
// handle and feet, plus a little road wear. Rendered once per look and size, then cached.
namespace vfx::ui
{

namespace
{
juce::Colour hex (juce::uint32 c) { return juce::Colour (c); }

enum class Cloth { basket, sparkle, tweed, diamond, metal, saltPepper };
enum class Corners { none, plastic, metal };

struct Look
{
    juce::Colour tolex, piping, panel, panelInk, knob, knobCap, grille, grilleLine, logo;
    bool head = false;
    Cloth cloth = Cloth::basket;
    Corners corners = Corners::none;
    bool piped = false, brushedPanel = false, tweedTolex = false, scriptLogo = true;
    int speakers = 2;
};

Look lookOf (AmpLook a)
{
    Look l;
    switch (a)
    {
        case AmpLook::tweed:
            l = { hex (0xffc9a66b), hex (0xff6b4a2a), hex (0xffbdb6a6), hex (0xff2a2016), hex (0xff2a1e14), hex (0xff3a2a1c), hex (0xff6e4b2c), hex (0xffb08a50), hex (0xfff1e8d2) };
            l.cloth = Cloth::tweed; l.tweedTolex = true; l.brushedPanel = true; l.speakers = 1;
            break;
        case AmpLook::british:
            l = { hex (0xff1d1b1a), hex (0xffe6dfcc), hex (0xffc9a55a), hex (0xff1b1712), hex (0xff141210), hex (0xffd2b26a), hex (0xff6f685c), hex (0xffb9b09c), hex (0xfff6f0e0) };
            l.head = true; l.cloth = Cloth::saltPepper; l.corners = Corners::plastic; l.piped = true; l.brushedPanel = true;
            break;
        case AmpLook::orange:
            l = { hex (0xffd96f26), hex (0xfff2e6cf), hex (0xfff0e6d0), hex (0xff1b1712), hex (0xff181614), hex (0xff2e2b28), hex (0xffcbbb98), hex (0xff8a7a5a), hex (0xff1b1712) };
            l.head = true; l.cloth = Cloth::basket; l.corners = Corners::plastic; l.scriptLogo = false;
            break;
        case AmpLook::vox:
            l = { hex (0xff26211f), hex (0xffc6a35c), hex (0xffa8643a), hex (0xfff2ead2), hex (0xffeee6d0), hex (0xffeee6d0), hex (0xff4a2420), hex (0xffc6a35c), hex (0xffd9b867) };
            l.cloth = Cloth::diamond; l.piped = true; l.corners = Corners::metal; l.scriptLogo = false; l.brushedPanel = true;
            break;
        case AmpLook::modern:
            l = { hex (0xff191919), hex (0xff5a5a5a), hex (0xffb9b9b4), hex (0xff151515), hex (0xff121212), hex (0xffb0b0b0), hex (0xff262626), hex (0xff707070), hex (0xffdcdcd6) };
            l.head = true; l.cloth = Cloth::metal; l.corners = Corners::metal; l.brushedPanel = true; l.scriptLogo = false;
            break;
        case AmpLook::boutique:
            l = { hex (0xffe6d9bb), hex (0xff6b4a2a), hex (0xff2c2622), hex (0xffefe4c8), hex (0xffe8dcc0), hex (0xffd8ccb0), hex (0xff6a2e26), hex (0xff9a5a48), hex (0xff3a2a20) };
            l.cloth = Cloth::basket; l.piped = true; l.speakers = 1;
            break;
        case AmpLook::blackface:
        default:
            l = { hex (0xff1c1a19), hex (0xffcfcfcf), hex (0xff141313), hex (0xffe8e8e8), hex (0xff121212), hex (0xff2a2a2a), hex (0xffaeaca4), hex (0xff6a6860), hex (0xffdedede) };
            l.cloth = Cloth::sparkle;
            break;
    }
    return l;
}


void dashedOutline (juce::Graphics& g, const juce::Path& p, juce::Colour c)
{
    juce::Path dashed;
    const float dashes[] = { 5.0f, 4.0f };
    juce::PathStrokeType (1.4f).createDashedStroke (dashed, p, dashes, 2);
    g.setColour (c);
    g.fillPath (dashed);
}

void dropShadow (juce::Graphics& g, const juce::Path& p)
{
    juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 14, { 0, 7 }).drawForPath (g, p);
    juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 3, { 0, 2 }).drawForPath (g, p);
}

// Tolex: levant grain (tiny bumps lit from above) or lacquered tweed twill.
void tolex (juce::Graphics& g, const juce::Path& p, const Look& l, int seed)
{
    const auto r = p.getBounds();
    g.setGradientFill (juce::ColourGradient (l.tolex.brighter (0.18f), r.getX(), r.getY(), l.tolex.darker (0.3f), r.getX(), r.getBottom(), false));
    g.fillPath (p);
    g.saveState();
    g.reduceClipRegion (p);
    juce::Random rnd (seed);
    if (l.tweedTolex)
    {
        for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 1.6f)
        {
            g.setColour (hex (0xff5a3a1a).withAlpha (0.22f));
            g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 0.5f);
        }
        for (float x = r.getX(); x < r.getRight() + r.getHeight(); x += 3.2f)
        {
            g.setColour (hex (0xfff0dca8).withAlpha (0.18f));
            g.drawLine (x, r.getBottom(), x - r.getHeight(), r.getY(), 0.5f);
        }
        // amber lacquer, darker where hands and smoke got to it
        g.setGradientFill (juce::ColourGradient (hex (0xff8a5a20).withAlpha (0.0f), r.getCentreX(), r.getCentreY(),
                                                 hex (0xff5a3510).withAlpha (0.45f), r.getX(), r.getY(), true));
        g.fillRect (r);
    }
    else
    {
        const int n = (int) (r.getWidth() * r.getHeight() * 0.35f);
        const bool lightTolex = l.tolex.getPerceivedBrightness() > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            const float x = r.getX() + rnd.nextFloat() * r.getWidth(), y = r.getY() + rnd.nextFloat() * r.getHeight();
            const float s = 0.6f + rnd.nextFloat() * 0.8f;
            g.setColour (juce::Colours::black.withAlpha (lightTolex ? 0.08f : 0.22f));
            g.fillEllipse (x + 0.25f, y + 0.3f, s, s);
            g.setColour (juce::Colours::white.withAlpha (lightTolex ? 0.12f : 0.06f));
            g.fillEllipse (x - 0.2f, y - 0.25f, s * 0.8f, s * 0.8f);
        }
    }
    // top light
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.12f), r.getX(), r.getY(), juce::Colours::white.withAlpha (0.0f), r.getX(), r.getY() + r.getHeight() * 0.35f, false));
    g.fillRect (r);
    g.restoreState();

    // rounded edges and rubbed corners
    g.setColour (juce::Colours::white.withAlpha (0.22f));
    g.drawLine (r.getX() + 6, r.getY() + 0.9f, r.getRight() - 6, r.getY() + 0.9f, 0.9f);
    juce::Random wear (seed + 1);
    for (int i = 0; i < 26; ++i)
    {
        const bool horizontal = wear.nextBool();
        const float len = 2.0f + wear.nextFloat() * 9.0f;
        float x, y;
        if (horizontal) { x = r.getX() + wear.nextFloat() * r.getWidth(); y = wear.nextBool() ? r.getY() + 1.4f : r.getBottom() - 1.4f; }
        else            { y = r.getY() + wear.nextFloat() * r.getHeight(); x = wear.nextBool() ? r.getX() + 1.4f : r.getRight() - 1.4f; }
        g.setColour (l.tolex.brighter (0.9f).withAlpha (0.12f + wear.nextFloat() * 0.16f));
        if (horizontal) g.drawLine (x, y, x + len, y, 1.1f);
        else            g.drawLine (x, y, x, y + len, 1.1f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.strokePath (p, juce::PathStrokeType (1.0f));
}

void piping (juce::Graphics& g, juce::Rectangle<float> r, float corner, juce::Colour c)
{
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (r.translated (0.3f, 0.6f), corner, 1.8f);
    g.setColour (c.darker (0.25f));
    g.drawRoundedRectangle (r, corner, 1.6f);
    g.setColour (c.brighter (0.4f).withAlpha (0.8f));
    g.drawRoundedRectangle (r.translated (0.0f, -0.35f), corner, 0.5f);
}

void speakerShadows (juce::Graphics& g, juce::Rectangle<float> r, int cols, int rows)
{
    const float cw = r.getWidth() / (float) cols, rh = r.getHeight() / (float) rows;
    const float rad = juce::jmin (cw, rh) * 0.43f;
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < cols; ++x)
        {
            const juce::Point<float> c (r.getX() + cw * ((float) x + 0.5f), r.getY() + rh * ((float) y + 0.5f));
            const auto e = juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c);
            juce::ColourGradient cg (juce::Colours::black.withAlpha (0.32f), c.x, c.y, juce::Colours::black.withAlpha (0.0f), c.x + rad * 1.05f, c.y, true);
            cg.addColour (0.25, juce::Colours::black.withAlpha (0.12f));
            cg.addColour (0.8, juce::Colours::black.withAlpha (0.24f));
            g.setGradientFill (cg);
            g.fillEllipse (e.expanded (rad * 0.05f));
            g.setColour (juce::Colours::black.withAlpha (0.16f));
            g.drawEllipse (e, rad * 0.06f);
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.drawEllipse (e.reduced (rad * 0.08f).translated (0, -rad * 0.04f), rad * 0.04f);
        }
}

void grilleCloth (juce::Graphics& g, juce::Rectangle<float> r, const Look& l, int cols, int rows, int seed)
{
    juce::Path p;
    p.addRoundedRectangle (r, 2.0f);
    g.setGradientFill (juce::ColourGradient (l.grille.brighter (0.12f), r.getX(), r.getY(), l.grille.darker (0.2f), r.getX(), r.getBottom(), false));
    g.fillPath (p);
    g.saveState();
    g.reduceClipRegion (p);
    juce::Random rnd (seed);
    switch (l.cloth)
    {
        case Cloth::metal:
            for (float y = r.getY() + 1.5f; y < r.getBottom(); y += 2.6f)
                for (float x = r.getX() + (((int) ((y - r.getY()) / 2.6f)) % 2 ? 1.3f : 0.0f); x < r.getRight(); x += 2.6f)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.75f));
                    g.fillEllipse (x, y, 1.5f, 1.5f);
                    g.setColour (juce::Colours::white.withAlpha (0.1f));
                    g.fillEllipse (x - 0.2f, y + 1.1f, 1.3f, 0.5f);
                }
            break;
        case Cloth::diamond:
        {
            for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 1.2f)
            {
                g.setColour (juce::Colours::black.withAlpha (0.12f));
                g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 0.4f);
            }
            const float step = 9.0f;
            for (float x = r.getX() - r.getHeight(); x < r.getRight() + r.getHeight(); x += step)
            {
                g.setColour (l.grilleLine.withAlpha (0.55f));
                g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 0.9f);
                g.drawLine (x, r.getY(), x + r.getHeight(), r.getBottom(), 0.9f);
            }
            break;
        }
        case Cloth::sparkle:
        {
            for (float x = r.getX(); x < r.getRight(); x += 1.1f)
            {
                g.setColour ((((int) (x * 0.9f)) % 3 == 0 ? hex (0xff2a2e3a) : juce::Colours::white).withAlpha (0.16f));
                g.drawLine (x, r.getY(), x, r.getBottom(), 0.45f);
            }
            for (float y = r.getY(); y < r.getBottom(); y += 1.1f)
            {
                g.setColour (juce::Colours::black.withAlpha (((int) (y * 0.9f)) % 2 ? 0.14f : 0.05f));
                g.drawLine (r.getX(), y, r.getRight(), y, 0.45f);
            }
            for (int i = 0; i < (int) (r.getWidth() * r.getHeight() * 0.05f); ++i)
            {
                g.setColour (juce::Colours::white.withAlpha (0.3f + rnd.nextFloat() * 0.4f));
                g.fillRect (r.getX() + rnd.nextFloat() * r.getWidth(), r.getY() + rnd.nextFloat() * r.getHeight(), 0.4f, 0.4f);
            }
            break;
        }
        case Cloth::basket:
        case Cloth::tweed:
        case Cloth::saltPepper:
        {
            // basket weave: alternating cells of horizontal / vertical strands
            const float cell = 2.8f;
            for (int j = 0; (float) j * cell < r.getHeight(); ++j)
                for (int i = 0; (float) i * cell < r.getWidth(); ++i)
                {
                    const float x = r.getX() + (float) i * cell, y = r.getY() + (float) j * cell;
                    const bool across = ((i + j) & 1) != 0;
                    for (int k = 0; k < 2; ++k)
                    {
                        const float o = 0.7f + (float) k * 1.3f;
                        g.setColour (l.grilleLine.withAlpha (0.42f));
                        if (across) g.drawLine (x + 0.2f, y + o, x + cell - 0.2f, y + o, 0.6f);
                        else        g.drawLine (x + o, y + 0.2f, x + o, y + cell - 0.2f, 0.6f);
                    }
                    g.setColour (juce::Colours::black.withAlpha (0.18f));
                    if (across) g.drawLine (x, y + cell - 0.1f, x + cell, y + cell - 0.1f, 0.35f);
                    else        g.drawLine (x + cell - 0.1f, y, x + cell - 0.1f, y + cell, 0.35f);
                }
            if (l.cloth == Cloth::saltPepper)
                for (int i = 0; i < (int) (r.getWidth() * r.getHeight() * 0.18f); ++i)
                {
                    g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.25f));
                    g.fillRect (r.getX() + rnd.nextFloat() * r.getWidth(), r.getY() + rnd.nextFloat() * r.getHeight(), 0.6f, 0.6f);
                }
            if (l.cloth == Cloth::tweed)
                for (float x = r.getX() + 5; x < r.getRight(); x += 10)
                {
                    g.setColour (hex (0xffe8c98a).withAlpha (0.3f));
                    g.fillRect (x, r.getY(), 1.6f, r.getHeight());
                    g.setColour (juce::Colours::black.withAlpha (0.2f));
                    g.fillRect (x + 1.6f, r.getY(), 0.6f, r.getHeight());
                }
            break;
        }
    }
    if (cols > 0 && rows > 0)
        speakerShadows (g, r, cols, rows);
    // baffle edge shadow on the cloth
    juce::Path frame;
    frame.addRectangle (r.expanded (10));
    frame.addRoundedRectangle (r, 2.0f);
    frame.setUsingNonZeroWinding (false);
    juce::DropShadow (juce::Colours::black.withAlpha (0.7f), 5, { 0, 2 }).drawForPath (g, frame);
    g.restoreState();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 2.0f, 0.8f);
}

void knob (juce::Graphics& g, juce::Point<float> c, float r, const Look& l, float norm)
{
    const auto k = juce::Rectangle<float> (r * 2, r * 2).withCentre (c);
    juce::Path disc;
    disc.addEllipse (k);
    juce::DropShadow (juce::Colours::black.withAlpha (0.7f), (int) std::ceil (r * 0.7f), { 0, (int) std::ceil (r * 0.3f) }).drawForPath (g, disc);
    g.setGradientFill (juce::ColourGradient (l.knob.brighter (0.35f), c.x, k.getY(), l.knob.darker (0.5f), c.x, k.getBottom(), false));
    g.fillEllipse (k);
    for (int i = 0; i < 18; ++i) // knurl
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 18.0f;
        g.setColour ((l.knob.getPerceivedBrightness() > 0.5f ? juce::Colours::black : juce::Colours::white).withAlpha (0.12f));
        g.drawLine (c.x + std::sin (a) * r * 0.72f, c.y - std::cos (a) * r * 0.72f, c.x + std::sin (a) * r * 0.97f, c.y - std::cos (a) * r * 0.97f, r * 0.06f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawEllipse (k, r * 0.06f);
    const float cr = r * 0.62f;
    const auto cap = juce::Rectangle<float> (cr * 2, cr * 2).withCentre (c);
    g.setGradientFill (juce::ColourGradient (l.knobCap.brighter (0.5f), c.x - cr * 0.4f, c.y - cr * 0.6f, l.knobCap.darker (0.45f), c.x + cr * 0.5f, c.y + cr, true));
    g.fillEllipse (cap);
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.fillEllipse (juce::Rectangle<float> (cr * 0.8f, cr * 0.45f).withCentre (c.translated (-cr * 0.2f, -cr * 0.45f)));
    const float a = juce::degreesToRadians (-150.0f + 300.0f * norm);
    g.setColour (l.knobCap.getPerceivedBrightness() > 0.55f && l.knob.getPerceivedBrightness() > 0.55f ? hex (0xff1b1712) : hex (0xfff4f0e6));
    g.drawLine (c.x + std::sin (a) * r * 0.2f, c.y - std::cos (a) * r * 0.2f, c.x + std::sin (a) * r * 0.95f, c.y - std::cos (a) * r * 0.95f, juce::jmax (0.5f, r * 0.16f));
}

void screwHead (juce::Graphics& g, juce::Point<float> c, float r)
{
    g.setGradientFill (juce::ColourGradient (hex (0xffeeeeee), c.x - r, c.y - r, hex (0xff5a5a5a), c.x + r, c.y + r, false));
    g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawLine (c.x - r * 0.7f, c.y - r * 0.2f, c.x + r * 0.7f, c.y + r * 0.2f, r * 0.3f);
}

void jewel (juce::Graphics& g, juce::Point<float> c, float r, bool on, juce::Colour col)
{
    g.setGradientFill (juce::ColourGradient (hex (0xffe6e6e6), c.x - r, c.y - r, hex (0xff4a4a4a), c.x + r, c.y + r, false));
    g.fillEllipse (juce::Rectangle<float> (r * 2.8f, r * 2.8f).withCentre (c));
    if (on)
    {
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.6f), c.x, c.y, col.withAlpha (0.0f), c.x + r * 4, c.y, true));
        g.fillEllipse (juce::Rectangle<float> (r * 8, r * 8).withCentre (c));
    }
    g.setGradientFill (juce::ColourGradient (on ? col.brighter (0.7f) : col.darker (0.6f), c.x - r * 0.4f, c.y - r * 0.4f,
                                             on ? col.darker (0.1f) : col.darker (0.95f), c.x + r, c.y + r, true));
    g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
    for (int i = 0; i < 6; ++i) // facets
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 6.0f;
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawLine (c.x, c.y, c.x + std::cos (a) * r, c.y + std::sin (a) * r, r * 0.12f);
    }
    g.setColour (juce::Colours::white.withAlpha (on ? 0.85f : 0.4f));
    g.fillEllipse (juce::Rectangle<float> (r * 0.7f, r * 0.5f).withCentre (c.translated (-r * 0.35f, -r * 0.4f)));
}

void inputJack (juce::Graphics& g, juce::Point<float> c, float r)
{
    g.setGradientFill (juce::ColourGradient (hex (0xfff0f0f0), c.x - r, c.y - r, hex (0xff5a5a5a), c.x + r, c.y + r, false));
    g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
    g.setColour (hex (0xff0c0c0c));
    g.fillEllipse (juce::Rectangle<float> (r * 1.05f, r * 1.05f).withCentre (c));
}

void toggleSwitch (juce::Graphics& g, juce::Point<float> c, float r, bool up)
{
    g.setGradientFill (juce::ColourGradient (hex (0xffe0e0e0), c.x - r, c.y - r, hex (0xff5a5a5a), c.x + r, c.y + r, false));
    g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
    const auto tip = c.translated (0, up ? -r * 1.6f : r * 1.6f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawLine (c.x + 0.3f, c.y + 0.5f, tip.x + 0.3f, tip.y + 0.5f, r * 0.7f);
    g.setGradientFill (juce::ColourGradient (hex (0xfff6f6f6), c.x - r * 0.4f, c.y, hex (0xff8a8a8a), c.x + r * 0.4f, c.y, false));
    g.drawLine (c.x, c.y, tip.x, tip.y, r * 0.6f);
    g.fillEllipse (juce::Rectangle<float> (r * 0.8f, r * 0.8f).withCentre (tip));
}

juce::Font logoFont (float size)
{
    return juce::Font (juce::FontOptions ("Segoe UI", size, juce::Font::bold)).withExtraKerningFactor (0.16f);
}

// Brand badge: the plugin's name in clean spaced capitals, chrome plate or plain print.
enum class Part { all, art, text }; // art goes in the cached picture, text is drawn live (always crisp)

void logo (juce::Graphics& g, juce::Point<float> c, float size, const Look& l, bool plate, float maxWidth = 1.0e6f, Part part = Part::all)
{
    const juce::String text = "SUSURRUS";
    auto f = logoFont (size);
    while (size > 3.0f && juce::GlyphArrangement::getStringWidth (f, text) + size * (plate ? 1.6f : 0.4f) > maxWidth)
        f = logoFont (size -= 0.5f);
    const float w = juce::GlyphArrangement::getStringWidth (f, text) + size * (plate ? 1.6f : 0.4f);
    const juce::Rectangle<float> r (c.x - w / 2, c.y - size * 0.8f, w, size * 1.6f);
    if (plate)
    {
        if (part != Part::text)
        {
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (r.translated (0.4f, 0.8f), size * 0.25f);
        juce::ColourGradient pg (l.logo.brighter (0.4f), 0, r.getY(), l.logo.darker (0.4f), 0, r.getBottom(), false);
        pg.addColour (0.45, l.logo.brighter (0.1f));
        g.setGradientFill (pg);
        g.fillRoundedRectangle (r, size * 0.25f);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawRoundedRectangle (r, size * 0.25f, 0.5f);
        }
        if (part == Part::art)
            return;
        g.setFont (f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawText (text, r, juce::Justification::centred, false);
        return;
    }
    if (part == Part::art)
        return;
    g.setFont (f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawText (text, r.translated (0.35f, 0.6f), juce::Justification::centred, false);
    g.setColour (l.logo);
    g.drawText (text, r, juce::Justification::centred, false);
}

const juce::StringArray& panelLabels()
{
    static const juce::StringArray labels { "GAIN", "BASS", "MIDDLE", "TREBLE", "PRESENCE", "MASTER" };
    return labels;
}

// Knob centres on a control panel (design units), and their radius.
std::vector<juce::Point<float>> panelKnobCentres (juce::Rectangle<float> r, int n)
{
    const float h = r.getHeight();
    const float x0 = r.getX() + h * 1.35f, x1 = r.getRight() - h * 1.6f;
    std::vector<juce::Point<float>> out;
    for (int i = 0; i < n; ++i)
        out.push_back ({ n > 1 ? x0 + (x1 - x0) * (float) i / (float) (n - 1) : (x0 + x1) / 2, r.getCentreY() + h * 0.1f });
    return out;
}
float panelKnobRadius (juce::Rectangle<float> r) { return juce::jmin (r.getHeight() * 0.27f, 5.2f); }

// The names printed above the panel knobs (drawn live, so they stay sharp at any size).
void panelText (juce::Graphics& g, juce::Rectangle<float> r, const Look& l, const juce::StringArray& labels)
{
    const float h = r.getHeight();
    const int n = labels.size();
    const auto centres = panelKnobCentres (r, n);
    const float spacing = n > 1 ? centres[1].x - centres[0].x : 40.0f;
    for (int i = 0; i < n; ++i)
    {
        float fs = juce::jmax (1.5f, h * 0.13f);
        auto font = juce::Font (juce::FontOptions ("Segoe UI", fs, juce::Font::bold)).withExtraKerningFactor (0.06f);
        while (fs > 1.5f && juce::GlyphArrangement::getStringWidth (font, labels[i]) > spacing * 0.88f)
            font = juce::Font (juce::FontOptions ("Segoe UI", fs -= 0.2f, juce::Font::bold)).withExtraKerningFactor (0.06f);
        g.setFont (font);
        g.setColour (l.panelInk.withAlpha (0.9f));
        g.drawText (labels[i], juce::Rectangle<float> (spacing, h * 0.22f).withCentre ({ centres[(size_t) i].x, r.getY() + h * 0.17f }),
                    juce::Justification::centred, false);
    }
}

// Control panel: print, knobs, input jacks, switches and the pilot jewel.
void controlPanel (juce::Graphics& g, juce::Rectangle<float> r, const Look& l, const juce::StringArray& labels, bool active, juce::Colour jewelCol, int seed, bool knobs)
{
    juce::Path p;
    p.addRoundedRectangle (r, 1.5f);
    juce::ColourGradient pg (l.panel.brighter (0.3f), 0, r.getY(), l.panel.darker (0.25f), 0, r.getBottom(), false);
    pg.addColour (0.4, l.panel.brighter (0.08f));
    g.setGradientFill (pg);
    g.fillPath (p);
    g.saveState();
    g.reduceClipRegion (p);
    if (l.brushedPanel)
    {
        juce::Random rnd (seed);
        for (float x = r.getX(); x < r.getRight(); x += 0.7f)
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.05f));
            g.drawLine (x, r.getY(), x + 0.4f, r.getBottom(), 0.4f);
        }
    }
    // scratches
    juce::Random wr (seed + 3);
    for (int i = 0; i < 6; ++i)
    {
        const float x = r.getX() + wr.nextFloat() * r.getWidth(), y = r.getY() + wr.nextFloat() * r.getHeight();
        const float len = 2.0f + wr.nextFloat() * 8.0f, a = wr.nextFloat() * 3.14f;
        g.setColour (juce::Colours::white.withAlpha (0.15f));
        g.drawLine (x, y, x + std::cos (a) * len, y + std::sin (a) * len, 0.25f);
    }
    g.restoreState();
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.strokePath (p, juce::PathStrokeType (0.7f));
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.drawLine (r.getX() + 1, r.getY() + 0.6f, r.getRight() - 1, r.getY() + 0.6f, 0.4f);

    const float h = r.getHeight();
    const float kr = panelKnobRadius (r);
    // input jacks on the left
    inputJack (g, { r.getX() + h * 0.35f, r.getCentreY() - h * 0.12f }, h * 0.12f);
    inputJack (g, { r.getX() + h * 0.75f, r.getCentreY() - h * 0.12f }, h * 0.12f);
    // knobs with their names printed above
    const int n = labels.size();
    const auto centres = panelKnobCentres (r, n);
    const float spacing = n > 1 ? centres[1].x - centres[0].x : 40.0f;
    for (int i = 0; i < n; ++i)
    {
        const auto c = centres[(size_t) i];
        const float x = c.x;
        juce::ignoreUnused (x, spacing);
        if (knobs)
            knob (g, c, kr, l, 0.5f);
    }
    // power / standby + jewel
    toggleSwitch (g, { r.getRight() - h * 1.15f, r.getCentreY() + h * 0.08f }, h * 0.08f, active);
    toggleSwitch (g, { r.getRight() - h * 0.8f, r.getCentreY() + h * 0.08f }, h * 0.08f, active);
    jewel (g, { r.getRight() - h * 0.38f, r.getCentreY() }, h * 0.13f, active, jewelCol);
}

void plasticCorner (juce::Graphics& g, juce::Point<float> corner, float s, int quadrant)
{
    // quadrant: 0 TL, 1 TR, 2 BL, 3 BR
    const float sx = (quadrant == 1 || quadrant == 3) ? -1.0f : 1.0f, sy = (quadrant >= 2) ? -1.0f : 1.0f;
    juce::Path p;
    p.startNewSubPath (corner);
    p.lineTo (corner.x + sx * s, corner.y);
    p.quadraticTo (corner.x + sx * s * 0.75f, corner.y + sy * s * 0.75f, corner.x, corner.y + sy * s);
    p.closeSubPath();
    g.setGradientFill (juce::ColourGradient (hex (0xff4a4a4a), corner.x, corner.y, hex (0xff0c0c0c), corner.x + sx * s, corner.y + sy * s, false));
    g.fillPath (p);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.strokePath (p, juce::PathStrokeType (0.4f));
}

void metalCorner (juce::Graphics& g, juce::Point<float> corner, float s, int quadrant)
{
    const float sx = (quadrant == 1 || quadrant == 3) ? -1.0f : 1.0f, sy = (quadrant >= 2) ? -1.0f : 1.0f;
    const juce::Rectangle<float> r (juce::jmin (corner.x, corner.x + sx * s), juce::jmin (corner.y, corner.y + sy * s), s, s);
    juce::Path p;
    p.addRoundedRectangle (r.getX(), r.getY(), s, s, s * 0.3f, s * 0.3f, quadrant == 0, quadrant == 1, quadrant == 2, quadrant == 3);
    juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 2, { 0, 1 }).drawForPath (g, p);
    juce::ColourGradient cg (hex (0xfff2f2f2), r.getX(), r.getY(), hex (0xff6a6a6a), r.getRight(), r.getBottom(), false);
    cg.addColour (0.45, hex (0xffb8b8b8));
    g.setGradientFill (cg);
    g.fillPath (p);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.strokePath (p, juce::PathStrokeType (0.5f));
    screwHead (g, r.getCentre().translated (sx * s * 0.08f, sy * s * 0.08f), s * 0.14f);
}

void corners (juce::Graphics& g, juce::Rectangle<float> body, const Look& l, float s)
{
    const juce::Point<float> pts[] { body.getTopLeft(), body.getTopRight(), body.getBottomLeft(), body.getBottomRight() };
    for (int q = 0; q < 4; ++q)
    {
        if (l.corners == Corners::plastic) plasticCorner (g, pts[q], s, q);
        else if (l.corners == Corners::metal) metalCorner (g, pts[q], s, q);
    }
}

void handle (juce::Graphics& g, float cx, float top, float bodyTop, float w)
{
    for (float x : { cx - w / 2 - 3, cx + w / 2 - 3 }) // end caps
    {
        const juce::Rectangle<float> cap (x, bodyTop - 4, 6, 5);
        g.setGradientFill (juce::ColourGradient (hex (0xffe8e8e8), cap.getX(), cap.getY(), hex (0xff5a5a5a), cap.getRight(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 1.2f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (cap, 1.2f, 0.4f);
    }
    juce::Path strap;
    strap.startNewSubPath (cx - w / 2, bodyTop - 2);
    strap.cubicTo (cx - w / 2 + 4, top, cx + w / 2 - 4, top, cx + w / 2, bodyTop - 2);
    juce::Path thick;
    juce::PathStrokeType (4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (thick, strap);
    juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 3, { 0, 2 }).drawForPath (g, thick);
    g.setGradientFill (juce::ColourGradient (hex (0xff3a3532), cx, top, hex (0xff121110), cx, top + 5, false));
    g.fillPath (thick);
    juce::Path stitch;
    const float dashes[] = { 1.0f, 0.9f };
    juce::PathStrokeType (0.3f).createDashedStroke (stitch, strap, dashes, 2);
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.fillPath (stitch);
}

void feet (juce::Graphics& g, juce::Rectangle<float> body)
{
    for (float x : { body.getX() + 10, body.getRight() - 22 })
    {
        const juce::Rectangle<float> f (x, body.getBottom() - 0.5f, 12, 4);
        g.setGradientFill (juce::ColourGradient (hex (0xff3a3a3a), 0, f.getY(), hex (0xff080808), 0, f.getBottom(), false));
        g.fillRoundedRectangle (f, 1.5f);
    }
}

juce::AffineTransform fit (juce::Rectangle<float> area, float w, float h)
{
    const float s = juce::jmin (area.getWidth() / w, area.getHeight() / h);
    return juce::AffineTransform::translation (-w / 2, -h / 2).scaled (s).translated (area.getCentre());
}

// Draws painter (design box W x H) fitted into area through an image cache.
void drawCached (juce::Graphics& g, juce::Rectangle<float> area, float W, float H, const juce::String& key, float alpha,
                 const std::function<void (juce::Graphics&)>& painter)
{
    const float s = juce::jmin (area.getWidth() / W, area.getHeight() / H);
    if (s <= 0.0f)
        return;
    constexpr float pad = 16.0f; // shadow room
    const float px = s * g.getInternalContext().getPhysicalPixelScaleFactor();
    static std::map<juce::String, juce::Image> cache;
    const auto k = key + "|" + juce::String (juce::roundToInt (px * 1000.0f));
    auto it = cache.find (k);
    if (it == cache.end())
    {
        if (cache.size() > 300)
            cache.clear();
        juce::Image img (juce::Image::ARGB, juce::jmax (1, (int) std::ceil ((W + pad * 2) * px)), juce::jmax (1, (int) std::ceil ((H + pad * 2) * px)), true);
        {
            juce::Graphics ig (img);
            ig.addTransform (juce::AffineTransform::translation (pad, pad).scaled (px));
            painter (ig);
        }
        it = cache.emplace (k, img).first;
    }
    // one image pixel lands on one device pixel, at a whole-pixel position: no resampling blur
    const float phys = px / s;
    auto origin = juce::Point<float> (-pad, -pad).transformedBy (fit (area, W, H));
    origin = { std::round (origin.x * phys) / phys, std::round (origin.y * phys) / phys };
    g.saveState();
    g.setOpacity (alpha);
    g.drawImageTransformed (it->second, juce::AffineTransform::scale (1.0f / phys).translated (origin));
    g.restoreState();
}

// Nudges area so the cached picture's corner lands on a whole device pixel: the live overlay
// (knobs, print) then lines up exactly with the art.
juce::Rectangle<float> snapArea (juce::Graphics& g, juce::Rectangle<float> area, float W, float H)
{
    const float s = juce::jmin (area.getWidth() / W, area.getHeight() / H);
    if (s <= 0.0f)
        return area;
    const float phys = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto o = juce::Point<float> (-16.0f, -16.0f).transformedBy (fit (area, W, H));
    return area.translated (std::round (o.x * phys) / phys - o.x, std::round (o.y * phys) / phys - o.y);
}

void emptySlot (juce::Graphics& g, juce::Rectangle<float> area, float W, float H, juce::Rectangle<float> body, const char* text)
{
    g.saveState();
    g.addTransform (fit (area, W, H));
    juce::Path p;
    p.addRoundedRectangle (body, 7.0f);
    dashedOutline (g, p, hex (0xffa3968a).withAlpha (0.7f));
    g.setColour (hex (0xffa3968a).withAlpha (0.7f));
    g.setFont (juce::FontOptions (juce::jmin (22.0f, body.getHeight() * 0.25f), juce::Font::bold));
    g.drawText (text, body, juce::Justification::centred);
    g.restoreState();
}
} // namespace

AmpLook ampLookFor (const juce::String& name)
{
    const auto n = name.toUpperCase();
    auto has = [&n] (std::initializer_list<const char*> keys)
    {
        for (auto* k : keys) if (n.contains (k)) return true;
        return false;
    };
    if (has ({ "TWEED", "BASSMAN", "5E3", "5F6", "CHAMP" })) return AmpLook::tweed;
    if (has ({ "ORANGE", "ROCKERVERB", "OR120", "OR50", "TINY TERROR" })) return AmpLook::orange;
    if (has ({ "VOX", "AC30", "AC15", "AC-30" })) return AmpLook::vox;
    if (has ({ "MESA", "RECT", "5150", "EVH", "6505", "PEAVEY", "DIEZEL", "ENGL", "BOGNER", "FRIEDMAN", "FMAN", "SOLDANO", "SLO", "MARK IV", "MARK V" })) return AmpLook::modern;
    if (has ({ "MARSH", "JCM", "PLEXI", "JTM", "SUPER LEAD", "1959", "2203", "800", "JVM", "SILVER JUB" })) return AmpLook::british;
    if (has ({ "DUMBLE", "TWO ROCK", "TWO-ROCK", "MATCH", "DR Z", "DR.Z", "KOCH", "BOUTIQUE" })) return AmpLook::boutique;
    if (has ({ "TWIN", "DELUXE", "PRINCETON", "FENDER", "BF_", "BF ", "BLACKFACE", "SUPER REVERB", "VIBROLUX", "SILVERFACE" })) return AmpLook::blackface;
    // otherwise: a stable pick from the name
    static constexpr AmpLook pool[] = { AmpLook::blackface, AmpLook::british, AmpLook::modern, AmpLook::boutique };
    return pool[(size_t) (std::abs (n.hashCode()) % 4)];
}

namespace
{
// Where everything sits on an amp, in design units.
struct AmpGeom
{
    float W, H;
    juce::Rectangle<float> body, inner, grille, panel;
};

AmpGeom ampGeom (const Look& l)
{
    AmpGeom g;
    g.W = l.head ? 210.0f : 200.0f;
    g.H = l.head ? 112.0f : 156.0f;
    g.body = l.head ? juce::Rectangle<float> (5, 16, 200, 92) : juce::Rectangle<float> (5, 16, 190, 136);
    g.inner = g.body.reduced (9.0f, 8.0f);
    if (l.head)
    {
        g.grille = g.inner.withHeight (g.inner.getHeight() * 0.54f);
        g.panel = g.inner.withTrimmedTop (g.inner.getHeight() * 0.58f);
    }
    else
    {
        g.panel = g.inner.withHeight (24.0f);
        g.grille = g.inner.withTrimmedTop (29.0f);
    }
    return g;
}
} // namespace

const juce::StringArray& ampKnobParams()
{
    static const juce::StringArray ids { "input", "bass", "mid", "treble", "presence", "output" };
    return ids;
}

std::vector<AmpKnobSpot> ampKnobSpots (juce::Rectangle<float> area, const juce::String& name)
{
    const auto l = lookOf (ampLookFor (name));
    const auto geo = ampGeom (l);
    const auto t = fit (area, geo.W, geo.H);
    const float s = juce::jmin (area.getWidth() / geo.W, area.getHeight() / geo.H);
    std::vector<AmpKnobSpot> out;
    const auto centres = panelKnobCentres (geo.panel, panelLabels().size());
    for (size_t i = 0; i < centres.size(); ++i)
        out.push_back ({ ampKnobParams()[(int) i], centres[i].transformedBy (t), panelKnobRadius (geo.panel) * s });
    return out;
}

AmpKnobSpot ampPowerSpot (juce::Rectangle<float> area, const juce::String& name)
{
    const auto l = lookOf (ampLookFor (name));
    const auto geo = ampGeom (l);
    const auto t = fit (area, geo.W, geo.H);
    const float s = juce::jmin (area.getWidth() / geo.W, area.getHeight() / geo.H);
    const auto& r = geo.panel;
    const float h = r.getHeight();
    // power / standby switches and the jewel, as drawn by controlPanel
    return { {}, juce::Point<float> (r.getRight() - h * 0.75f, r.getCentreY()).transformedBy (t), h * 0.55f * s };
}

void paintAmp (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& name, bool active, bool empty, const std::vector<float>* knobNorms)
{
    const auto look = ampLookFor (name);
    const auto l = lookOf (look);
    const auto geo = ampGeom (l);
    const float W = geo.W, H = geo.H;
    const auto body = geo.body;
    if (empty)
    {
        emptySlot (g, area, W, H, body, "AMP");
        return;
    }
    area = snapArea (g, area, W, H);
    const int seed = (int) look * 101 + 7;
    const bool liveKnobs = knobNorms != nullptr;
    const juce::String key = "amp|" + juce::String ((int) look) + "|" + (active ? "1" : "0") + (liveKnobs ? "|live" : "");

    drawCached (g, area, W, H, key, active ? 1.0f : 0.45f, [=] (juce::Graphics& ag)
    {
        const float corner = look == AmpLook::tweed ? 13.0f : 6.0f;
        juce::Path shell;
        shell.addRoundedRectangle (body, corner);
        dropShadow (ag, shell);
        feet (ag, body);
        tolex (ag, shell, l, seed);
        handle (ag, body.getCentreX(), 4.0f, body.getY(), l.head ? 54.0f : 58.0f);

        const auto jewelCol = look == AmpLook::blackface || look == AmpLook::british ? hex (0xffe0402c) : hex (0xffe8b53c);
        const auto& grille = geo.grille;
        const auto& panel = geo.panel;
        if (l.head)
        {
            if (l.piped) piping (ag, geo.inner.expanded (2.5f), 3.0f, l.piping);
            grilleCloth (ag, grille, l, 0, 0, seed); // no speakers in a head
            logo (ag, grille.getCentre(), grille.getHeight() * 0.24f, l, look == AmpLook::modern, grille.getWidth() * 0.7f, Part::art);
            controlPanel (ag, panel, l, panelLabels(), active, jewelCol, seed, ! liveKnobs);
        }
        else
        {
            if (l.piped) piping (ag, grille.expanded (2.5f), 3.0f, l.piping);
            controlPanel (ag, panel, l, panelLabels(), active, jewelCol, seed, ! liveKnobs);
            if (look == AmpLook::blackface) // chrome strip under the panel
            {
                ag.setGradientFill (juce::ColourGradient (hex (0xfff0f0f0), 0, panel.getBottom(), hex (0xff6a6a6a), 0, panel.getBottom() + 2, false));
                ag.fillRect (panel.getX(), panel.getBottom() + 0.5f, panel.getWidth(), 1.8f);
            }
            grilleCloth (ag, grille, l, l.speakers, 1, seed);
            logo (ag, { grille.getCentreX(), grille.getY() + 11 }, 8.0f, l, look == AmpLook::vox, grille.getWidth() * 0.6f, Part::art);
        }
        corners (ag, body, l, 11.0f);
    });

    // drawn live over the cached art: the print (sharp at any size) and the knobs at their values
    g.saveState();
    g.addTransform (fit (area, W, H));
    if (! active) g.beginTransparencyLayer (0.45f);
    if (l.head)
        logo (g, geo.grille.getCentre(), geo.grille.getHeight() * 0.24f, l, look == AmpLook::modern, geo.grille.getWidth() * 0.7f, Part::text);
    else
        logo (g, { geo.grille.getCentreX(), geo.grille.getY() + 11 }, 8.0f, l, look == AmpLook::vox, geo.grille.getWidth() * 0.6f, Part::text);
    panelText (g, geo.panel, l, panelLabels());
    if (liveKnobs)
    {
        const auto centres = panelKnobCentres (geo.panel, panelLabels().size());
        for (size_t i = 0; i < centres.size(); ++i)
            knob (g, centres[i], panelKnobRadius (geo.panel), l, i < knobNorms->size() ? (*knobNorms)[i] : 0.5f);
    }
    if (! active) g.endTransparencyLayer();
    g.restoreState();
}

void paintCab (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& name, bool active, bool empty)
{
    const auto n = name.toUpperCase();
    const int speakers = n.contains ("1X12") || n.contains ("1X10") ? 1 : n.contains ("2X12") || n.contains ("2X10") ? 2 : 4;
    const auto look = ampLookFor (name);
    auto l = lookOf (look);
    if (l.corners == Corners::none) l.corners = Corners::metal;
    const float W = speakers == 4 ? 172.0f : speakers == 2 ? 204.0f : 150.0f;
    const float H = speakers == 4 ? 176.0f : speakers == 2 ? 128.0f : 140.0f;
    const juce::Rectangle<float> body (4, 4, W - 8, H - 10);
    if (empty)
    {
        emptySlot (g, area, W, H, body, "CAB");
        return;
    }
    area = snapArea (g, area, W, H);
    const int seed = (int) look * 37 + speakers;
    const juce::String key = "cab|" + juce::String ((int) look) + "|" + juce::String (speakers) + "|" + (active ? "1" : "0");

    drawCached (g, area, W, H, key, active ? 1.0f : 0.45f, [=] (juce::Graphics& cg)
    {
        juce::Path shell;
        shell.addRoundedRectangle (body, look == AmpLook::tweed ? 12.0f : 5.0f);
        dropShadow (cg, shell);
        feet (cg, body);
        tolex (cg, shell, l, seed);
        const auto grille = body.reduced (11.0f);
        if (l.piped || look == AmpLook::british) piping (cg, grille.expanded (3.0f), 3.0f, l.piping);
        const int cols = speakers == 1 ? 1 : 2, rows = speakers == 4 ? 2 : 1;
        grilleCloth (cg, grille, l, cols, rows, seed);
        if (look == AmpLook::vox)
            logo (cg, { grille.getCentreX(), grille.getY() + 10 }, 8.0f, l, true, grille.getWidth() * 0.6f, Part::art);
        else
            logo (cg, { grille.getCentreX(), grille.getY() + 11 }, 8.0f, l, look == AmpLook::modern, grille.getWidth() * 0.6f, Part::art);
        corners (cg, body, l, 13.0f);
    });

    const auto grille = body.reduced (11.0f); // print drawn live, always crisp
    g.saveState();
    g.addTransform (fit (area, W, H));
    if (! active) g.beginTransparencyLayer (0.45f);
    if (look == AmpLook::vox)
        logo (g, { grille.getCentreX(), grille.getY() + 10 }, 8.0f, l, true, grille.getWidth() * 0.6f, Part::text);
    else
        logo (g, { grille.getCentreX(), grille.getY() + 11 }, 8.0f, l, look == AmpLook::modern, grille.getWidth() * 0.6f, Part::text);
    if (! active) g.endTransparencyLayer();
    g.restoreState();
}

} // namespace vfx::ui
