#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <tuple>
#include "BinaryData.h"

namespace vfx::ui
{

// Palette of the "Susurrus final" layout: warm dark browns, a peach accent, sage green for
// modulation / values, cream text.
namespace Colours
{
    const juce::Colour bg        { 0xff1e1611 }; // window ground, under the panels
    const juce::Colour panel     { 0xff34271f }; // panels (r = 12)
    const juce::Colour panelHi   { 0xff3f3026 }; // raised controls on a panel
    const juce::Colour field     { 0xff251b16 }; // inputs, wells, list rows (r = 9)
    const juce::Colour outline   { 0xff5c4638 }; // thin frames
    const juce::Colour text      { 0xffecdcc9 }; // primary text
    const juce::Colour textDim   { 0xff8f7b69 }; // secondary text
    const juce::Colour caption   { 0xffa8927d }; // small caps captions
    const juce::Colour accent    { 0xffe3a074 }; // logo, selection underline, active chips
    const juce::Colour good      { 0xff6fc08a }; // modulation, knob values, selected row
    const juce::Colour onGreen   { 0xff4fae78 }; // the active On button
    const juce::Colour warn      { 0xffe8b85e };
    const juce::Colour vine      { 0xff7d9b74 }; // logo leaf and whisper arcs
    const juce::Colour rugShade  { juce::uint8 (28), juce::uint8 (14), juce::uint8 (11), 0.45f }; // veil over the rugs
    const juce::Colour onDark    { 0xfff3ece0 }; // text on the rug / dark gear
    inline bool darkTheme() { return true; }
}

// ---------------------------------------------------------------------------
// Interface typeface: Nunito (SIL OFL 1.1, Resources/Fonts), embedded through BinaryData and
// handed out by VibeLookAndFeel::getTypefaceForFont. Pedal and amp art keep their Arial / Segoe faces.
inline juce::String uiFontName() { return "Nunito"; }

enum class Weight { regular, semiBold, extraBold };

inline juce::String weightStyle (Weight w)
{
    switch (w)
    {
        case Weight::semiBold:  return "SemiBold";
        case Weight::extraBold: return "ExtraBold";
        case Weight::regular:   break;
    }
    return "Regular";
}

// px = em size, as in the layout (title 22, captions 12-13, secondary 10.5-11)
inline juce::FontOptions uiFontOptions (float px, Weight w = Weight::regular)
{
    return juce::FontOptions().withName (uiFontName()).withStyle (weightStyle (w)).withPointHeight (px);
}
inline juce::Font uiFont (float px, Weight w = Weight::regular) { return juce::Font (uiFontOptions (px, w)); }
// small captions: set in capitals with a little tracking
inline juce::Font capsFont (float px, Weight w = Weight::semiBold) { return juce::Font (uiFontOptions (px, w).withKerningFactor (0.09f)); }

inline float uiTextWidth (const juce::Font& f, const juce::String& t) { return juce::GlyphArrangement::getStringWidth (f, t); }

// ---------------------------------------------------------------------------
// Depth and surfaces. Panels are cached images (base, grain, dark veil, thin frame) so paint()
// only blits; wells are the darker input colour with a soft inner shadow.
namespace depth
{
    inline void dropShadow (juce::Graphics& g, juce::Rectangle<float> r, float radius, int size = 16, float alpha = 0.6f)
    {
        juce::Path p;
        p.addRoundedRectangle (r, radius);
        juce::DropShadow (juce::Colours::black.withAlpha (alpha), size, { 0, size / 3 }).drawForPath (g, p);
    }

