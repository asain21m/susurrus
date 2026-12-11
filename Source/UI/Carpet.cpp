#include "Carpet.h"
#include "Ornaments.h"

#include <map>

namespace vfx::ui
{
namespace
{
using juce::Colour;
using P = juce::Point<float>;
namespace orn = vfx::ui::ornaments;
constexpr float pi = juce::MathConstants<float>::pi;

// Isfahan-style rug recoloured into the Susurrus palette: rust field, cream border, espresso and
// sage instead of navy, taupe and sand for the small florals.
const Colour field    { 0xff8a3a22 }, fieldDark { 0xff6e2c19 }, cream { 0xffe6d6b6 }, creamDark { 0xffcdb894 },
             espresso { 0xff2e1d14 }, brownMid  { 0xff5a3a28 }, sage  { 0xff6f7e56 }, sageDark  { 0xff4c5a3c },
             taupe    { 0xffad9c88 }, sand      { 0xffc9a274 }, slate { 0xff46505a };

float hash (int x, int y, int seed) noexcept
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + (uint32_t) seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}

// Scalloped outline between an ellipse and a diamond, with lobes.
juce::Path lobed (P c, float rx, float ry, int lobes, float depth, float diamond = 1.6f)
{
    juce::Path p;
    constexpr int steps = 360;
    for (int i = 0; i <= steps; ++i)
    {
        const float t = 2.0f * pi * (float) i / (float) steps;
        const float ct = std::cos (t), st = std::sin (t);
        const float r = std::pow (std::pow (std::abs (ct), diamond) + std::pow (std::abs (st), diamond), -1.0f / diamond);
        const float sc = 1.0f + depth * (0.5f + 0.5f * std::cos ((float) lobes * t));
        const P q { c.x + rx * r * ct * sc, c.y + ry * r * st * sc };
        if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
    }
    p.closeSubPath();
    return p;
}

void rosette (juce::Graphics& g, P c, float r, int petals, Colour petal, Colour centre, float rot = 0.0f)
{
    for (int i = 0; i < petals; ++i)
    {
        juce::Path pe;
        pe.addEllipse (-r * 0.24f, -r, r * 0.48f, r * 0.78f);
        g.setColour (petal);
        g.fillPath (pe, juce::AffineTransform::rotation (rot + 2.0f * pi * (float) i / (float) petals).translated (c));
    }
    g.setColour (centre);
    g.fillEllipse (c.x - r * 0.3f, c.y - r * 0.3f, r * 0.6f, r * 0.6f);
}

// Layered rosette: outer petals, inner petals, a dot - the "shah abbasi" flower of the field
void bigRosette (juce::Graphics& g, P c, float r, Colour a, Colour b, Colour dot, float rot)
{
    rosette (g, c, r, 8, a, b, rot);
    rosette (g, c, r * 0.55f, 6, b, dot, rot + 0.3f);
}

// Palmette: a fan of lobes opening along angle
void palmette (juce::Graphics& g, P c, float size, float angle, Colour fan, Colour inner, Colour base)
{
    const auto t = juce::AffineTransform::rotation (angle).translated (c);
    for (int pass = 0; pass < 2; ++pass)
    {
        const float s = pass == 0 ? size : size * 0.6f;
        g.setColour (pass == 0 ? fan : inner);
        for (int i = -2; i <= 2; ++i)
        {
            juce::Path lobe;
            lobe.addEllipse (0.0f, -s * 0.16f, s, s * 0.32f);
            g.fillPath (lobe, juce::AffineTransform::rotation ((float) i * 0.42f).followedBy (t));
        }
    }
    g.setColour (base);
    g.fillEllipse (c.x - size * 0.2f, c.y - size * 0.2f, size * 0.4f, size * 0.4f);
}

// The all-over field: vines underneath, then rosettes, palmettes and leaf pairs on a jittered grid.
// Drawn into one quadrant and mirrored, as a real rug's cartoon is.
void fieldPattern (juce::Graphics& g, juce::Rectangle<float> f, float unit, int seed)
{
    const auto c = f.getCentre();
    const auto quad = juce::Rectangle<float> (f.getX(), f.getY(), f.getWidth() * 0.5f + 1.0f, f.getHeight() * 0.5f + 1.0f);
    const orn::Inks vine { cream.withAlpha (0.8f), sage, sand, espresso };
    const orn::Inks vine2 { espresso.withAlpha (0.85f), sageDark, creamDark, field };
    for (int m = 0; m < 4; ++m)
    {
        g.saveState();
        const float sx = (m & 1) ? -1.0f : 1.0f, sy = (m & 2) ? -1.0f : 1.0f;
        g.addTransform (juce::AffineTransform::translation (-c.x, -c.y).scaled (sx, sy).translated (c.x, c.y));
        g.reduceClipRegion (quad.toNearestInt());
        const int cols = (int) std::ceil (quad.getWidth() / unit) + 1, rows = (int) std::ceil (quad.getHeight() / unit) + 1;
        // vines
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < cols; ++x)
            {
                const P p { f.getX() + ((float) x + 0.5f * (float) (y & 1)) * unit, f.getY() + (float) y * unit };
                orn::spray (g, p, hash (x, y, seed) * 2.0f * pi, unit * 1.25f, hash (x, y, seed + 1) > 0.5f ? 2.0f : -2.0f,
                            unit / 70.0f, (x + y) % 3 == 0 ? vine2 : vine, seed + x * 7 + y, false);
            }
        // motifs
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < cols; ++x)
            {
                const P p { f.getX() + ((float) x + 0.5f * (float) (y & 1)) * unit + (hash (x, y, seed + 2) - 0.5f) * unit * 0.25f,
                            f.getY() + (float) y * unit + unit * 0.5f + (hash (x, y, seed + 3) - 0.5f) * unit * 0.25f };
                const float h = hash (x, y, seed + 4);
                if (h < 0.34f)
                    bigRosette (g, p, unit * 0.3f, (x + y) % 2 ? cream : taupe, (x + y) % 2 ? espresso : slate, sand, h * 6.0f);
                else if (h < 0.68f)
                    palmette (g, p, unit * 0.36f, hash (x, y, seed + 5) * 2.0f * pi, (x % 2) ? espresso : sageDark, sand, cream);
                else
                {
                    rosette (g, p, unit * 0.17f, 6, sand, espresso, h);
                    rosette (g, p + P (unit * 0.32f, -unit * 0.2f), unit * 0.1f, 5, cream.withAlpha (0.9f), field.darker (0.2f), h);
                }
                // filler between the main motifs: small leaf-and-bud clusters, as dense as a city rug
                const P q = p + P (unit * 0.5f, unit * 0.45f);
                rosette (g, q, unit * 0.11f, 5, (x + y) % 2 ? creamDark : sage, espresso, h * 3.0f);
                palmette (g, q + P (-unit * 0.2f, unit * 0.12f), unit * 0.16f, h * 9.0f, espresso, field.brighter (0.2f), sand);
            }
        g.restoreState();
    }
}

