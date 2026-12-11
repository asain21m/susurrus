#include "Ornaments.h"

#include <map>

namespace vfx::ui::ornaments
{
namespace
{
using P = juce::Point<float>;
constexpr float pi = juce::MathConstants<float>::pi;

float rnd (int seed, int i) noexcept
{
    uint32_t h = (uint32_t) seed * 2654435761u + (uint32_t) i * 40503u;
    h = (h ^ (h >> 15)) * 2246822519u;
    return (float) ((h ^ (h >> 13)) & 0xffff) / 65535.0f;
}

// pointed leaf with a centre vein, base at origin, pointing along +x
juce::Path leafPath (float len, float width)
{
    juce::Path p;
    p.startNewSubPath (0, 0);
    p.cubicTo (len * 0.3f, -width, len * 0.75f, -width * 0.8f, len, 0);
    p.cubicTo (len * 0.75f, width * 0.8f, len * 0.3f, width, 0, 0);
    p.closeSubPath();
    return p;
}

void leaf (juce::Graphics& g, P at, float angle, float len, const Inks& k)
{
    const auto t = juce::AffineTransform::rotation (angle).translated (at);
    g.setColour (k.leaf);
    g.fillPath (leafPath (len, len * 0.36f), t);
    juce::Path vein;
    vein.startNewSubPath (len * 0.1f, 0);
    vein.quadraticTo (len * 0.5f, -len * 0.04f, len * 0.85f, 0);
    g.setColour (k.stem.withMultipliedAlpha (0.8f));
    g.strokePath (vein, juce::PathStrokeType (juce::jmax (0.5f, len * 0.05f)), t);
}

void flower (juce::Graphics& g, P c, float r, int petals, float rot, const Inks& k)
{
    for (int i = 0; i < petals; ++i)
    {
        const float a = rot + 2.0f * pi * (float) i / (float) petals;
        juce::Path pe;
        pe.addEllipse (-r * 0.28f, -r, r * 0.56f, r * 0.82f);
        g.setColour (k.flower);
        g.fillPath (pe, juce::AffineTransform::rotation (a).translated (c));
    }
    g.setColour (k.centre);
    g.fillEllipse (c.x - r * 0.3f, c.y - r * 0.3f, r * 0.6f, r * 0.6f);
}

// points of a curve whose turning rate grows towards the end (a vine that rolls into a spiral)
std::vector<P> curlPoints (P start, float angle, float length, float curl, int steps = 48)
{
    std::vector<P> pts;
    pts.reserve ((size_t) steps + 1);
    P p = start;
    float h = angle;
    const float ds = length / (float) steps;
    pts.push_back (p);
    for (int i = 1; i <= steps; ++i)
    {
        const float t = (float) i / (float) steps;
        h += curl * (0.6f + 7.0f * t * t * t) / (float) steps;
        p += P (std::cos (h), std::sin (h)) * ds * (1.0f - 0.45f * t);
        pts.push_back (p);
    }
    return pts;
}

float headingAt (const std::vector<P>& pts, size_t i)
{
    const auto a = pts[i > 0 ? i - 1 : 0], b = pts[std::min (i + 1, pts.size() - 1)];
    return std::atan2 (b.y - a.y, b.x - a.x);
}
} // namespace

Inks uiInks()
{
    return { juce::Colour (0xff6f7d4c), juce::Colour (0xff8a9a5e), juce::Colour (0xffd08a5a), juce::Colour (0xffefe2c6) };
}

Inks decalInks (juce::Colour body, juce::Colour ink)
{
    // painted in the pedal's own family: a darker or lighter shade of the body, flowers in its ink
    const bool light = body.getPerceivedBrightness() > 0.5f;
    const auto shade = light ? body.darker (0.55f) : body.brighter (0.75f);
    return { shade.withAlpha (0.9f), shade.withAlpha (0.75f), ink.interpolatedWith (shade, 0.4f).withAlpha (0.85f), body.withAlpha (0.95f) };
}

void spray (juce::Graphics& g, P start, float angle, float length, float curl, float scale, const Inks& k, int seed, bool flowerAtEnd)
{
    const auto pts = curlPoints (start, angle, length, curl);
    juce::Path stem;
    stem.startNewSubPath (pts[0]);
    for (size_t i = 1; i < pts.size(); ++i)
        stem.lineTo (pts[i]);
    g.setColour (k.stem);
    g.strokePath (stem, juce::PathStrokeType (1.3f * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // leaves in pairs that shrink along the vine
    const float sgn = curl >= 0 ? 1.0f : -1.0f;
    int n = 0;
    for (float t : { 0.16f, 0.32f, 0.48f, 0.62f })
    {
        const size_t i = (size_t) (t * (float) (pts.size() - 1));
        const float h = headingAt (pts, i);
        const float len = length * (0.2f - 0.12f * t) * (0.85f + 0.3f * rnd (seed, n));
        const float side = (n % 2 == 0 ? -1.0f : 1.0f) * sgn;
        leaf (g, pts[i], h + side * (0.75f + 0.2f * rnd (seed, n + 9)), len, k);
        ++n;
    }
    // a side tendril with a bud
    {
        const size_t i = (size_t) (0.38f * (float) (pts.size() - 1));
        const auto tp = curlPoints (pts[i], headingAt (pts, i) - sgn * 0.9f, length * 0.28f, -curl * 1.3f, 20);
        juce::Path tendril;
        tendril.startNewSubPath (tp[0]);
        for (auto& q : tp) tendril.lineTo (q);
        g.setColour (k.stem);
        g.strokePath (tendril, juce::PathStrokeType (0.8f * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (k.flower);
        const auto b = tp[tp.size() / 2];
        g.fillEllipse (b.x - 1.6f * scale, b.y - 1.6f * scale, 3.2f * scale, 3.2f * scale);
    }
    if (flowerAtEnd)
    {
        const size_t i = (size_t) (0.78f * (float) (pts.size() - 1));
        flower (g, pts[i], length * 0.09f, 5 + (seed & 1), headingAt (pts, i), k);
    }
}

void cornerFlourish (juce::Graphics& g, juce::Rectangle<float> r, int corner, float size, const Inks& k, int seed)
{
    const P c = corner == 0 ? r.getTopLeft() : corner == 1 ? r.getTopRight() : corner == 2 ? r.getBottomRight() : r.getBottomLeft();
    // the two edge directions out of the corner, clockwise order
    const float a0 = (float) corner * pi * 0.5f; // 0: along +x for top-left
    const float a1 = a0 + pi * 0.5f;
    const float s = size / 90.0f;
    spray (g, c, a0, size, 1.6f, s, k, seed, true);              // along the first edge, curling inward
    spray (g, c, a1, size * 0.8f, -1.6f, s, k, seed + 3, true);  // along the second edge
    flower (g, c + P (std::cos (a0 + pi * 0.25f), std::sin (a0 + pi * 0.25f)) * size * 0.14f, size * 0.09f, 6, 0.3f, k);
}

void vineBand (juce::Graphics& g, juce::Rectangle<float> r, const Inks& k, int seed)
{
    const float amp = r.getHeight() * 0.22f, cy = r.getCentreY();
    const float wave = r.getHeight() * 2.2f;
    juce::Path stem;
    constexpr int steps = 200;
    for (int i = 0; i <= steps; ++i)
    {
        const float x = r.getX() + r.getWidth() * (float) i / (float) steps;
        const P q { x, cy + amp * std::sin ((x - r.getX()) / wave * 2.0f * pi) };
        if (i == 0) stem.startNewSubPath (q); else stem.lineTo (q);
    }
    g.setColour (k.stem);
    g.strokePath (stem, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    int n = 0;
    for (float x = r.getX() + wave * 0.25f; x < r.getRight() - wave * 0.2f; x += wave * 0.5f, ++n)
    {
        const bool up = n % 2 == 0;
        const P peak { x, cy + amp * (up ? 1.0f : -1.0f) };
        // curl off each crest into the free space, with a flower
        spray (g, peak, up ? -pi * 0.5f + 0.4f : pi * 0.5f - 0.4f, r.getHeight() * 0.62f, up ? 2.2f : -2.2f,
               r.getHeight() / 60.0f, k, seed + n, n % 2 == 0);
        leaf (g, { x + wave * 0.25f, cy }, up ? 0.9f : -0.9f, r.getHeight() * 0.22f, k);
    }
}

void branch (juce::Graphics& g, P start, float angle, float length, float scale, const Inks& k, int seed)
{
    // stem: heading wanders on two slow sines, so no two branches look alike
    constexpr int steps = 90;
    std::vector<P> pts;
    pts.reserve (steps + 1);
    P p = start;
    pts.push_back (p);
    const float ph1 = rnd (seed, 1) * 6.28f, ph2 = rnd (seed, 2) * 6.28f;
    for (int i = 1; i <= steps; ++i)
    {
        const float t = (float) i / (float) steps;
        const float h = angle + 0.32f * std::sin (t * 7.5f + ph1) + 0.14f * std::sin (t * 17.0f + ph2);
        p += P (std::cos (h), std::sin (h)) * (length / (float) steps);
        pts.push_back (p);
    }
    for (int i = 1; i <= steps; ++i) // tapering stroke
    {
        const float t = (float) i / (float) steps;
        g.setColour (k.stem);
        g.drawLine ({ pts[(size_t) i - 1], pts[(size_t) i] }, juce::jmax (0.6f, (2.4f - 1.7f * t) * scale));
    }
    auto headingAtI = [&] (int i) { return headingAt (pts, (size_t) juce::jlimit (0, steps, i)); };

    // side sprays first (under the leaves), alternating up / down
    int n = 0;
    for (float t : { 0.22f, 0.47f, 0.7f })
    {
        const int i = (int) (t * steps);
        const float side = (n % 2 == 0 ? -1.0f : 1.0f);
        spray (g, pts[(size_t) i], headingAtI (i) + side * (0.85f + 0.3f * rnd (seed, 10 + n)), length * (0.26f - 0.06f * t),
               side * 2.0f, scale * 0.75f, k, seed + 20 + n, n != 1);
        ++n;
    }
    // leaves along the stem, shrinking towards the tip
    const int leaves = juce::jmax (6, (int) (length / (16.0f * scale)));
    for (int j = 1; j < leaves; ++j)
    {
        const float t = (float) j / (float) leaves;
        const int i = (int) (t * steps);
        const float side = (j % 2 == 0 ? -1.0f : 1.0f);
        const float len = scale * (17.0f - 9.0f * t) * (0.8f + 0.4f * rnd (seed, 40 + j));
        leaf (g, pts[(size_t) i], headingAtI (i) + side * (0.7f + 0.35f * rnd (seed, 60 + j)), len, k);
    }
    // two flowers on short stalks, and a bud near the tip
    for (int f = 0; f < 2; ++f)
    {
        const int i = (int) ((0.34f + 0.3f * (float) f) * steps);
        const float side = f == 0 ? 1.0f : -1.0f;
        const float a = headingAtI (i) + side * 1.1f;
        const P c = pts[(size_t) i] + P (std::cos (a), std::sin (a)) * 9.0f * scale;
        g.setColour (k.stem);
        g.drawLine ({ pts[(size_t) i], c }, 0.9f * scale);
        flower (g, c, (6.5f - 1.5f * (float) f) * scale, 5 + f, a, k);
    }
    {
        const P tip = pts.back();
        const auto tp = curlPoints (tip, headingAtI (steps), length * 0.12f, 3.2f, 24);
        juce::Path tendril;
        tendril.startNewSubPath (tp[0]);
        for (auto& q : tp) tendril.lineTo (q);
        g.setColour (k.stem);
        g.strokePath (tendril, juce::PathStrokeType (0.8f * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (k.flower);
        const auto b = pts[(size_t) (steps * 9 / 10)];
        g.fillEllipse (b.x - 2.2f * scale, b.y - 2.2f * scale, 4.4f * scale, 4.4f * scale);
    }
}

void bouquet (juce::Graphics& g, P base, float angle, float size, const Inks& k, int seed)
{
    const int count = 3 + (int) (rnd (seed, 3) * 2.99f);
    const float s = size / 120.0f;
    for (int i = 0; i < count; ++i)
    {
        const float u = count == 1 ? 0.0f : (float) i / (float) (count - 1) - 0.5f; // -0.5 .. 0.5
        const float a = angle + u * 1.6f + (rnd (seed, 30 + i) - 0.5f) * 0.25f;
        const float len = size * (0.75f + 0.25f * (1.0f - std::abs (u) * 2.0f)) * (0.85f + 0.3f * rnd (seed, 50 + i));
        branch (g, base, a, len, s, k, seed * 7 + i);
    }
    // leaves at the foot and a big flower where the stems meet
    leaf (g, base, angle + pi * 0.5f + 0.4f, size * 0.16f, k);
    leaf (g, base, angle - pi * 0.5f - 0.4f, size * 0.16f, k);
    flower (g, base + P (std::cos (angle), std::sin (angle)) * size * 0.08f, size * 0.07f, 7, 0.2f, k);
}

juce::Image damaskTile (juce::Colour base, float dpi)
{
    static std::map<juce::String, juce::Image> cache;
    const auto key = base.toString() + "|" + juce::String (dpi, 2);
    if (auto it = cache.find (key); it != cache.end())
        return it->second;

    constexpr float T = 180.0f; // logical tile size
    const int px = juce::roundToInt (T * dpi);
    juce::Image img (juce::Image::ARGB, px, px, true);
    {
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (dpi));
        const bool dark = base.getPerceivedBrightness() < 0.5f;
        const auto tone = dark ? base.brighter (0.55f) : base.darker (0.45f);
        const auto ui = uiInks();
        const Inks k { tone.withAlpha (0.16f), ui.leaf.withAlpha (dark ? 0.16f : 0.2f), ui.flower.withAlpha (dark ? 0.18f : 0.2f), tone.withAlpha (0.14f) };
        // a motif at the tile centre and quarter motifs at the corners (drawn wrapped, so it tiles)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                const P o { (float) dx * T, (float) dy * T };
                for (auto c : { P (T * 0.5f, T * 0.5f) + o, P (0, 0) + o })
                {
                    if (c.x < -T * 0.6f || c.x > T * 1.6f || c.y < -T * 0.6f || c.y > T * 1.6f) continue;
                    for (int i = 0; i < 4; ++i)
                        spray (g, c, (float) i * pi * 0.5f + pi * 0.25f, T * 0.36f, (i % 2) ? 1.8f : -1.8f, 0.8f, k, 21 + i, i % 2 == 0);
                    flower (g, c, T * 0.05f, 8, 0.0f, k);
                }
            }
    }
    cache[key] = img;
    return img;
}

void fillDamask (juce::Graphics& g, juce::Rectangle<int> area, juce::Colour base)
{
    const float dpi = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto tile = damaskTile (base, dpi);
    g.saveState();
    g.reduceClipRegion (area);
    g.setTiledImageFill (tile, 0, 0, 1.0f);
    g.addTransform (juce::AffineTransform::scale (1.0f / dpi));
    g.fillRect (area.toFloat().transformedBy (juce::AffineTransform::scale (dpi)));
    g.restoreState();
}
} // namespace vfx::ui::ornaments