    // Grain: fine specks, soft mottling and faint creases, a tiled overlay of light and dark (cached).
    inline juce::Image textureTile()
    {
        static juce::Image tile = []
        {
            constexpr int N = 256;
            juce::Image img (juce::Image::ARGB, N, N, true);
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            auto h = [] (int x, int y, int s) noexcept
            {
                uint32_t v = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + (uint32_t) s * 2246822519u;
                v = (v ^ (v >> 13)) * 1274126177u;
                return (float) ((v ^ (v >> 16)) & 0xffff) / 65535.0f;
            };
            auto smooth = [&] (float x, float y, int cell, int s) // tileable value noise
            {
                const int cx = (int) std::floor (x / (float) cell), cy = (int) std::floor (y / (float) cell);
                const float fx = x / (float) cell - (float) cx, fy = y / (float) cell - (float) cy;
                const int m = N / cell;
                auto at = [&] (int i, int j) { return h (((i % m) + m) % m, ((j % m) + m) % m, s); };
                const float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
                return juce::jmap (sy, juce::jmap (sx, at (cx, cy), at (cx + 1, cy)), juce::jmap (sx, at (cx, cy + 1), at (cx + 1, cy + 1)));
            };
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x)
                {
                    const float grain = h (x, y, 3) - 0.5f;
                    const float mottle = smooth ((float) x, (float) y, 32, 5) - 0.5f;
                    const float crease = std::abs (smooth ((float) x, (float) y, 16, 9) - 0.5f) < 0.025f ? -0.6f : 0.0f;
                    const float v = grain * 0.9f + mottle * 0.8f + crease;
                    const auto c = v > 0 ? juce::Colours::white : juce::Colours::black;
                    bd.setPixelColour (x, y, c.withAlpha (juce::jlimit (0.0f, 1.0f, std::abs (v) * 0.11f)));
                }
            return img;
        }();
        return tile;
    }

    // grain over r (allocates a clip path: use it while building cached images)
    inline void texture (juce::Graphics& g, juce::Rectangle<float> r, float radius, float strength = 1.0f)
    {
        juce::Graphics::ScopedSaveState ss (g);
        if (radius > 0.0f)
        {
            juce::Path clip;
            clip.addRoundedRectangle (r, radius);
            g.reduceClipRegion (clip);
        }
        else
            g.reduceClipRegion (r.getSmallestIntegerContainer());
        g.setTiledImageFill (textureTile(), 0, 0, juce::jlimit (0.0f, 1.0f, strength));
        g.fillRect (r);
    }

    // a textured surface: base, grain, a dark veil so text on it reads (into a cached image)
    inline void surface (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour base, float veil = 0.16f)
    {
        g.setGradientFill (juce::ColourGradient (base.brighter (0.12f), 0, r.getY(), base.brighter (0.02f), 0, r.getBottom(), false));
        if (radius > 0.0f) g.fillRoundedRectangle (r, radius); else g.fillRect (r);
        texture (g, r, radius, 0.9f);
        g.setColour (juce::Colour (0xff140c08).withAlpha (veil));
        if (radius > 0.0f) g.fillRoundedRectangle (r, radius); else g.fillRect (r);
    }

    namespace detail
    {
        enum class Skin { panel, well };
        using Key = std::tuple<int, int, int, int, juce::uint32, int>; // skin, w, h, radius*4, colour, dpi*100