void stripe (juce::Graphics& g, juce::Rectangle<float> outer, float w, Colour col, bool horizontalOnly)
{
    juce::Path ring;
    ring.addRectangle (outer);
    ring.addRectangle (horizontalOnly ? outer.reduced (0.0f, w) : outer.reduced (w));
    ring.setUsingNonZeroWinding (false);
    g.setColour (col);
    g.fillPath (ring);
}

// Motifs placed along the centre line of a band (rectangle ring), every `step`.
template <typename Fn>
void alongRing (juce::Rectangle<float> centreLine, float step, bool horizontalOnly, Fn&& fn)
{
    auto run = [&] (P a, P b, float angle)
    {
        const int n = juce::jmax (1, (int) std::round (a.getDistanceFrom (b) / step));
        for (int i = 0; i < n; ++i)
            fn (a + (b - a) * (((float) i + 0.5f) / (float) n), angle, i);
    };
    const auto r = centreLine;
    run (r.getTopLeft(), r.getTopRight(), pi * 0.5f);
    run (r.getBottomLeft(), r.getBottomRight(), -pi * 0.5f);
    if (! horizontalOnly)
    {
        run (r.getTopLeft(), r.getBottomLeft(), 0.0f);
        run (r.getTopRight(), r.getBottomRight(), pi);
    }
}

// Border system: espresso outer guard, wide cream main border with a meandering vine, palmettes
// pointing inward and rosettes, then a narrow espresso guard with a rosette chain. Returns the field.
juce::Rectangle<float> borders (juce::Graphics& g, juce::Rectangle<float> r, float band, bool horizontalOnly)
{
    auto shrink = [&] (juce::Rectangle<float> x, float d) { return horizontalOnly ? x.reduced (0.0f, d) : x.reduced (d); };
    const float guard = band * 0.22f, line = juce::jmax (1.0f, band * 0.035f);

    // outer guard: espresso with little sand dots
    stripe (g, r, guard, espresso, horizontalOnly);
    alongRing (shrink (r, guard * 0.5f), guard * 0.9f, horizontalOnly, [&] (P p, float, int i)
               { rosette (g, p, guard * 0.32f, 4, i % 2 ? sand : creamDark, field, 0.78f); });
    auto main = shrink (r, guard);
    stripe (g, main, line * 2.0f, field, horizontalOnly);
    main = shrink (main, line * 2.0f);

    // main border: dark walnut ground (no light edges), florals on top
    stripe (g, main, band, Colour (0xff3a2619), horizontalOnly);
    const auto mid = shrink (main, band * 0.5f);
    {
        // meander: a wavy vine along the band (drawn per side as a vine band)
        const orn::Inks k { sage.withAlpha (0.9f), sage, sand, espresso };
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip;
        clip.addRectangle (main);
        clip.addRectangle (shrink (main, band));
        clip.setUsingNonZeroWinding (false);
        g.reduceClipRegion (clip);
        orn::vineBand (g, { main.getX(), main.getY(), main.getWidth(), band }, k, 5);
        orn::vineBand (g, { main.getX(), main.getBottom() - band, main.getWidth(), band }, k, 9);
        if (! horizontalOnly)
        {
            for (float x : { main.getX(), main.getRight() - band })
            {
                juce::Graphics::ScopedSaveState s2 (g);
                const auto cx = x + band * 0.5f, cy = main.getCentreY();
                g.addTransform (juce::AffineTransform::rotation (pi * 0.5f, cx, cy));
                orn::vineBand (g, { cx - main.getHeight() * 0.5f, cy - band * 0.5f, main.getHeight(), band }, k, 13);
            }
        }
        // palmettes pointing into the field, rosettes between them
        alongRing (mid, band * 1.25f, horizontalOnly, [&] (P p, float inward, int i)
        {
            if (i % 2 == 0) palmette (g, p, band * 0.36f, inward, field, espresso, sand);
            else            bigRosette (g, p, band * 0.26f, taupe, field, sand, 0.2f);
        });
        // corner rosettes
        if (! horizontalOnly)
            for (auto c : { mid.getTopLeft(), mid.getTopRight(), mid.getBottomLeft(), mid.getBottomRight() })
                bigRosette (g, c, band * 0.34f, field, espresso, sand, 0.0f);
    }
    auto inner = shrink (main, band);
    stripe (g, inner, line * 2.0f, field, horizontalOnly);
    inner = shrink (inner, line * 2.0f);

    // inner guard: espresso with a rosette chain
    stripe (g, inner, guard, espresso, horizontalOnly);
    alongRing (shrink (inner, guard * 0.5f), guard * 1.1f, horizontalOnly, [&] (P p, float, int i)
               { rosette (g, p, guard * 0.36f, 6, i % 2 ? taupe : sand, field, 0.0f); });
    auto f = shrink (inner, guard);
    stripe (g, f, line, brownMid, horizontalOnly);
    return shrink (f, line);
}