        inline juce::Image renderSkin (Skin skin, int w, int h, float radius, juce::Colour base, float dpi)
        {
            juce::Image img (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) w * dpi)),
                             juce::jmax (1, juce::roundToInt ((float) h * dpi)), true);
            juce::Graphics g (img);
            g.addTransform (juce::AffineTransform::scale (dpi));
            const juce::Rectangle<float> r (0.0f, 0.0f, (float) w, (float) h);
            if (skin == Skin::panel)
            {
                surface (g, r, radius, base);
                juce::Path top; // a faint lit top edge
                top.addRoundedRectangle (r.reduced (0.5f), radius);
                {
                    juce::Graphics::ScopedSaveState ss (g);
                    g.reduceClipRegion (juce::Rectangle<int> (0, 0, w, (int) radius + 4));
                    g.setColour (juce::Colours::white.withAlpha (0.05f));
                    g.strokePath (top, juce::PathStrokeType (1.0f));
                }
                g.setColour (Colours::outline);
                g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
            }
            else
            {
                g.setColour (base);
                g.fillRoundedRectangle (r, radius);
                juce::Path clip;
                clip.addRoundedRectangle (r, radius);
                g.reduceClipRegion (clip);
                const float e = juce::jmin (9.0f, r.getHeight() * 0.4f);
                g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), 0, 0, juce::Colours::transparentBlack, 0, e, false));
                g.fillRect (r.withHeight (e));
                g.setColour (Colours::outline.withAlpha (0.85f));
                g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
            }
            return img;
        }

        inline const juce::Image& skin (Skin s, juce::Rectangle<float> r, float radius, juce::Colour base, float dpi)
        {
            static std::map<Key, juce::Image> cache;
            const Key key { (int) s, juce::roundToInt (r.getWidth()), juce::roundToInt (r.getHeight()),
                            juce::roundToInt (radius * 4.0f), base.getARGB(), juce::roundToInt (dpi * 100.0f) };
            if (auto it = cache.find (key); it != cache.end())
                return it->second;
            if (cache.size() > 40)
                cache.clear();
            return cache[key] = renderSkin (s, std::get<1> (key), std::get<2> (key), radius, base, dpi);
        }

        inline void blit (juce::Graphics& g, const juce::Image& img, juce::Rectangle<float> r, float dpi)
        {
            g.drawImageTransformed (img, juce::AffineTransform::scale (1.0f / dpi).translated (std::round (r.getX()), std::round (r.getY())));
        }
    }

    // A panel: textured, veiled, rounded 12 with a thin frame. Cached per size.
    inline void raised (juce::Graphics& g, juce::Rectangle<float> r, float radius = 12.0f, juce::Colour base = Colours::panel)
    {
        const float dpi = g.getInternalContext().getPhysicalPixelScaleFactor();
        detail::blit (g, detail::skin (detail::Skin::panel, r, radius, base, dpi), r, dpi);
    }

    // A sunken field (inputs, lists): the input colour, rounded 9, thin frame. Cached per size.
    inline void well (juce::Graphics& g, juce::Rectangle<float> r, float radius = 9.0f, juce::Colour fill = Colours::field)
    {
        const float dpi = g.getInternalContext().getPhysicalPixelScaleFactor();
        detail::blit (g, detail::skin (detail::Skin::well, r, radius, fill.withAlpha (1.0f), dpi), r, dpi);
    }

    // A card inside a panel: the input colour, thin frame, no shadow (cheap, no cache needed)
    inline void card (juce::Graphics& g, juce::Rectangle<float> r, float radius = 9.0f)
    {
        g.setColour (Colours::field.withAlpha (0.92f));
        g.fillRoundedRectangle (r, radius);
        g.setColour (Colours::outline.withAlpha (0.9f));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }

    // small caps caption, e.g. "LFO", "COMPARE"
    inline void caption (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r,
                         juce::Justification j = juce::Justification::centredLeft, juce::Colour c = Colours::caption)
    {
        g.setColour (c);
        g.setFont (capsFont (10.5f));
        g.drawText (text.toUpperCase(), r, j, true);
    }
}

// ---------------------------------------------------------------------------
class VibeLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VibeLookAndFeel()
    {
        using namespace juce;
        regular   = Typeface::createSystemTypefaceFor (BinaryData::NunitoRegular_ttf,   (size_t) BinaryData::NunitoRegular_ttfSize);
        semiBold  = Typeface::createSystemTypefaceFor (BinaryData::NunitoSemiBold_ttf,  (size_t) BinaryData::NunitoSemiBold_ttfSize);
        extraBold = Typeface::createSystemTypefaceFor (BinaryData::NunitoExtraBold_ttf, (size_t) BinaryData::NunitoExtraBold_ttfSize);

        setColourScheme ({ Colours::bg, Colours::panel, Colours::field, Colours::outline, Colours::text,
                           Colours::accent, Colours::text, Colours::panelHi, Colours::text });
        setColour (ResizableWindow::backgroundColourId, Colours::bg);
        setColour (Slider::textBoxOutlineColourId, Colours::outline.withAlpha (0.0f));
        setColour (Slider::textBoxTextColourId, Colours::text);
        setColour (Slider::rotarySliderFillColourId, Colours::good);
        setColour (Label::textColourId, Colours::text);
        setColour (TextButton::buttonColourId, Colours::field);
        setColour (TextButton::buttonOnColourId, Colours::accent);
        setColour (TextButton::textColourOffId, Colours::text);
        setColour (TextButton::textColourOnId, Colours::field);
        setColour (ComboBox::backgroundColourId, Colours::field);
        setColour (ComboBox::outlineColourId, Colours::outline);
        setColour (ComboBox::arrowColourId, Colours::caption);
        setColour (ComboBox::textColourId, Colours::text);
        setColour (TextEditor::backgroundColourId, Colours::field);
        setColour (TextEditor::outlineColourId, Colours::outline);
        setColour (TextEditor::focusedOutlineColourId, Colours::accent);
        setColour (TextEditor::textColourId, Colours::text);
        setColour (CaretComponent::caretColourId, Colours::accent);
        setColour (ListBox::backgroundColourId, Colours::panel);
        setColour (ToggleButton::tickColourId, Colours::good);
        setColour (ToggleButton::textColourId, Colours::text);
        setColour (ToggleButton::tickDisabledColourId, Colours::outline);
        setColour (PopupMenu::backgroundColourId, Colours::panel);
        setColour (PopupMenu::highlightedBackgroundColourId, Colours::accent.withAlpha (0.3f));
        setColour (PopupMenu::textColourId, Colours::text);
        setColour (PopupMenu::highlightedTextColourId, Colours::text);
        setColour (PopupMenu::headerTextColourId, Colours::caption);
        setColour (TooltipWindow::backgroundColourId, Colours::field);
        setColour (TooltipWindow::textColourId, Colours::text);
        setColour (TooltipWindow::outlineColourId, Colours::outline);
        setColour (ScrollBar::thumbColourId, Colours::outline);
        setColour (TabbedButtonBar::tabOutlineColourId, Colours::outline);
        setColour (TabbedButtonBar::frontOutlineColourId, Colours::accent);
        setColour (TabbedComponent::outlineColourId, Colours::outline);
        setColour (AlertWindow::backgroundColourId, Colours::panel);
        setColour (AlertWindow::textColourId, Colours::text);
        setColour (AlertWindow::outlineColourId, Colours::outline);

        // fonts are looked up through the default look-and-feel: make this one it while it lives
        LookAndFeel::setDefaultLookAndFeel (this);
    }

    ~VibeLookAndFeel() override
    {
        if (&LookAndFeel::getDefaultLookAndFeel() == this)
            LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    // Every interface font (named Nunito, or the default sans-serif) resolves to the embedded faces:
    // Regular, SemiBold for "Bold" / "SemiBold", ExtraBold for "ExtraBold" / "Black".
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
    {
        const auto name = f.getTypefaceName();
        if (name == uiFontName() || name == juce::Font::getDefaultSansSerifFontName())
        {
            const auto style = f.getTypefaceStyle();
            if (style.containsIgnoreCase ("ExtraBold") || style.containsIgnoreCase ("Black") || style.containsIgnoreCase ("Heavy"))
                return extraBold != nullptr ? extraBold : semiBold;
            if (style.containsIgnoreCase ("Bold") || style.containsIgnoreCase ("Semi"))
                return semiBold;
            return regular;
        }
        return LookAndFeel_V4::getTypefaceForFont (f);
    }

    // Stompbox knob: a value ring in the control's colour (sage green under the stage),
    // a dark knurled skirt with a white pointer, a brushed-metal cap.
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        using namespace juce;
        const auto bounds = Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const float R = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto c = bounds.getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);
        const auto fill = s.findColour (Slider::rotarySliderFillColourId);
        const bool scale = R >= 26.0f;
        auto at = [c] (float a, float r) { return Point<float> (c.x + r * std::sin (a), c.y - r * std::cos (a)); };

        const float arcR = scale ? R * 0.86f : R - 2.5f;
        Path track;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (Colours::field);
        g.strokePath (track, PathStrokeType (scale ? 3.0f : 3.5f, PathStrokeType::curved, PathStrokeType::rounded));
        Path value;
        value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
        if (s.isEnabled())
        {
            g.setColour (fill.withAlpha (0.18f));
            g.strokePath (value, PathStrokeType (scale ? 6.5f : 6.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setColour (s.isEnabled() ? fill : fill.withAlpha (0.4f));
        g.strokePath (value, PathStrokeType (scale ? 2.6f : 3.0f, PathStrokeType::curved, PathStrokeType::rounded));

        const float skirtR = scale ? R * 0.68f : R - 7.0f;
        Path skirt;
        constexpr int ridges = 20;
        for (int i = 0; i <= ridges * 4; ++i)
        {
            const float a = angle + MathConstants<float>::twoPi * (float) i / (float) (ridges * 4);
            const float r = skirtR * (0.93f + 0.07f * std::cos ((float) ridges * (a - angle)));
            if (i == 0) skirt.startNewSubPath (at (a, r)); else skirt.lineTo (at (a, r));
        }
        skirt.closeSubPath();
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillPath (skirt, AffineTransform::translation (0.0f, 2.0f));
        g.setGradientFill (ColourGradient (Colour (0xff4a4440), c.x, c.y - skirtR, Colour (0xff141210), c.x, c.y + skirtR, false));
        g.fillPath (skirt);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.strokePath (skirt, PathStrokeType (1.0f));

        const float capR = skirtR * 0.66f;
        ColourGradient metal (Colour (0xffe9e9e4), c.x - capR * 0.4f, c.y - capR * 0.6f, Colour (0xff6d6d68), c.x + capR * 0.5f, c.y + capR * 0.8f, false);
        metal.addColour (0.5, Colour (0xffb5b5ae));
        g.setGradientFill (metal);
        g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        for (float rr = capR * 0.25f; rr < capR; rr += jmax (1.2f, capR * 0.12f))
            g.drawEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 0.5f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f, 0.8f);

        g.setColour (Colours::onDark);
        g.drawLine (Line<float> (at (angle, capR + 1.0f), at (angle, skirtR * 0.96f)), scale ? 2.4f : 2.0f);
        if (! s.isEnabled())
        {
            g.setColour (Colours::bg.withAlpha (0.4f));
            g.fillEllipse (c.x - skirtR, c.y - skirtR, skirtR * 2.0f, skirtR * 2.0f);
        }
    }

    // Buttons and chips: flat fields rounded 9 (pill when short), thin frame; "on" fills with its colour.
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& background,
                               bool highlighted, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const float rad = juce::jmin (9.0f, r.getHeight() * 0.5f);
        if ((bool) b.getProperties()["flat"]) // text link: only a soft highlight under the mouse
        {
            if (highlighted || down)
            {
                g.setColour (Colours::panelHi.withAlpha (down ? 1.0f : 0.8f));
                g.fillRoundedRectangle (r, 5.0f);
            }
            return;
        }
        auto base = background;
        if (! b.isEnabled()) base = base.withMultipliedAlpha (0.5f);
        else if (down)       base = base.brighter (0.12f);
        else if (highlighted) base = base.brighter (0.06f);
        g.setColour (base);
        g.fillRoundedRectangle (r, rad);
        const bool on = b.getToggleState();
        g.setColour (on ? base.brighter (0.25f).withAlpha (0.9f) : Colours::outline.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawRoundedRectangle (r, rad, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton& b, int buttonHeight) override
    {
        if ((bool) b.getProperties()["flat"])
            return capsFont (10.5f);
        return uiFont (juce::jmin (13.0f, (float) buttonHeight * 0.5f), Weight::semiBold);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const juce::Rectangle<float> r (0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f);
        const float rad = juce::jmin (9.0f, r.getHeight() * 0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, rad);
        g.setColour (box.hasKeyboardFocus (true) ? Colours::accent.withAlpha (0.8f) : box.findColour (juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle (r, rad, 1.0f);
        const float ax = (float) width - 15.0f, ay = (float) height * 0.5f;
        juce::Path chevron;
        chevron.startNewSubPath (ax - 4.0f, ay - 2.0f);
        chevron.lineTo (ax, ay + 2.0f);
        chevron.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 1.0f : 0.4f));
        g.strokePath (chevron, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Font getComboBoxFont (juce::ComboBox& box) override
    {
        return uiFont (juce::jmin (13.0f, (float) box.getHeight() * 0.52f));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (4, 1, box.getWidth() - 26, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& te) override
    {
        const auto c = te.findColour (juce::TextEditor::backgroundColourId);
        if (c.isTransparent())
            return;
        g.setColour (c);
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height), juce::jmin (9.0f, (float) height * 0.5f));
    }

    void drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& te) override
    {
        if (! te.isEnabled())
            return;
        const bool focus = te.hasKeyboardFocus (true) && ! te.isReadOnly();
        const auto c = te.findColour (focus ? juce::TextEditor::focusedOutlineColourId : juce::TextEditor::outlineColourId);
        if (c.isTransparent())
            return;
        g.setColour (c);
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height).reduced (0.5f), juce::jmin (9.0f, (float) height * 0.5f), 1.0f);
    }

    // bar sliders (tempo): a field with the value filled in a soft accent, rounded 9
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float minPos, float maxPos, juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearBar)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minPos, maxPos, style, s);
            return;
        }
        const auto r = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (0.5f);
        const float rad = juce::jmin (9.0f, r.getHeight() * 0.5f);
        g.setColour (Colours::field);
        g.fillRoundedRectangle (r, rad);
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (juce::Rectangle<float> (r.getX(), r.getY(), juce::jmax (0.0f, sliderPos - r.getX()), r.getHeight()).getSmallestIntegerContainer());
            g.setColour (s.findColour (juce::Slider::trackColourId));
            g.fillRoundedRectangle (r, rad);
        }
        g.setColour (Colours::outline);
        g.drawRoundedRectangle (r, rad, 1.0f);
    }

    juce::Font getLabelFont (juce::Label& l) override
    {
        if (auto* sl = dynamic_cast<juce::Slider*> (l.getParentComponent()); sl != nullptr && sl->isRotary() && sl->getWidth() >= 48)
            return uiFont (sl->getWidth() >= 64 ? 12.5f : 11.5f, Weight::semiBold);
        return LookAndFeel_V4::getLabelFont (l);
    }

    juce::Font getPopupMenuFont() override { return uiFont (13.0f); }

    // section headings in menus (e.g. the model kinds): small caps caption with a hairline
    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name) override
    {
        auto r = area.reduced (12, 0);
        g.setColour (Colours::outline.withAlpha (0.8f));
        g.fillRect (r.getX(), r.getY() + 3, r.getWidth(), 1);
        g.setColour (Colours::accent);
        g.setFont (capsFont (10.5f, Weight::extraBold));
        g.drawText (name.toUpperCase(), r.withTrimmedTop (4), juce::Justification::bottomLeft, true);
    }

    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (slider);
        if (slider.isRotary())
            l->setFont (uiFont (12.0f, Weight::semiBold));
        return l;
    }

private:
    juce::Typeface::Ptr regular, semiBold, extraBold;
};

} // namespace vfx::ui