// Small central medallion: lobed star rings with a rosette, and two little pendants
void medallion (juce::Graphics& g, P c, float r)
{
    for (float s : { -1.0f, 1.0f })
    {
        const P pc { c.x, c.y + s * r * 1.22f };
        g.setColour (cream);  g.fillPath (lobed (pc, r * 0.24f, r * 0.2f, 8, 0.12f));
        g.setColour (espresso); g.fillPath (lobed (pc, r * 0.17f, r * 0.14f, 8, 0.12f));
        rosette (g, pc, r * 0.1f, 6, sand, field);
    }
    g.setColour (espresso);  g.fillPath (lobed (c, r * 1.05f, r * 1.05f, 16, 0.1f, 1.35f));
    g.setColour (cream);     g.fillPath (lobed (c, r * 0.97f, r * 0.97f, 16, 0.1f, 1.35f));
    for (int i = 0; i < 16; ++i)
    {
        const float a = 2.0f * pi * (float) i / 16.0f;
        rosette (g, c + P (std::cos (a), std::sin (a)) * r * 0.8f, r * 0.1f, 5, i % 2 ? field : sageDark, espresso, a);
    }
    g.setColour (slate);     g.fillPath (lobed (c, r * 0.64f, r * 0.64f, 12, 0.12f, 1.2f));
    g.setColour (field);     g.fillPath (lobed (c, r * 0.56f, r * 0.56f, 12, 0.12f, 1.2f));
    bigRosette (g, c, r * 0.42f, cream, espresso, sand, 0.0f);
    rosette (g, c, r * 0.14f, 8, field.brighter (0.25f), cream);
}

// Pile: grain, fibre streaks along the warp, a little colour wander, then light and vignette.
void finish (juce::Image& img, float dpi, float darken, int seed)
{
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
    const float cx = (float) bd.width * 0.5f, cy = (float) bd.height * 0.48f;
    const float maxD = std::sqrt (cx * cx + cy * cy);
    const int knot = juce::jmax (1, juce::roundToInt (2.0f * dpi)); // one "knot" ~ 2 px
    for (int y = 0; y < bd.height; ++y)
        for (int x = 0; x < bd.width; ++x)
        {
            auto px = bd.getPixelColour (x, y);
            const float grain = (hash (x, y, seed) - 0.5f) * 0.10f;
            const float knotN = (hash (x / knot, y / knot, seed + 7) - 0.5f) * 0.12f;
            const float streak = (hash (x / knot, 0, seed + 3) - 0.5f) * 0.06f
                               + (hash (x / (knot * 9), y / (knot * 40), seed + 5) - 0.5f) * 0.08f; // worn patches
            const float n = grain + knotN + streak;
            px = n > 0 ? px.brighter (n * 1.6f) : px.darker (-n * 1.6f);
            const float d = std::sqrt ((x - cx) * (x - cx) + (y - cy) * (y - cy)) / maxD;
            const float light = juce::jlimit (0.0f, 1.0f, darken * (1.08f - 0.55f * d * d));
            bd.setPixelColour (x, y, Colour::fromFloatRGBA (px.getFloatRed() * light, px.getFloatGreen() * light,
                                                             px.getFloatBlue() * light, 1.0f));
        }
}
} // namespace

juce::Image carpetImage (CarpetStyle style, int width, int height, float dpi)
{
    static std::map<juce::String, juce::Image> cache;
    const auto key = juce::String ((int) style) + "|" + juce::String (width) + "x" + juce::String (height) + "|" + juce::String (dpi, 2);
    if (auto it = cache.find (key); it != cache.end())
        return it->second;
    if (cache.size() > 12)
        cache.clear();

    const int pw = juce::jmax (1, juce::roundToInt ((float) width * dpi)), ph = juce::jmax (1, juce::roundToInt ((float) height * dpi));
    juce::Image img (juce::Image::ARGB, pw, ph, true);
    {
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (dpi));
        const juce::Rectangle<float> r (0.0f, 0.0f, (float) width, (float) height);
        const bool runner = style == CarpetStyle::runner;
        const float band = runner ? juce::jlimit (12.0f, 20.0f, r.getHeight() * 0.12f)
                                  : juce::jlimit (22.0f, 54.0f, juce::jmin (r.getWidth(), r.getHeight()) * 0.1f);

        g.setColour (field);
        g.fillRect (r);
        // abrash: the field dye lighter in the middle, darker at the edges
        g.setGradientFill (juce::ColourGradient (field.brighter (0.1f), r.getCentreX(), r.getCentreY(), fieldDark, 0, 0, true));
        g.fillRect (r);
        const float unit = runner ? r.getHeight() * 0.24f : band * 0.95f;
        fieldPattern (g, r, unit, runner ? 7 : 3);
        if (! runner)
        {
            const float mr = juce::jmin (r.getWidth(), r.getHeight()) * 0.15f;
            // a quiet ground around the medallion so it reads
            g.setGradientFill (juce::ColourGradient (fieldDark.withAlpha (0.85f), r.getCentreX(), r.getCentreY(),
                                                     fieldDark.withAlpha (0.0f), r.getCentreX() + mr * 1.9f, r.getCentreY(), true));
            g.fillEllipse (r.getCentreX() - mr * 1.9f, r.getCentreY() - mr * 1.9f, mr * 3.8f, mr * 3.8f);
            medallion (g, r.getCentre(), mr);
        }
        borders (g, r, band, runner);
    }
    finish (img, dpi, style == CarpetStyle::runner ? 0.7f : 0.86f, style == CarpetStyle::runner ? 11 : 4);
    cache[key] = img;
    return img;
}

juce::Image wallImage (int width, int height, float dpi, float floorFrac)
{
    static std::map<juce::String, juce::Image> cache;
    const auto key = juce::String (width) + "x" + juce::String (height) + "|" + juce::String (dpi, 2) + "|" + juce::String (floorFrac, 3);
    if (auto it = cache.find (key); it != cache.end())
        return it->second;
    if (cache.size() > 8)
        cache.clear();

    // Plain studio backdrop in the interface's browns: a soft gradient, the UI's vine damask barely
    // there, a warm light from above and a darker floor band the gear stands on.
    const int pw = juce::jmax (1, juce::roundToInt ((float) width * dpi)), ph = juce::jmax (1, juce::roundToInt ((float) height * dpi));
    juce::Image img (juce::Image::ARGB, pw, ph, true);
    {
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (dpi));
        const float W = (float) width, H = (float) height, floorY = std::round (H * floorFrac);
        const Colour top { 0xff4a382b }, mid { 0xff3a2b20 }, low { 0xff241a13 };
        juce::ColourGradient back (top, 0, 0, low, 0, floorY, false);
        back.addColour (0.55, mid);
        g.setGradientFill (back);
        g.fillRect (0.0f, 0.0f, W, floorY);
        orn::fillDamask (g, juce::Rectangle<int> (0, 0, width, (int) floorY), mid);
        // floor band
        g.setGradientFill (juce::ColourGradient (Colour (0xff2a1f17), 0, floorY, Colour (0xff15100c), 0, H, false));
        g.fillRect (0.0f, floorY, W, H - floorY);
        g.setColour (Colour (0xff6a5240).withAlpha (0.35f)); // a faint lit edge where backdrop meets floor
        g.fillRect (0.0f, floorY - 1.0f, W, 1.0f);
    }

    {
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (dpi));
        const float lx = (float) width * 0.5f, ly = (float) height * 0.32f;
        g.setGradientFill (juce::ColourGradient (Colour (0xffffd9a8).withAlpha (0.18f), lx, ly, juce::Colours::transparentBlack, lx + (float) width * 0.45f, ly, true));
        g.fillRect (0, 0, width, height);
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, lx, ly, juce::Colours::black.withAlpha (0.45f), 0.0f, 0.0f, true));
        g.fillRect (0, 0, width, height);
    }
    cache[key] = img;
    return img;
}

} // namespace vfx::ui
