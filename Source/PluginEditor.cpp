#include "PluginEditor.h"
#include "Dev/UiSnapshots.h"
#include "UI/GearArt.h"
#include "UI/Carpet.h"
#include "UI/Ornaments.h"
#include "Blocks/NamBlock.h"
void runPedalTestIfRequested();

using namespace vfx::ui;

namespace
{
constexpr int tileW = 124, tileH = 112, tileGap = 12, stripPad = 8, tileLabelH = 22;

juce::String typeForExtension (const juce::File& f)
{
    const auto ext = f.getFileExtension().toLowerCase();
    if (ext == ".nam") return "nam_amp";
    if (ext == ".wav" || ext == ".aif" || ext == ".aiff") return "cab";
    return {};
}

bool blockAccepts (const vfx::Block* b, const juce::File& f)
{
    if (b == nullptr || ! b->acceptsFiles())
        return false;
    return juce::StringArray::fromTokens (b->getFileWildcard(), ";", {})
               .contains ("*" + f.getFileExtension().toLowerCase());
}

juce::String categoryOf (const vfx::Block* b)
{
    if (b == nullptr) return {};
    const auto* info = vfx::findBlockType (b->typeId);
    return info != nullptr ? info->category : juce::String();
}

// Default slot for a file nobody told us about.
juce::String defaultSlotFor (const juce::File& f)
{
    if (f.hasFileExtension ("nam")) return "Amp";
    if (f.hasFileExtension ("wav;aif;aiff")) return "Cab";
    return {};
}

// tone.json saved next to a TONE3000 download (null var if none)
juce::var toneJsonFor (const juce::File& f)
{
    const auto tj = f.getParentDirectory().getChildFile ("tone.json");
    return tj.existsAsFile() ? juce::JSON::parse (tj) : juce::var();
}

// What the tile and the inspector call the block's current model.
juce::String currentModelName (const vfx::Block& b)
{
    if (b.acceptsFiles())
    {
        const auto f = b.getLoadedFile();
        if (f != juce::File()) return f.getFileNameWithoutExtension();
        if (b.isFileMissing()) return "Missing: " + b.getRequestedFile().getFileNameWithoutExtension();
        if (b.loadError.isNotEmpty() && b.getRequestedFile() != juce::File())
            return "Failed: " + b.getRequestedFile().getFileNameWithoutExtension();
        if (b.getRequestedFile() != juce::File()) return "Loading " + b.getRequestedFile().getFileNameWithoutExtension() + "...";
        return b.modelName.isNotEmpty() ? b.modelName : juce::String ("No model");
    }
    return b.modelName.isNotEmpty() ? b.modelName : b.name;
}

// Settings shared by every model of a capture slot: kept when the model changes (Keep levels on).
using ParamValues = std::vector<std::pair<juce::String, float>>;
ParamValues sharedParams (const vfx::Block& b)
{
    ParamValues out;
    if (! juce::StringArray { "Amp", "Cab", "Drive" }.contains (categoryOf (&b)))
        return out;
    for (const auto* id : { "level", "lowcut", "highcut", "output", "gate" })
        if (const auto* prm = b.findParam (id); prm != nullptr && ! prm->hidden)
            out.emplace_back (prm->id, prm->get());
    return out;
}

void applySharedParams (vfx::Block& b, const ParamValues& values)
{
    for (auto& [id, v] : values)
        if (auto* prm = b.findParam (id); prm != nullptr && ! prm->hidden)
            prm->set (v);
}

juce::String stockFavoriteKey (const vfx::EffectModel& m) { return m.typeId + "|" + m.name; }

void drawStarShape (juce::Graphics& g, juce::Rectangle<float> r, bool filled, juce::Colour c)
{
    juce::Path star;
    star.addStar (r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.5f, 0.0f);
    g.setColour (c);
    if (filled) g.fillPath (star);
    else        g.strokePath (star, juce::PathStrokeType (1.2f));
}

juce::Colour badgeColour (const juce::String& badge)
{
    const bool dk = Colours::darkTheme();
    if (badge == "NAM")      return juce::Colour (dk ? 0xffe8b46a : 0xff8f5a12);
    if (badge == "IR")       return juce::Colour (dk ? 0xffcdb9a2 : 0xff6e5846);
    if (badge == "PREVIEW" || badge == "LIVE") return Colours::warn;
    if (badge == "SAVED")    return Colours::good.withAlpha (0.85f);
    if (badge == "OFF")      return juce::Colour (dk ? 0xffe0866a : 0xffa4442a);
    if (badge == "EDITED" || badge == "IN CHAIN") return Colours::textDim;
    return juce::Colour (dk ? 0xffbfcb98 : 0xff56663a); // STOCK
}

void drawBadge (juce::Graphics& g, const juce::String& badge, juce::Rectangle<float> r)
{
    if (badge.isEmpty()) return;
    g.setColour (Colours::darkTheme() ? juce::Colours::black.withAlpha (0.3f) : Colours::onDark.withAlpha (0.55f));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (badgeColour (badge));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    g.setFont (uiFont (9.5f, Weight::semiBold));
    g.drawText (badge, r, juce::Justification::centred);
}

// A row of badges from x, left to right; returns the x after the last one.
float drawBadgeRow (juce::Graphics& g, const juce::StringArray& badges, float x, float y, float maxRight)
{
    const juce::Font font (uiFont (9.5f, Weight::semiBold));
    for (auto& b : badges)
    {
        const float w = juce::GlyphArrangement::getStringWidth (font, b) + 10.0f;
        if (x + w > maxRight)
            break;
        drawBadge (g, b, { x, y, w, 14.0f });
        x += w + 4.0f;
    }
    return x;
}

// Section heading row in grouped lists.
void drawHeaderRow (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.setColour (Colours::caption);
    g.setFont (capsFont (10.5f));
    g.drawText (text.toUpperCase(), 10, 2, w - 20, h - 2, juce::Justification::centredLeft, true);
    g.setColour (Colours::outline.withAlpha (0.5f));
    g.fillRect (8, h - 1, w - 16, 1);
}

// Colour strip on the left of a model row, by the kind of model: chorus blue, flanger / phaser
// purple, rotary grey; captures by file kind; anything else the slot's colour.
// The kind of a model (Chorus, Phaser, Tape, Fuzz...) for the type filter and the grouped
// dropdown: the first kind whose keyword shows in its name, type, description or file info.
juce::String modelTypeOf (const ModelEntry& e)
{
    if (e.header)
        return {};
    // keywords match whole words ("rat" is not "rate"); a trailing * matches a word start
    static const std::vector<std::pair<const char*, std::vector<const char*>>> kinds {
        { "Multi",      { "twelve modulation", "eleven modulation", "modulation types", "modulation unit", "machines",
                          "multi effect*", "multi reverb", "eight modes" } },
        { "Chorus",     { "chorus*", "ensemble", "dimension" } },
        { "Flanger",    { "flang*", "flerb" } },
        { "Phaser",     { "phas*" } },
        { "Vibe",       { "vibe", "univibe" } },
        { "Vibrato",    { "vibrato*", "warble" } },
        { "Tremolo",    { "trem*" } },
        { "Rotary",     { "rotary", "leslie", "rotor", "rotating speaker" } },
        { "Synth",      { "ring mod*", "synth*", "auto wah" } },
        { "Ping-Pong",  { "ping" } },
        { "Slapback",   { "slap*" } },
        { "Tape",       { "tape", "echoplex", "space echo", "vhs" } },
        { "Analog",     { "analog*", "bbd", "bucket*" } },
        { "Shimmer",    { "shimmer*" } },
        { "Reverse",    { "reverse*" } },
        { "Ambient",    { "ambient", "ambience", "swell*", "cloud*", "pad", "cavern*", "wash" } },
        { "Spring",     { "spring*", "tank" } },
        { "Plate",      { "plate*" } },
        { "Hall",       { "hall*", "cathedral", "church" } },
        { "Room",       { "room*", "studio", "chamber" } },
        { "Fuzz",       { "fuzz*", "muff" } },
        { "Boost",      { "boost*" } },
        { "Distortion", { "distortion*", "dist", "high gain", "metal", "rat", "mosfet" } },
        { "Overdrive",  { "overdriv*", "drive*", "od", "screamer", "klon", "tube", "blues*", "crunch", "breakup" } },
        { "Compressor", { "compress*", "comp", "sustain*", "limit*", "squash", "squeeze" } },
        { "Gate",       { "gate*" } },
        { "Wah",        { "wah" } },
        { "Octave",     { "octave*", "octaver", "overtone*" } },
        { "Pitch",      { "pitch*", "shift*", "harmon*", "whammy", "semitone*", "transpose", "tuning", "drop", "standard" } },
        { "Digital",    { "digital", "delay*", "echo*" } },
        { "Graphic",    { "graphic" } },
        { "Parametric", { "parametric", "eq", "scoop*", "mids" } },
        { "Amp",        { "amp" } },
        { "Cab / IR",   { "cab*", "ir", "impulse" } },
    };
    auto words = [] (const juce::String& text) // lower case, words separated by single spaces, padded
    {
        juce::String out (" ");
        bool space = true;
        for (auto c : text.toLowerCase())
        {
            if (juce::CharacterFunctions::isLetterOrDigit (c)) { out += c; space = false; }
            else if (! space) { out += ' '; space = true; }
        }
        return space ? out : out + " ";
    };
    auto kindIn = [&] (const juce::String& text) -> juce::String
    {
        const auto w = words (text);
        for (auto& [kind, keys] : kinds)
            for (juce::String k : keys)
                if (k.endsWithChar ('*') ? w.contains (" " + k.dropLastCharacters (1)) : w.contains (" " + k + " "))
                    return kind;
        return {};
    };
    // the name first, then the short description ("Based on X: <this part>"), then all of the text
    const auto name = e.model != nullptr ? e.model->name : e.fullName + " " + e.label;
    const auto info = e.model != nullptr ? e.model->info : e.detail;
    static std::map<juce::String, juce::String> memo; // message thread only
    const auto memoKey = name + "|" + info + "|" + (e.model != nullptr ? e.model->category : juce::String());
    if (auto it = memo.find (memoKey); it != memo.end())
        return it->second;
    if (memo.size() > 4000)
        memo.clear();
    return memo[memoKey] = [&]() -> juce::String
    {
    auto brief = info.upToFirstOccurrenceOf (".", false, false);
    if (brief.startsWith ("Based on"))
        brief = brief.fromFirstOccurrenceOf (":", false, false);
    brief = brief.upToFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf (";", false, false);
    for (const auto& text : { name, brief })
        if (auto k = kindIn (text); k.isNotEmpty())
            return k;
    if (e.model != nullptr && e.model->category == "Delay") // long descriptions of delays mention everything
        return "Digital";
    if (auto k = kindIn (info); k.isNotEmpty())
        return k;
    if (e.model != nullptr)
        if (auto k = kindIn (e.model->typeId); k.isNotEmpty())
            return k;
    return "Other";
    }();
}

juce::Colour modelKindColour (const ModelEntry& e, const vfx::Block* b)
{
    const auto key = (e.model != nullptr ? e.model->typeId + " " + e.model->name : e.label).toLowerCase();
    if (key.contains ("chorus") || key.contains ("dimension") || key.contains ("ensemble")) return juce::Colour (0xff6f9fd8);
    if (key.contains ("flang") || key.contains ("phase") || key.contains ("vibe") || key.contains ("vibrato")) return juce::Colour (0xffa27bd0);
    if (key.contains ("rotary") || key.contains ("leslie") || key.contains ("rotor")) return juce::Colour (0xff9a958f);
    if (key.contains ("trem")) return juce::Colour (0xffd8a65c);
    if (e.isFile()) return badgeColour (e.kindBadge());
    return b != nullptr ? b->colour.withSaturation (b->colour.getSaturation() * 0.7f) : Colours::outline;
}

// Capture blocks (NAM pedal / IR files) get a plain box pedal tagged NAM / IR, with live knobs
// for their main controls and a working footswitch plate.
vfx::ui::FaceSpec captureFace (const vfx::Block& block)
{
    std::vector<std::pair<juce::String, juce::String>> knobs;
    for (const char* id : { "input", "treble", "output" })
        if (const auto* p = block.findParam (id); p != nullptr && ! p->hidden)
            knobs.push_back ({ p->id, p->name.toUpperCase() });
    if (knobs.empty())
        for (auto& p : block.params)
            if (! p->hidden && ! p->isToggle && p->choices.isEmpty() && knobs.size() < 3)
                knobs.push_back ({ p->id, p->name.toUpperCase() });
    return vfx::ui::bossCompact (block.colour.withSaturation (block.colour.getSaturation() * 0.8f),
                                 block.colour.getPerceivedBrightness() > 0.55f ? juce::Colour (0xff1b140f) : juce::Colour (0xffefe2bd),
                                 VibeFXEditor::sourceBadge (block), knobs);
}

// The gear of a block (chain tile and inspector stage): amp / cab art, the pedal face, or a plain
// box pedal tagged NAM / IR for capture blocks.
void paintGear (juce::Graphics& g, juce::Rectangle<float> art, const vfx::Block& block, const juce::String& model, bool dimWhenOff = false)
{
    const bool on = ! block.bypassed.load();
    const bool empty = block.acceptsFiles() && block.getLoadedFile() == juce::File() && block.modelName.isEmpty();
    const bool dim = dimWhenOff && ! on; // chain tiles: bypassed gear at 50 %
    if (dim) g.beginTransparencyLayer (0.5f);
    if (block.typeId == "nam_amp")
    {
        std::vector<float> norms;
        for (auto& id : vfx::ui::ampKnobParams())
        {
            const auto* p = block.findParam (id);
            norms.push_back (p != nullptr ? vfx::ui::paramToNorm (*p) : 0.5f);
        }
        vfx::ui::paintAmp (g, art, model, on, block.getLoadedFile() == juce::File(), &norms);
    }
    else if (block.typeId == "cab")
        vfx::ui::paintCab (g, art, model, on, false);
    else
    {
        auto spec = vfx::ui::faceFor (block);
        if (! spec)
            spec = captureFace (block);
        const bool layer = ! on && ! dim;
        if (layer) g.beginTransparencyLayer (0.5f);
        vfx::ui::paintFaceIcon (g, *spec, block, art);
        if (layer) g.endTransparencyLayer();
        if (empty)
        {
            g.setColour (Colours::bg.withAlpha (0.55f));
            g.fillRoundedRectangle (art.reduced (art.getWidth() * 0.2f, 4.0f), 6.0f);
        }
    }
    if (dim) g.endTransparencyLayer();
}
} // namespace

// ===========================================================================
// LedButton
// ===========================================================================
void LedButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (3.0f);
    const float d = juce::jmin (r.getWidth(), r.getHeight());
    auto c = r.withSizeKeepingCentre (d, d);
    const float on = juce::jlimit (0.0f, 1.0f, glow);
    if (on > 0.01f)
    {
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.5f * on), c.getCentreX(), c.getCentreY(),
                                                 colour.withAlpha (0.0f), c.getCentreX() + d, c.getCentreY(), true));
        g.fillEllipse (c.expanded (d * 0.5f));
    }
    // bezel
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6a6a6a), c.getX(), c.getY(), juce::Colour (0xff141414), c.getRight(), c.getBottom(), false));
    g.fillEllipse (c.expanded (1.0f));
    const auto lens = c.reduced (1.2f);
    const auto offHi = juce::Colour (0xff3a3632), offLo = juce::Colour (0xff141210);
    g.setGradientFill (juce::ColourGradient (offHi.interpolatedWith (colour.brighter (0.6f), on), lens.getX() + lens.getWidth() * 0.3f, lens.getY() + lens.getHeight() * 0.3f,
                                             offLo.interpolatedWith (colour.darker (0.2f), on), lens.getRight(), lens.getBottom(), true));
    g.fillEllipse (lens);
    g.setColour (juce::Colours::white.withAlpha (0.25f + 0.55f * on));
    g.fillEllipse (juce::Rectangle<float> (lens.getWidth() * 0.4f, lens.getHeight() * 0.3f).withCentre (lens.getCentre().translated (-lens.getWidth() * 0.15f, -lens.getHeight() * 0.2f)));
}

void LedButton::mouseDown (const juce::MouseEvent& e)
{
    pressed = ! e.mods.isPopupMenu();
    repaint();
}

void LedButton::mouseUp (const juce::MouseEvent& e)
{
    const bool wasPressed = pressed;
    pressed = false;
    repaint();
    if (wasPressed && getLocalBounds().contains (e.getPosition()) && onClick)
        onClick();
}

// ===========================================================================
// BlockTile
// ===========================================================================
BlockTile::BlockTile (VibeFXEditor& owner, vfx::BlockPtr b) : block (std::move (b)), editor (owner)
{
    shownOn = ! block->bypassed.load();
    led.glow = shownOn ? 1.0f : 0.0f;
    led.colour = Colours::good;
    led.setTooltip ("Bypass on / off");
    led.onClick = [this] { editor.toggleBypass (block); }; // the selection stays where it is
    addAndMakeVisible (led);
}

void BlockTile::syncState()
{
    const bool on = ! block->bypassed.load();
    if (on != shownOn)
    {
        shownOn = on;
        led.glow = on ? 1.0f : 0.0f;
        led.repaint();
        repaint();
    }
}

void BlockTile::paint (juce::Graphics& g)
{
    const bool on = ! block->bypassed.load();
    auto r = getLocalBounds().toFloat();
    auto label = r.removeFromBottom ((float) tileLabelH);
    auto art = r.reduced (4.0f, 4.0f);

    // a very light glow in the pedal's own colour under gear that is on (alpha <= 0.18)
    if (on)
    {
        const auto c = art.getCentre().translated (0.0f, art.getHeight() * 0.12f);
        const float rad = art.getWidth() * 0.62f;
        g.setGradientFill (juce::ColourGradient (block->colour.withAlpha (selected ? 0.18f : 0.13f), c.x, c.y,
                                                 block->colour.withAlpha (0.0f), c.x + rad, c.y, true));
        g.fillEllipse (juce::Rectangle<float> (rad * 2.0f, rad * 1.5f).withCentre (c));
    }

    const auto model = editor.displayNameFor (*block);
    paintGear (g, art, *block, model, true);

    // the name sits on the dark band under the chain (drawn by the strip); the selected one gets
    // an accent underline. Long names end in "..." with the full name in the tooltip.
    const auto font = uiFont (12.0f, selected ? Weight::semiBold : Weight::regular);
    g.setFont (font);
    const auto textArea = label.reduced (2.0f, 0.0f).withTrimmedBottom (5.0f);
    g.setColour ((selected ? Colours::text : on ? Colours::text.withAlpha (0.82f) : Colours::textDim));
    g.drawText (model, textArea, juce::Justification::centred, true);
    if (selected)
    {
        const float w = juce::jlimit (24.0f, label.getWidth() - 12.0f, uiTextWidth (font, model) + 6.0f);
        g.setColour (Colours::accent);
        g.fillRoundedRectangle (label.getCentreX() - w * 0.5f, label.getBottom() - 4.0f, w, 2.0f, 1.0f);
    }
    if (getTooltip() != model)
        setTooltip (juce::GlyphArrangement::getStringWidth (font, model) > label.getWidth() - 4.0f ? model : juce::String());
}

void BlockTile::resized()
{
    led.setBounds (getWidth() - 19, 0, 18, 18);
}

void BlockTile::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false;
    editor.select (block); // safe: ChainStrip::rebuild keeps this tile
    if (e.mods.isPopupMenu())
        editor.showTileMenu (*this);
}

void BlockTile::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragStarted && e.getDistanceFromDragStart() > 6 && ! e.mods.isPopupMenu())
    {
        dragStarted = true;
        editor.startDragging ("block", this);
    }
}

// ===========================================================================
// ChainStrip
// ===========================================================================
ChainStrip::ChainStrip (VibeFXEditor& owner) : editor (owner)
{
    addButton.setTooltip ("Add a block");
    addButton.onClick = [this] { editor.showAddMenu (-1); };
    addAndMakeVisible (addButton);
}

BlockTile* ChainStrip::tileFor (const vfx::Block* b) const
{
    for (auto* t : tiles)
        if (t->block.get() == b)
            return t;
    return nullptr;
}

void ChainStrip::rebuild()
{
    // keep the tiles of blocks that are still there: a tile may be in the middle of a click or an
    // animation when the chain changes (a load finishing, a block added elsewhere)
    juce::OwnedArray<BlockTile> old;
    old.swapWith (tiles);
    for (auto& b : editor.proc.chain.getBlocks())
    {
        BlockTile* t = nullptr;
        for (int i = 0; i < old.size(); ++i)
            if (old[i]->block == b)
            {
                t = old.removeAndReturn (i);
                break;
            }
        if (t == nullptr)
        {
            t = new BlockTile (editor, b);
            addAndMakeVisible (t);
        }
        t->selected = (b == editor.getSelected());
        t->syncState();
        t->repaint();
        tiles.add (t);
    }
    old.clear(); // tiles of removed blocks
    updateSize();
    repaint();
}

void ChainStrip::updateSize()
{
    const int w = stripPad * 2 + tiles.size() * (tileW + tileGap) + 60;
    setSize (juce::jmax (w, getParentWidth()), getHeight());
    resized();
}

juce::Rectangle<int> ChainStrip::visibleArea() const
{
    if (auto* vp = findParentComponentOfClass<juce::Viewport>())
        return vp->getViewArea().getIntersection (getLocalBounds());
    return getLocalBounds();
}

void ChainStrip::paint (juce::Graphics& g)
{
    // the chain sits in a rounded frame (the part in view): rug, dimmed ~40 %, and a dark band
    // for the pedal names along the bottom
    const auto vis = visibleArea();
    if (vis.getWidth() != frameClipSize.getWidth() || vis.getHeight() != frameClipSize.getHeight())
    {
        frameClipSize = vis.withZeroOrigin();
        frameClip.clear();
        frameClip.addRoundedRectangle (frameClipSize.toFloat(), 12.0f);
    }
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (frameClip, juce::AffineTransform::translation ((float) vis.getX(), (float) vis.getY()));

    const auto b = getLocalBounds().toFloat();
    const float dpi = g.getInternalContext().getPhysicalPixelScaleFactor();
    g.drawImageTransformed (vfx::ui::carpetImage (vfx::ui::CarpetStyle::runner, getWidth(), getHeight(), dpi),
                            juce::AffineTransform::scale (1.0f / dpi));
    g.setColour (Colours::rugShade);
    g.fillRect (b);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.45f), 0, 0, juce::Colours::transparentBlack, 0, 14.0f, false));
    g.fillRect (b.withHeight (14.0f));

    // name band
    const float bandY = (float) (stripPad + tileH - tileLabelH) - 1.0f;
    g.setColour (juce::Colour (0xff1c120e).withAlpha (0.88f));
    g.fillRect (b.withTop (bandY));
    g.setColour (Colours::outline.withAlpha (0.55f));
    g.fillRect (b.getX(), bandY, b.getWidth(), 1.0f);

    // patch cable behind the gear: rubber jacket with a soft highlight
    const float y = (float) stripPad + (float) (tileH - tileLabelH) * 0.55f;
    const float x1 = (float) addButton.getX() - 2.0f;
    const juce::Rectangle<float> cable (6.0f, y - 3.0f, x1 - 6.0f, 6.0f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (cable.translated (0.0f, 3.0f).expanded (0.0f, 1.0f), 3.5f);
    juce::ColourGradient cg (juce::Colour (0xff4a443e), 0, cable.getY(), juce::Colour (0xff0f0d0c), 0, cable.getBottom(), false);
    cg.addColour (0.3, juce::Colour (0xff2a2622));
    g.setGradientFill (cg);
    g.fillRoundedRectangle (cable, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawLine (cable.getX() + 3, cable.getY() + 1.4f, cable.getRight() - 3, cable.getY() + 1.4f, 0.8f);

    g.setColour (Colours::caption);
    g.setFont (capsFont (10.5f));
    g.drawText ("IN", 0, (int) y + 6, stripPad + 12, 14, juce::Justification::centred);
}

void ChainStrip::paintOverChildren (juce::Graphics& g)
{
    if (juce::isPositiveAndBelow (dropTile, tiles.size()))
    {
        const auto r = tiles[dropTile]->getBounds().toFloat().expanded (3.0f);
        g.setColour (Colours::accent.withAlpha (0.14f));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (Colours::accent);
        g.drawRoundedRectangle (r, 8.0f, 2.0f);
    }
    if (dropIndicator >= 0)
    {
        const int x = stripPad + dropIndicator * (tileW + tileGap) - tileGap / 2;
        g.setColour (Colours::accent);
        g.fillRoundedRectangle ((float) x - 2.0f, (float) stripPad - 6.0f, 4.0f, (float) tileH + 12.0f, 2.0f);
    }
    // thin frame round the part in view
    const auto vis = visibleArea();
    g.setColour (Colours::outline);
    g.strokePath (frameClip, juce::PathStrokeType (2.0f), juce::AffineTransform::translation ((float) vis.getX(), (float) vis.getY()));
}

void ChainStrip::resized()
{
    int x = stripPad;
    for (auto* t : tiles)
    {
        t->setBounds (x, stripPad, tileW, tileH);
        x += tileW + tileGap;
    }
    addButton.setBounds (x, stripPad + (int) ((tileH - tileLabelH) * 0.55f) - 15, 30, 30);
}

int ChainStrip::insertIndexForX (int x) const
{
    return juce::jlimit (0, tiles.size(), (x - stripPad + tileGap / 2 + tileW / 2) / (tileW + tileGap));
}

int ChainStrip::tileIndexAt (juce::Point<int> p) const
{
    for (int i = 0; i < tiles.size(); ++i)
        if (tiles[i]->getBounds().contains (p))
            return i;
    return -1;
}

bool ChainStrip::isInterestedInDragSource (const SourceDetails& d)
{
    const auto desc = d.description.toString();
    return desc == "block" || desc.startsWith ("file:") || desc.startsWith ("model:");
}

void ChainStrip::itemDragMove (const SourceDetails& d)
{
    // a model / file over a tile goes into that block; between tiles it adds a new block
    const bool isBlock = d.description.toString() == "block";
    dropTile = isBlock ? -1 : tileIndexAt (d.localPosition);
    dropIndicator = dropTile >= 0 ? -1 : insertIndexForX (d.localPosition.x);
    repaint();
}

void ChainStrip::itemDragExit (const SourceDetails&)
{
    dropIndicator = -1;
    dropTile = -1;
    repaint();
}

void ChainStrip::itemDropped (const SourceDetails& d)
{
    const auto desc = d.description.toString();
    const int overTile = dropTile;
    dropIndicator = -1;
    dropTile = -1;
    repaint();
    if (desc != "block")
    {
        // applied after the drag has finished: loading rebuilds the strip (and the drag source)
        vfx::BlockPtr target = juce::isPositiveAndBelow (overTile, tiles.size()) ? tiles[overTile]->block : nullptr;
        const int index = insertIndexForX (d.localPosition.x);
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<VibeFXEditor> (&editor), target, index, desc]
        {
            if (safe == nullptr) return;
            const auto msg = target != nullptr ? safe->dropOnBlock (target, desc) : safe->dropAtIndex (index, desc);
            juce::ignoreUnused (msg);
        });
        return;
    }
    auto* tile = dynamic_cast<BlockTile*> (d.sourceComponent.get());
    if (tile == nullptr)
        return;
    const int from = editor.proc.chain.indexOf (tile->block.get());
    int to = insertIndexForX (d.localPosition.x);
    if (to > from)
        --to;
    editor.proc.chain.moveBlock (from, to);
}

// ===========================================================================
// Model icons: miniatures of the pedal / amp / cab, rendered once and cached by model.
// ===========================================================================
static juce::Image modelIcon (const ModelEntry& e, const vfx::Block* selected)
{
    static std::map<juce::String, juce::Image> cache;
    const juce::String key = e.model != nullptr ? e.model->typeId + "|" + e.model->name
                                                : (selected != nullptr ? selected->typeId : juce::String()) + "|" + e.file.getFullPathName();
    if (auto it = cache.find (key); it != cache.end())
        return it->second;

    constexpr float scale = 2.5f, w = 42.0f, h = 46.0f;
    juce::Image img (juce::Image::ARGB, (int) (w * scale), (int) (h * scale), true);
    {
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (scale));
        const juce::Rectangle<float> area (0, 0, w, h);
        const auto type = e.model != nullptr ? e.model->typeId : (selected != nullptr ? selected->typeId : juce::String());
        if (type == "nam_amp")
            vfx::ui::paintAmp (g, area, e.model != nullptr ? e.model->name : e.file.getFileNameWithoutExtension(), true, false);
        else if (type == "cab")
            vfx::ui::paintCab (g, area, e.model != nullptr ? e.model->name : e.file.getFileNameWithoutExtension(), true, false);
        else if (e.model != nullptr)
        {
            if (auto b = vfx::createBlock (e.model->typeId))
            {
                vfx::applyModelParams (*b, *e.model);
                if (auto spec = vfx::ui::faceFor (*b))
                    vfx::ui::paintFaceIcon (g, *spec, *b, area);
            }
        }
        else if (selected != nullptr)
        {
            auto spec = vfx::ui::bossCompact (selected->colour, juce::Colour (0xffefe2bd), e.file.hasFileExtension ("nam") ? "NAM" : "IR",
                                              { { "x", "" }, { "y", "" } });
            vfx::ui::paintFaceIcon (g, spec, *selected, area);
        }
    }
    cache[key] = img;
    return img;
}

// ===========================================================================
// ModelSelector
// ===========================================================================
void ChipButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const bool on = getToggleState();
    getLookAndFeel().drawButtonBackground (g, *this, findColour (on ? buttonOnColourId : buttonColourId), highlighted, down);
    auto r = getLocalBounds().reduced (8, 0);
    juce::Rectangle<int> pill;
    if (count >= 0)
    {
        const auto txt = juce::String (count);
        const float w = juce::jmax (18.0f, uiTextWidth (uiFont (10.5f, Weight::extraBold), txt) + 10.0f);
        pill = r.removeFromRight ((int) w).withSizeKeepingCentre ((int) w, 15);
        g.setColour (Colours::good.withAlpha (on ? 1.0f : 0.85f));
        g.fillRoundedRectangle (pill.toFloat(), 7.5f);
        g.setColour (Colours::field);
        g.setFont (uiFont (10.5f, Weight::extraBold));
        g.drawText (txt, pill, juce::Justification::centred);
        r.removeFromRight (5);
    }
    g.setColour (on ? Colours::field : Colours::text.withAlpha (isEnabled() ? 0.9f : 0.4f));
    g.setFont (uiFont (12.0f, Weight::semiBold));
    g.drawText (getButtonText(), r, count >= 0 ? juce::Justification::centredLeft : juce::Justification::centred, true);
}

ModelSelector::ModelSelector (VibeFXEditor& owner) : editor (owner)
{
    list.setRowHeight (unitH);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack); // drawn as a sunken well

    list.setWantsKeyboardFocus (true);
    list.addMouseListener (this, true); // hover: star / delete / save on the card under the mouse
    prevButton.setTooltip ("Previous model");
    nextButton.setTooltip ("Next model");
    prevButton.onClick = [this] { step (-1); };
    nextButton.onClick = [this] { step (1); };
    dropdown.setTextWhenNothingSelected ("Choose a model...");
    dropdown.setTextWhenNoChoicesAvailable ("No models");
    dropdown.onChange = [this]
    {
        const int idx = dropdown.getSelectedId() - 1;
        if (idx >= 0 && idx != currentIndex())
            chooseEntry (idx);
    };

    keepButton.setClickingTogglesState (true);
    keepButton.setToggleState (editor.keepsSettingsOnModelChange(), juce::dontSendNotification);
    keepButton.setColour (juce::TextButton::buttonOnColourId, Colours::accent.withAlpha (0.8f));
    keepButton.setColour (juce::TextButton::buttonColourId, Colours::field);
    keepButton.setTooltip ("On: Level, Low Cut, High Cut, Master and Gate stay as they are when you change the model.\n"
                           "Off: each model starts from its own defaults. Right-click a model for a one-off reset.");
    keepButton.onClick = [this] { editor.setKeepsSettingsOnModelChange (keepButton.getToggleState()); };

    search.setTextToShowWhenEmpty ("Search models...", Colours::textDim);
    search.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    search.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    search.setColour (juce::TextEditor::focusedOutlineColourId, Colours::accent);
    search.setIndents (26, 5);
    search.onTextChange = [this] { refresh(); };
    search.onDownKey = [this] { list.grabKeyboardFocus(); };
    addAndMakeVisible (search);
    for (auto* c : { &chipAll, &chipChain, &chipFav })
    {
        c->setClickingTogglesState (false);
        c->setColour (juce::TextButton::buttonColourId, Colours::field);
        c->setColour (juce::TextButton::buttonOnColourId, Colours::accent);
        c->setColour (juce::TextButton::textColourOnId, Colours::field);
        addAndMakeVisible (c);
    }
    chipAll.setTooltip ("Every model for this slot");
    chipChain.setTooltip ("Only models used in the chain");
    chipFav.setTooltip ("Only favorites (star a model to add it)");
    chipAll.onClick = [this] { setFilter (Filter::all); };
    chipChain.onClick = [this] { setFilter (Filter::inChain); };
    chipFav.onClick = [this] { setFilter (Filter::favorites); };
    chipAll.setToggleState (true, juce::dontSendNotification);

    addAndMakeVisible (dropdown);
    typeBox.setTooltip ("Show only one kind of model (Chorus, Phaser, Tape, Fuzz...)");
    typeBox.onChange = [this]
    {
        const int id = typeBox.getSelectedId();
        typeFilter = id >= 2 ? typeList[id - 2] : juce::String();
        refresh();
    };
    addChildComponent (typeBox);
    addAndMakeVisible (list);
    addAndMakeVisible (prevButton);
    addAndMakeVisible (nextButton);
    addAndMakeVisible (keepButton);
}

bool ModelSelector::passesFilter (const ModelEntry& e, bool withType) const
{
    if (e.header)
        return true;
    if (withType && typeFilter.isNotEmpty() && modelTypeOf (e) != typeFilter)
        return false;
    const auto* b = editor.getSelected().get();
    if (filter == Filter::favorites && ! e.favorite)
        return false;
    if (filter == Filter::inChain && ! (VibeFXEditor::isCurrentEntry (e, b) || editor.usedElsewhereInChain (e, b)))
        return false;
    const auto q = search.getText().trim();
    if (q.isNotEmpty() && ! (e.label.containsIgnoreCase (q) || e.fullName.containsIgnoreCase (q) || e.detail.containsIgnoreCase (q)
                             || (e.model != nullptr && e.model->category.containsIgnoreCase (q))))
        return false;
    return true;
}

void ModelSelector::setFilter (Filter f)
{
    filter = f;
    chipAll.setToggleState (f == Filter::all, juce::dontSendNotification);
    chipChain.setToggleState (f == Filter::inChain, juce::dontSendNotification);
    chipFav.setToggleState (f == Filter::favorites, juce::dontSendNotification);
    refresh();
}

void ModelSelector::refresh()
{
    {
        // search + filter chips; headings stay only over sections that still have models
        auto all = editor.getModelEntries (editor.getSelected().get());
        rebuildTypes (all);
        entries.clear();
        for (size_t i = 0; i < all.size(); ++i)
        {
            if (all[i].header)
            {
                bool any = false;
                for (size_t j = i + 1; j < all.size() && ! all[j].header; ++j)
                    any = any || passesFilter (all[j]);
                if (any) entries.push_back (all[i]);
            }
            else if (passesFilter (all[i]))
                entries.push_back (all[i]);
        }
    }
    rows.clear();
    for (size_t i = 0; i < entries.size(); ++i)
    {
        rows.push_back ({ (int) i, 0 });
        if (! entries[i].header)
            rows.push_back ({ (int) i, 1 });
    }
    if (! juce::isPositiveAndBelow (hoverEntry, (int) entries.size()))
        hoverEntry = -1;
    list.updateContent();
    const int cur = currentIndex();

    dropdown.clear (juce::dontSendNotification);
    {
        // grouped by kind (Chorus, Phaser...), kinds in the filter's order; one kind: no headings
        auto addEntry = [this] (size_t i)
        {
            const auto& e = entries[i];
            dropdown.addItem ((e.favorite ? juce::String (juce::CharPointer_UTF8 ("\xe2\x98\x85 ")) : juce::String())
                                  + (e.preview ? "[Temp] " : "") + e.label,
                              (int) i + 1);
        };
        if (typeList.size() < 2 || typeFilter.isNotEmpty())
        {
            for (size_t i = 0; i < entries.size(); ++i)
                if (! entries[i].header) addEntry (i);
        }
        else
        {
            juce::StringArray kindOf;
            for (auto& e : entries)
                kindOf.add (modelTypeOf (e));
            for (auto& kind : typeList)
            {
                bool headed = false;
                for (size_t i = 0; i < entries.size(); ++i)
                    if (! entries[i].header && kindOf[(int) i] == kind)
                    {
                        if (! headed) { dropdown.addSectionHeading (kind); headed = true; }
                        addEntry (i);
                    }
            }
        }
    }
    dropdown.setSelectedId (cur + 1, juce::dontSendNotification);
    {
        const juce::ScopedValueSetter<bool> svs (fixingSelection, true);
        if (cur >= 0)
        {
            const int r = firstRowOf (cur);
            list.selectRow (r, true, true);
            list.scrollToEnsureRowIsOnscreen (r + 1);
            list.scrollToEnsureRowIsOnscreen (r);
            if (r > 0 && entries[(size_t) entryAt (r - 1)].header)
                list.scrollToEnsureRowIsOnscreen (r - 1); // keep the section heading in view
            lastSelectedRow = r;
        }
        else
        {
            list.deselectAllRows();
            lastSelectedRow = -1;
        }
    }
    int models = 0;
    for (auto& e : entries) if (! e.header) ++models;
    {
        int inChain = 0;
        const auto* b = editor.getSelected().get();
        for (auto& e : editor.getModelEntries (b))
            if (! e.header && (VibeFXEditor::isCurrentEntry (e, b) || editor.usedElsewhereInChain (e, b)))
                ++inChain;
        if (chipChain.count != inChain) { chipChain.count = inChain; chipChain.repaint(); }
    }
    prevButton.setEnabled (models > 1);
    nextButton.setEnabled (models > 1);
    keepButton.setVisible (editor.getSelected() != nullptr && ! sharedParams (*editor.getSelected()).empty());
    keepButton.setToggleState (editor.keepsSettingsOnModelChange(), juce::dontSendNotification);
    list.repaint();
    repaint();
}

void ModelSelector::rebuildTypes (const std::vector<ModelEntry>& all)
{
    juce::StringArray kinds;
    for (auto& e : all)
        if (! e.header)
            kinds.addIfNotAlreadyThere (modelTypeOf (e));
    kinds.sortNatural();
    if (kinds.contains ("Other")) { kinds.removeString ("Other"); kinds.add ("Other"); } // last
    if (kinds != typeList)
    {
        typeList = kinds;
        if (! typeList.contains (typeFilter))
            typeFilter = {};
        typeBox.clear (juce::dontSendNotification);
        typeBox.addItem ("All types", 1);
        for (int i = 0; i < typeList.size(); ++i)
            typeBox.addItem (typeList[i], i + 2);
        const bool show = typeList.size() > 1;
        if (show != typeBox.isVisible())
        {
            typeBox.setVisible (show);
            resized();
        }
    }
    typeBox.setSelectedId (typeFilter.isEmpty() ? 1 : typeList.indexOf (typeFilter) + 2, juce::dontSendNotification);
}

int ModelSelector::entryAt (int row) const
{
    return juce::isPositiveAndBelow (row, (int) rows.size()) ? rows[(size_t) row].entry : -1;
}

int ModelSelector::firstRowOf (int entry) const
{
    for (size_t r = 0; r < rows.size(); ++r)
        if (rows[r].entry == entry)
            return (int) r;
    return -1;
}

int ModelSelector::currentIndex() const
{
    const auto* b = editor.getSelected().get();
    for (size_t i = 0; i < entries.size(); ++i)
        if (VibeFXEditor::isCurrentEntry (entries[i], b))
            return (int) i;
    return -1;
}

void ModelSelector::step (int delta)
{
    std::vector<int> models;
    for (size_t i = 0; i < entries.size(); ++i)
        if (! entries[i].header) models.push_back ((int) i);
    if (models.empty())
        return;
    const int n = (int) models.size();
    const auto pos = std::find (models.begin(), models.end(), currentIndex());
    int idx = pos == models.end() ? (delta > 0 ? 0 : n - 1) : ((int) (pos - models.begin()) + delta + n) % n;
    chooseEntry (models[(size_t) idx]);
}

void ModelSelector::pickRandom()
{
    std::vector<int> models;
    for (size_t i = 0; i < entries.size(); ++i)
        if (! entries[i].header) models.push_back ((int) i);
    if (! models.empty())
        chooseEntry (models[(size_t) juce::Random::getSystemRandom().nextInt ((int) models.size())]);
}

void ModelSelector::chooseEntry (int entry, bool resetToDefaults)
{
    // Applied on the next message loop turn: applying rebuilds this list (and the panel around it),
    // which must not happen inside the list's own mouse handler.
    if (juce::isPositiveAndBelow (entry, (int) entries.size()) && ! entries[(size_t) entry].header)
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ModelSelector> (this), e = entries[(size_t) entry], resetToDefaults]
        {
            if (safe != nullptr)
                safe->editor.applyEntry (e, resetToDefaults); // the editor refreshes us afterwards
        });
}

// Keyboard: a card is two rows - Up / Down jump over the second half and over headings.
void ModelSelector::selectedRowsChanged (int row)
{
    if (fixingSelection || row < 0)
    {
        lastSelectedRow = row;
        list.repaint();
        return;
    }
    const int down = row >= lastSelectedRow ? 1 : -1;
    int r = row;
    auto isStart = [this] (int rr) { return juce::isPositiveAndBelow (rr, (int) rows.size()) && rows[(size_t) rr].half == 0
                                            && ! entries[(size_t) rows[(size_t) rr].entry].header; };
    if (! isStart (r) && juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
    {
        // a click: the card under the mouse (its top row), never the next one
        const int first = firstRowOf (entryAt (r));
        r = isStart (first) ? first : lastSelectedRow;
    }
    else if (! isStart (r))
    {
        const bool sameCard = juce::isPositiveAndBelow (lastSelectedRow, (int) rows.size()) && entryAt (lastSelectedRow) == entryAt (r);
        if (rows[(size_t) r].half == 1 && ! sameCard)
            r = r - 1; // clicked / moved into the lower half of another card: that card
        else
            while (juce::isPositiveAndBelow (r, (int) rows.size()) && ! isStart (r))
                r += down;
        if (! isStart (r))
            r = lastSelectedRow;
    }
    lastSelectedRow = r;
    if (r != row)
    {
        const juce::ScopedValueSetter<bool> svs (fixingSelection, true);
        if (r >= 0)
        {
            list.selectRow (r, false, true);
            list.scrollToEnsureRowIsOnscreen (r + down);
        }
        else
            list.deselectAllRows(); // a heading is not selectable
    }
    list.repaint(); // both halves of a card show the selection
}

juce::Rectangle<float> ModelSelector::actionRect (Action a, int w, int h)
{
    switch (a)
    {
        case Action::star:   return { (float) w - 27.0f, (float) h * 0.5f - 9.0f, 18.0f, 18.0f };
        case Action::remove: return { (float) w - 49.0f, (float) h * 0.5f - 9.0f, 18.0f, 18.0f };
        case Action::save:   return { (float) w - 54.0f, (float) h * 0.5f - 8.5f, 46.0f, 17.0f };
        case Action::none:   break;
    }
    return {};
}

ModelSelector::Action ModelSelector::actionAt (const ModelEntry& e, juce::Point<int> p, int w, int h) const
{
    if (e.header)
        return Action::none;
    const auto pt = p.toFloat();
    if (! e.preview && actionRect (Action::star, w, h).expanded (3.0f).contains (pt))
        return Action::star;
    if (e.isLibraryFile() && actionRect (Action::remove, w, h).expanded (3.0f).contains (pt))
        return Action::remove;
    if (e.preview && actionRect (Action::save, w, h).expanded (2.0f).contains (pt))
        return Action::save;
    return Action::none;
}

void ModelSelector::runAction (Action a, const ModelEntry& e)
{
    // deferred like chooseEntry: these rebuild the list
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ModelSelector> (this), a, e]
    {
        if (safe == nullptr) return;
        auto& ed = safe->editor;
        if (a == Action::star)   ed.toggleFavorite (e);
        if (a == Action::remove) ed.confirmDeleteFromLibrary (e.file);
        if (a == Action::save)   ed.panel.showNote (ed.saveToLibrary (e.file));
    });
}

void ModelSelector::mouseMove (const juce::MouseEvent& ev)
{
    const auto p = ev.getEventRelativeTo (&list).getPosition();
    const int row = list.getRowContainingPosition (p.x, p.y);
    const int entry = entryAt (row);
    Action act = Action::none;
    if (entry >= 0)
    {
        const int top = list.getRowPosition (firstRowOf (entry), true).getY();
        act = actionAt (entries[(size_t) entry], { p.x, p.y - top }, list.getVisibleRowWidth(), unitH * 2);
    }
    if (entry != hoverEntry || act != hoverAction)
    {
        hoverEntry = entry;
        hoverAction = act;
        list.repaint();
    }
    list.setMouseCursor (act != Action::none ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void ModelSelector::mouseExit (const juce::MouseEvent&)
{
    if (hoverEntry >= 0 && ! list.isMouseOver (true))
    {
        hoverEntry = -1;
        hoverAction = Action::none;
        list.repaint();
    }
}

void ModelSelector::listBoxItemClicked (int row, const juce::MouseEvent& ev)
{
    const int entry = entryAt (row);
    if (entry < 0 || entries[(size_t) entry].header)
        return;
    if (ev.mods.isPopupMenu())
    {
        showRowMenu (entry);
        return;
    }
    const auto p = ev.getEventRelativeTo (&list).getPosition();
    const int top = list.getRowPosition (firstRowOf (entry), true).getY();
    const auto act = actionAt (entries[(size_t) entry], { p.x, p.y - top }, list.getVisibleRowWidth(), unitH * 2);
    if (act != Action::none)
        runAction (act, entries[(size_t) entry]);
    else
        chooseEntry (entry);
}

juce::String ModelSelector::getTooltipForRow (int row)
{
    const int entry = entryAt (row);
    if (entry < 0 || entries[(size_t) entry].header)
        return {};
    const auto& e = entries[(size_t) entry];
    juce::String tip = e.fullName.isNotEmpty() ? e.fullName : e.label;
    if (e.detail.isNotEmpty()) tip << "\n" << e.detail;
    if (const auto* it = e.isLibraryFile() ? editor.libraryIndex.find (e.file) : nullptr)
    {
        if (it->tone.isNotEmpty() && it->tone != it->name) tip << "\nPack: " << it->tone;
        if (it->tags.size() > 0)                           tip << "\nTags: " << it->tags.joinIntoString (", ");
    }
    if (e.isFile())            tip << "\n" << e.file.getFullPathName();
    if (e.preview)
        tip << "\n\nLive / Temp: plays now, not saved. The next TONE3000 model replaces it.\nSave: keep it in My library.";
    else
        tip << "\n\nClick: load  -  Star: favorite (moves to the top)"
            << (e.isLibraryFile() ? "  -  Bin: delete" : "") << "  -  Right-click: more  -  Drag onto a block";
    return tip;
}

juce::var ModelSelector::getDragSourceDescription (const juce::SparseSet<int>& rowsToDrag)
{
    if (rowsToDrag.isEmpty())
        return {};
    const int entry = entryAt (rowsToDrag[0]);
    if (entry < 0)
        return {};
    const auto d = entries[(size_t) entry].dragDescription();
    return d.isNotEmpty() ? juce::var (d) : juce::var();
}

void ModelSelector::showRowMenu (int entry)
{
    if (! juce::isPositiveAndBelow (entry, (int) entries.size()))
        return;
    const auto e = entries[(size_t) entry];
    const auto block = editor.getSelected();
    if (block == nullptr || e.header)
        return;
    const bool current = VibeFXEditor::isCurrentEntry (e, block.get());
    const auto* libItem = e.isLibraryFile() ? editor.libraryIndex.find (e.file) : nullptr;
    const bool hasFile = block->acceptsFiles() && block->getStateFile() != juce::File();

    juce::PopupMenu menu;
    menu.addSectionHeader (e.fullName.isNotEmpty() ? e.fullName : e.label);
    menu.addItem (1, current ? "Loaded in this slot" : "Replace with this model", ! current);
    menu.addItem (2, "Replace, reset settings to defaults", ! current || e.model != nullptr);
    menu.addSeparator();
    if (e.preview)
    {
        menu.addItem (10, "Save to My library");
        menu.addItem (11, "Discard (remove the Temp position)", ! current);
    }
    else
        menu.addItem (5, e.favorite ? "Remove from favorites" : "Add to favorites (pin to the top)");
    menu.addItem (3, block->bypassed.load() ? "Enable block" : "Bypass block");
    menu.addItem (4, "Duplicate block with this model (compare)");
    menu.addSeparator();
    menu.addItem (6, "Reveal in browser", libItem != nullptr);
    if (libItem != nullptr)
    {
        menu.addItem (9, "Rename, slot...");
        menu.addItem (12, "Delete from library (Recycle Bin)...");
    }
    if (current)
        editor.addModelProfileMenu (menu, block, 100);
    menu.addSeparator();
    menu.addItem (7, "Clear slot (unload capture / IR)", hasFile);
    menu.addItem (8, "Remove block from chain");

    menu.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<ModelSelector> (this), e, block, entry] (int r)
    {
        if (safe == nullptr || r <= 0)
            return;
        auto& ed = safe->editor;
        switch (r)
        {
            case 1: safe->chooseEntry (entry); break;
            case 2: safe->chooseEntry (entry, true); break;
            case 3: ed.toggleBypass (block); break;
            case 4: ed.duplicateWithEntry (e); break;
            case 5: ed.toggleFavorite (e); break;
            case 6: ed.revealInBrowser (e.file); break;
            case 7: ed.clearBlockFile (block); break;
            case 8: ed.removeBlock (block); break;
            case 9:
                if (const auto* it = ed.libraryIndex.find (e.file))
                    ed.browser.library.showMenuFor (*it);
                break;
            case 10: ed.panel.showNote (ed.saveToLibrary (e.file)); break;
            case 11: ed.discardLiveTemp (categoryOf (block.get())); break;
            case 12: ed.confirmDeleteFromLibrary (e.file); break;
            default:
                if (r >= 100 && r < 120)
                    ed.handleModelProfileMenu (block, r - 100);
                break;
        }
    });
}

void ModelSelector::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    const int entry = entryAt (row);
    if (entry < 0)
        return;
    const auto& e = entries[(size_t) entry];
    if (e.header)
    {
        drawHeaderRow (g, e.label, w, h);
        return;
    }
    // both halves paint the whole card, shifted
    const int first = firstRowOf (entry);
    g.setOrigin (0, -(row - first) * unitH);
    paintCard (entry, g, w, unitH * 2, list.isRowSelected (first));
}

void ModelSelector::paintCard (int entry, juce::Graphics& g, int w, int h, bool isSelected)
{
    const auto& e = entries[(size_t) entry];
    const auto* b = editor.getSelected().get();
    const bool current = VibeFXEditor::isCurrentEntry (e, b);
    const bool off = current && b != nullptr && b->bypassed.load();
    const bool hover = entry == hoverEntry;
    const auto card = juce::Rectangle<float> (3.0f, 1.5f, (float) w - 6.0f, (float) h - 3.0f);

    // dark row, thin divider, a colour strip by the kind of model; the playing one: green frame
    g.setColour (Colours::field.brighter (current ? 0.10f : hover ? 0.07f : isSelected ? 0.05f : 0.02f));
    g.fillRoundedRectangle (card, 7.0f);
    const auto stripCol = current ? Colours::good : modelKindColour (e, b);
    g.setColour (stripCol.withAlpha (off ? 0.5f : 1.0f));
    g.fillRoundedRectangle (card.getX() + 3.0f, card.getY() + 6.0f, 3.0f, card.getHeight() - 12.0f, 1.5f);
    if (current)
    {
        g.setColour ((off ? Colours::textDim : Colours::good).withAlpha (0.95f));
        g.drawRoundedRectangle (card.reduced (0.5f), 7.0f, 1.2f);
    }
    else
    {
        g.setColour (Colours::outline.withAlpha (0.35f));
        g.fillRect (12.0f, (float) h - 0.5f, (float) w - 24.0f, 1.0f);
    }
    if (e.preview) // Live / Temp: dashed outline in the warning colour, so it never reads as saved
    {
        juce::Path outline;
        outline.addRoundedRectangle (card.reduced (0.5f), 7.0f);
        juce::Path dashed;
        const float dashes[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (Colours::warn.withAlpha (0.75f));
        g.fillPath (dashed);
    }

    // miniature of the pedal / amp / cab
    const juce::Rectangle<float> iconArea (13.0f, 5.0f, 38.0f, (float) h - 10.0f);
    if (off) g.beginTransparencyLayer (0.5f);
    g.setOpacity (1.0f); // drawImage uses the current colour's alpha: the divider above left it at 35 %
    g.drawImage (modelIcon (e, b), iconArea, juce::RectanglePlacement::centred);
    if (off) g.endTransparencyLayer();

    // name, then status badges inline; a second line says what it is
    const float textX = 58.0f;
    const float right = (float) w - (e.preview ? 60.0f : e.isLibraryFile() && hover ? 54.0f : 32.0f);
    const auto nameFont = uiFont (12.5f, Weight::semiBold);
    juce::StringArray badges;
    if (e.preview) badges.add ("LIVE");
    if (off)        badges.add ("OFF");
    if (current && b != nullptr && VibeFXEditor::isEdited (*b)) badges.add ("EDITED");
    if (editor.usedElsewhereInChain (e, b)) badges.add ("IN CHAIN");
    // the name gets the room first; badges follow only while they fit (the tooltip has the rest)
    const float nameW = juce::jmin (right - textX, uiTextWidth (nameFont, e.label) + 2.0f);
    g.setFont (nameFont);
    g.setColour (Colours::text.withAlpha (off ? 0.5f : current ? 1.0f : 0.9f));
    g.drawText (e.label, juce::Rectangle<float> (textX, 5.0f, nameW, 18.0f), juce::Justification::centredLeft, true);
    drawBadgeRow (g, badges, textX + nameW + 6.0f, 7.0f, right);

    juce::String sub;
    if (e.preview)            sub = "Temp / not saved";
    else if (e.model != nullptr) // the kind says more than the slot's category everybody shares
    {
        const auto kind = modelTypeOf (e);
        sub = "Stock / " + (kind == "Other" ? e.model->category : kind);
    }
    else                      sub = e.kindBadge() + " / " + (e.detail.isNotEmpty() ? e.detail : juce::String ("Saved"));
    g.setFont (uiFont (10.5f));
    g.setColour (Colours::textDim.withAlpha (off ? 0.6f : 0.9f));
    g.drawText (sub, juce::Rectangle<float> (textX, 24.0f, right - textX, 14.0f), juce::Justification::centredLeft, true);

    // actions: star always (favorite), bin on hover (library files), Save (temp)
    if (! e.preview)
    {
        const auto sr = actionRect (Action::star, w, h).reduced (1.5f);
        const bool hot = hover && hoverAction == Action::star;
        // the playing model's star is green; other favorites amber
        const auto favCol = current ? Colours::good : Colours::accent;
        drawStarShape (g, sr, e.favorite, e.favorite ? favCol.brighter (hot ? 0.3f : 0.0f)
                                                  : current ? Colours::good.withAlpha (hot ? 1.0f : 0.8f)
                                                            : (hot ? Colours::text : Colours::textDim.withAlpha (0.75f)));
    }
    if (e.isLibraryFile() && hover)
    {
        const auto br = actionRect (Action::remove, w, h).reduced (3.0f);
        const bool hot = hoverAction == Action::remove;
        g.setColour (hot ? juce::Colour (0xffd07a5a) : Colours::textDim.withAlpha (0.7f));
        g.fillRect (br.getX(), br.getY() + 1.0f, br.getWidth(), 1.6f);
        g.fillRect (br.getCentreX() - 2.0f, br.getY() - 0.8f, 4.0f, 1.6f);
        juce::Path body;
        body.addRoundedRectangle (br.getX() + 1.5f, br.getY() + 3.6f, br.getWidth() - 3.0f, br.getHeight() - 4.0f, 1.5f);
        g.strokePath (body, juce::PathStrokeType (1.3f));
        g.drawLine (br.getCentreX() - 1.6f, br.getY() + 6.0f, br.getCentreX() - 1.6f, br.getBottom() - 2.5f, 1.0f);
        g.drawLine (br.getCentreX() + 1.6f, br.getY() + 6.0f, br.getCentreX() + 1.6f, br.getBottom() - 2.5f, 1.0f);
    }
    if (e.preview)
    {
        const auto sv = actionRect (Action::save, w, h);
        const bool hot = hover && hoverAction == Action::save;
        g.setColour (Colours::warn.withAlpha (hot ? 0.9f : 0.65f));
        g.fillRoundedRectangle (sv, 4.0f);
        g.setColour (Colours::bg);
        g.setFont (uiFont (10.5f, Weight::semiBold));
        g.drawText ("Save", sv, juce::Justification::centred);
    }
}

void ModelSelector::paint (juce::Graphics& g)
{
    depth::well (g, list.getBounds().toFloat().expanded (3.0f), 12.0f);
    depth::well (g, search.getBounds().toFloat(), 9.0f);
    {
        // a bouquet grows in the empty part of the list well (short lists: cabs, few captures)
        const auto lb = list.getBounds().toFloat();
        const float usedH = (float) rows.size() * (float) unitH;
        const float free = lb.getHeight() - usedH;
        if (free > 90.0f)
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (lb.withTrimmedTop (usedH + 6.0f).toNearestInt());
            vfx::ui::ornaments::bouquet (g, { lb.getCentreX(), lb.getBottom() + 4.0f }, -juce::MathConstants<float>::halfPi,
                                         juce::jmin (free * 0.8f, 150.0f), vfx::ui::ornaments::uiInks().withAlpha (0.5f), 11);
        }
    }
    // magnifier in the search box
    {
        const auto sb = search.getBounds().toFloat();
        const juce::Rectangle<float> lens (sb.getX() + 9.0f, sb.getCentreY() - 6.0f, 9.0f, 9.0f);
        g.setColour (Colours::textDim);
        g.drawEllipse (lens, 1.4f);
        g.drawLine (lens.getRight() - 1.0f, lens.getBottom() - 1.0f, lens.getRight() + 3.0f, lens.getBottom() + 3.0f, 1.6f);
    }
    depth::caption (g, "Model", { 2.0f, 0.0f, 80.0f, 20.0f });
    if (entries.empty())
    {
        g.setFont (uiFont (12.0f));
        g.drawFittedText (editor.getSelected() == nullptr ? juce::String()
                                                          : juce::String ("No models yet - try some in the TONE3000 tab (right), Save the ones you like, or drop files here."),
                          list.getBounds().reduced (8), juce::Justification::centredTop, 4);
    }
}

void ModelSelector::resized()
{
    auto r = getLocalBounds();
    auto caption = r.removeFromTop (22); // "MODEL" caption + Keep levels
    keepButton.setBounds (caption.removeFromRight (84).reduced (0, 2));
    auto top = r.removeFromTop (28);
    nextButton.setBounds (top.removeFromRight (28).reduced (0, 2));
    top.removeFromRight (3);
    prevButton.setBounds (top.removeFromRight (28).reduced (0, 2));
    top.removeFromRight (4);
    dropdown.setBounds (top.reduced (0, 2));
    r.removeFromTop (6);
    search.setBounds (r.removeFromTop (26));
    r.removeFromTop (6);
    if (typeBox.isVisible())
    {
        typeBox.setBounds (r.removeFromTop (26));
        r.removeFromTop (6);
    }
    auto chips = r.removeFromTop (24);
    for (auto* c : { &chipAll, &chipChain, &chipFav })
    {
        const int cw = c == &chipChain ? 96 : c == &chipFav ? 50 : 46;
        c->setBounds (chips.removeFromLeft (cw));
        chips.removeFromLeft (6);
    }
    r.removeFromTop (6);
    list.setBounds (r);
}

// ===========================================================================
// BlockPanel (inspector)
// ===========================================================================
BlockPanel::BlockPanel (VibeFXEditor& owner) : editor (owner), selector (owner)
{
    loadButton.setTooltip ("Load a capture / IR file from disk (it goes into the Live / Temp position until you Save it)");
    loadButton.onClick = [this]
    {
        if (block == nullptr)
            return;
        chooser = std::make_unique<juce::FileChooser> ("Load into " + block->name, editor.proc.getLibraryFolder(), block->getFileWildcard());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, b = block] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile())
                                      editor.loadFileIntoBlock (b, f);
                              });
    };
    clearButton.onClick = [this]
    {
        if (block != nullptr)
            editor.clearBlockFile (block);
    };

    packCaption.setFont (capsFont (10.5f));
    packCaption.setColour (juce::Label::textColourId, Colours::caption);
    packCaption.setJustificationType (juce::Justification::centredLeft);
    packCaption.setTooltip ("Captures in this TONE3000 pack: the same gear at other channels, gain settings or mics");
    packBox.setTooltip ("Other captures of this TONE3000 pack - pick one to play it in this block");
    packBox.onChange = [this] { choosePackEntry (packBox.getSelectedItemIndex()); };
    packPrev.setTooltip ("Previous capture of the pack");
    packNext.setTooltip ("Next capture of the pack");
    packPrev.onClick = [this] { if (const int i = currentPackIndex(); ! pack.empty()) choosePackEntry ((i <= 0 ? (int) pack.size() : i) - 1); };
    packNext.onClick = [this] { if (const int i = currentPackIndex(); ! pack.empty()) choosePackEntry ((i + 1) % (int) pack.size()); };
    for (juce::Component* c : { (juce::Component*) &packCaption, (juce::Component*) &packBox, (juce::Component*) &packPrev, (juce::Component*) &packNext })
        addChildComponent (c);

    // A/B: A = the slot before you started trying models, B = the latest candidate
    for (auto* bt : { &abA, &abB })
    {
        bt->setClickingTogglesState (false);
        bt->setColour (juce::TextButton::buttonOnColourId, Colours::accent);
        bt->setColour (juce::TextButton::textColourOnId, Colours::field);
        addChildComponent (bt);
    }
    abA.onClick = [this] { editor.abSelect (false); };
    abB.onClick = [this] { editor.abSelect (true); };
    abMatch.setTooltip ("Match level: trim B's Level / Master so it sounds as loud as A (play through both first)");
    abMatch.onClick = [this] { editor.abMatchLevel(); };
    abDone.setTooltip ("Done comparing: keep what is playing now");
    abDone.onClick = [this] { editor.abClear(); };
    abLevel.setFont (uiFont (10.5f));
    abLevel.setJustificationType (juce::Justification::centredLeft);
    abLevel.setBorderSize ({});
    abLevel.setColour (juce::Label::textColourId, Colours::textDim);
    addChildComponent (abMatch);
    addChildComponent (abDone);
    addChildComponent (abLevel);
    resetButton.setTooltip ("Back to the current model's settings");
    resetButton.onClick = [this]
    {
        if (block == nullptr)
            return;
        if (auto* m = vfx::findModel (categoryOf (block.get()), block->modelName); m != nullptr && m->typeId == block->typeId)
            vfx::applyModelParams (*block, *m);
        else
            for (auto& prm : block->params)
                prm->set (prm->defaultValue);
        setBlock (block);
    };

    face.onBypassChanged = [this]
    {
        if (block != nullptr)
            editor.bypassChanged (block.get());
    };
    face.onParamChanged = [this] { editor.refreshTiles(); };
    addChildComponent (face);

    bypassButton.setClickingTogglesState (false);
    bypassButton.setTooltip ("Block on / bypassed - same as the pedal's footswitch below or the LED in the chain");
    bypassButton.onClick = [this] { if (block != nullptr) editor.toggleBypass (block); };
    addChildComponent (bypassButton);

    status.setColour (juce::Label::textColourId, Colours::textDim);
    status.setFont (uiFont (11.0f));
    status.setBorderSize ({});
    addChildComponent (selector);
    addChildComponent (loadButton);
    addChildComponent (clearButton);
    addChildComponent (status);
    addChildComponent (warnBadge);
    addChildComponent (resetButton);
}

void BlockPanel::setBlock (vfx::BlockPtr b)
{
    if (b != block)
        noteUntil = 0; // a note about the previous block
    block = std::move (b);
    sliders.clear();
    labels.clear();
    toggles.clear();
    quickButtons.clear();

    // Pitch: one-click intervals / tunings, like the Archetype pitch section
    if (block != nullptr && block->typeId == "pitch")
        for (int st : { -12, -7, -5, -4, -3, -2, -1, 0, 1, 2, 5, 7, 12 })
        {
            auto* qb = quickButtons.add (new juce::TextButton (st > 0 ? "+" + juce::String (st) : juce::String (st)));
            qb->setClickingTogglesState (false);
            qb->setTooltip (st == 0 ? "No shift" : juce::String (std::abs (st)) + " semitone" + (std::abs (st) == 1 ? "" : "s") + (st < 0 ? " down" : " up"));
            qb->onClick = [this, st]
            {
                if (block == nullptr) return;
                if (auto* prm = block->findParam ("semis")) prm->set ((float) st);
                if (auto* prm = block->findParam ("fine")) prm->set (0.0f);
                block->modelName = st == 0 ? juce::String ("Transpose") : (st > 0 ? "+" : "") + juce::String (st) + " semitones";
                for (auto* m : vfx::getModelsForCategory ("Pitch")) // name it after a preset when one matches
                    for (auto& [id, v] : m->values)
                        if (id == "semis" && juce::roundToInt (v) == st)
                        {
                            bool full = true;
                            for (auto& [id2, v2] : m->values) if (id2 == "mix" && v2 < 0.99f) full = false;
                            if (full) block->modelName = m->name;
                        }
                setBlock (block);
                editor.refreshTiles();
            };
            addAndMakeVisible (qb);
        }

    const bool hasBlock = block != nullptr;
    selector.setVisible (hasBlock);
    resetButton.setVisible (hasBlock);
    bypassButton.setVisible (hasBlock);
    loadButton.setVisible (hasBlock && block->acceptsFiles());
    clearButton.setVisible (hasBlock && block->acceptsFiles());
    status.setVisible (hasBlock);
    if (! hasBlock)
        warnBadge.setVisible (false);
    updatePack (true);

    auto faceSpec = hasBlock ? vfx::ui::faceFor (*block) : std::nullopt;
    if (hasBlock && ! faceSpec && block->typeId != "nam_amp" && block->typeId != "cab")
        faceSpec = captureFace (*block); // NAM pedal / IR captures: live knobs and footswitch
    usingFace = faceSpec.has_value();
    modeLabels.clear();
    if (faceSpec)
        for (auto& k : faceSpec->knobs)
            if (k.labelParam.isNotEmpty())
                modeLabels[k.param] = { k.labelParam, k.labelsByChoice };
    juce::StringArray onFace; // params the pedal face controls
    if (usingFace)
    {
        face.setBlock (block, *faceSpec);
        for (auto& k : faceSpec->knobs) onFace.add (k.param);
        for (auto& f : faceSpec->faders) onFace.add (f.param);
        for (auto& sc : faceSpec->screens) if (sc.param.isNotEmpty()) onFace.add (sc.param);
        for (auto& st : faceSpec->stomps) if (st.param.isNotEmpty()) onFace.add (st.param);
        auto addPositions = [&onFace] (const std::vector<vfx::ui::LeverPosition>& positions)
        {
            for (auto& pos : positions)
                for (auto& [id, v] : pos.values) onFace.add (id);
        };
        for (auto& sw : faceSpec->switches) addPositions (sw.positions);
        for (auto& b : faceSpec->buttons) addPositions (b.positions);
    }
    else if (hasBlock)
    {
        vfx::ui::PedalFaceView::GearKnobs knobs;
        if (block->typeId == "nam_amp" && block->getLoadedFile() != juce::File())
            knobs = [this, b = block.get()] (juce::Rectangle<float> area)
            {
                std::vector<vfx::ui::PedalFaceView::GearKnob> out;
                for (auto& s : vfx::ui::ampKnobSpots (area, editor.displayNameFor (*b)))
                    out.push_back ({ s.param, s.centre, s.radius });
                const auto pw = vfx::ui::ampPowerSpot (area, editor.displayNameFor (*b));
                out.push_back ({ vfx::ui::PedalFaceView::powerSpot, pw.centre, pw.radius }); // power switches: on / bypass
                return out;
            };
        face.setGear (block, [this] (juce::Graphics& g, juce::Rectangle<float> area, const vfx::Block& b)
                      { paintGear (g, area, b, editor.displayNameFor (b)); }, knobs);
    }
    else
        face.setBlock (nullptr, {});
    usingFace = hasBlock; // every block gets the stage, its controls go in rows below
    face.setVisible (usingFace);

    if (hasBlock)
    {
        for (auto& prmPtr : block->params)
        {
            auto* prm = prmPtr.get();
            if (prm->hidden) // pedal knobs are repeated here too, as plain controls
                continue;
            if (prm->isToggle)
            {
                auto* t = toggles.add (new juce::ToggleButton (prm->name));
                t->setToggleState (prm->get() > 0.5f, juce::dontSendNotification);
                t->getProperties().set ("paramId", prm->id);
                t->onClick = [this, prm, t]
                {
                    prm->set (t->getToggleState() ? 1.0f : 0.0f);
                    if (prm->id == "sync") updateSyncControls();
                };
                addAndMakeVisible (t);
                continue;
            }

            auto* s = sliders.add (new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
            s->setColour (juce::Slider::rotarySliderFillColourId, Colours::good);
            s->setColour (juce::Slider::textBoxTextColourId, Colours::good);
            s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 84, 18);
            s->setRange (prm->minValue, prm->maxValue, prm->step > 0.0f ? (double) prm->step : 0.0);
            if (prm->skewCentre > prm->minValue && prm->skewCentre < prm->maxValue)
                s->setSkewFactorFromMidPoint (prm->skewCentre);
            s->setDoubleClickReturnValue (true, prm->defaultValue);
            if (prm->step > 0.0f) // selectors: a step every ~36 px of drag, not 1/250 of the range
                if (const float steps = (prm->maxValue - prm->minValue) / prm->step; steps >= 1.0f && steps <= 12.0f)
                    s->setMouseDragSensitivity (juce::jmax (60, juce::roundToInt (steps * 36.0f)));

            const bool isPercent = prm->minValue == 0.0f && prm->maxValue == 1.0f && prm->suffix.isEmpty();
            const bool isGate = prm->id == "gate";
            const bool isInt = prm->step >= 1.0f;
            const auto suffix = prm->suffix;
            const auto choices = prm->choices;
            const auto display = prm->display;
            const float minV = prm->minValue, maxV = prm->maxValue, centre = prm->skewCentre;
            s->textFromValueFunction = [isPercent, isGate, isInt, suffix, choices, display, minV, maxV, centre] (double v)
            {
                if (! choices.isEmpty()) return choices[juce::jlimit (0, choices.size() - 1, juce::roundToInt (v))];
                if (isGate && v <= -95.5) return juce::String ("Off");
                if (display != vfx::BlockParam::Display::raw)
                    return vfx::scaledDisplayText (display, vfx::paramToNorm (minV, maxV, centre, (float) v));
                if (isInt) return juce::String (juce::roundToInt (v)) + suffix;
                if (isPercent) return juce::String (juce::roundToInt (v * 100.0)) + " %";
                const int decimals = std::abs (v) >= 100.0 ? 0 : 1;
                return juce::String (v, decimals) + suffix;
            };
            s->valueFromTextFunction = [isPercent, choices, display, minV, maxV, centre] (const juce::String& t)
            {
                if (! choices.isEmpty()) return (double) juce::jmax (0, choices.indexOf (t.trim()));
                if (display != vfx::BlockParam::Display::raw)
                    return (double) vfx::normToParamValue (minV, maxV, centre, vfx::scaledDisplayToNorm (display, t));
                const double v = t.retainCharacters ("-0123456789.").getDoubleValue();
                return isPercent ? v / 100.0 : v;
            };
            s->setValue (prm->get(), juce::dontSendNotification);
            s->updateText(); // setValue doesn't refresh the box when the value is unchanged
            s->onValueChange = [prm, s] { prm->set ((float) s->getValue()); };
            addAndMakeVisible (s);

            s->getProperties().set ("paramId", prm->id);
            auto* l = labels.add (new juce::Label ({}, prm->name.toUpperCase()));
            l->setJustificationType (juce::Justification::centred);
            l->setFont (capsFont (10.5f));
            l->setColour (juce::Label::textColourId, Colours::caption);
            addAndMakeVisible (l);
        }
    }

    selector.refresh();
    updateSyncControls();
    updateModeLabels();
    refreshStatus();
    refreshAb();
    refreshBypass();
    resized();
    repaint();
}

void BlockPanel::refreshBypass()
{
    if (block == nullptr)
        return;
    const bool off = block->bypassed.load();
    const auto txt = off ? juce::String ("Bypassed") : juce::String ("On");
    if (bypassButton.getButtonText() != txt)
    {
        bypassButton.setButtonText (txt);
        bypassButton.setColour (juce::TextButton::buttonColourId, off ? Colours::field : Colours::onGreen);
        bypassButton.setColour (juce::TextButton::textColourOffId, off ? Colours::warn : Colours::field);
        face.repaint(); // the pedal's LED / footswitch on the stage
        repaint();      // title dims with the block
    }
}

void BlockPanel::refreshAb()
{
    const bool show = block != nullptr && editor.hasAbFor (block.get());
    const auto& ab = editor.getAb();
    juce::String lvl;
    auto lvlColour = Colours::textDim;
    if (show)
    {
        const auto nameB = ab.onB ? editor.displayNameFor (*block) : ab.nameB;
        const auto nameA = ab.onB ? ab.nameA : editor.displayNameFor (*block);
        abA.setToggleState (! ab.onB, juce::dontSendNotification);
        abB.setToggleState (ab.onB, juce::dontSendNotification);
        abA.setTooltip ("A (before): " + nameA);
        abB.setTooltip ("B (candidate): " + nameB);
        const bool off = block->bypassed.load();
        if (off)
        {
            lvl = "block bypassed";
            lvlColour = Colours::warn;
        }
        else if (ab.countA > 10 && ab.countB > 10)
        {
            const float diff = ab.levelB - ab.levelA;
            lvl = "B " + juce::String (diff >= 0.0f ? "+" : "") + juce::String (diff, 1) + " dB vs A";
            lvlColour = Colours::good;
        }
        else
            lvl = "play to compare level";
        abMatch.setEnabled (! off && ab.onB && ab.countA > 10 && ab.countB > 10
                            && (block->findParam ("level") != nullptr || block->findParam ("output") != nullptr));
    }
    else
    {
        abA.setToggleState (false, juce::dontSendNotification);
        abB.setToggleState (false, juce::dontSendNotification);
        abA.setTooltip ("A/B: pick another model in the list, then switch between the two here");
        abB.setTooltip (abA.getTooltip());
        abMatch.setEnabled (false);
        lvl = "pick another model";
    }
    if (lvl != abLevel.getText())
        abLevel.setText (lvl, juce::dontSendNotification);
    abLevel.setColour (juce::Label::textColourId, lvlColour);
    abA.setEnabled (show);
    abB.setEnabled (show);

    // the Compare card is always there for a block; Done only while comparing
    const bool card = block != nullptr;
    for (auto* c : std::initializer_list<juce::Component*> { &abA, &abB, &abMatch, &abLevel })
        c->setVisible (card);
    abDone.setVisible (show);
    if (show != abVisible)
    {
        abVisible = show;
        resized();          // Done button joins / leaves the row
        repaint (compareCard);
    }
}

// Synced blocks: Time / Rate give way to Note, and the other way round.
void BlockPanel::updateSyncControls()
{
    if (block == nullptr)
        return;
    const auto* sync = block->findParam ("sync");
    const bool synced = sync != nullptr && sync->get() > 0.5f;
    for (int i = 0; i < sliders.size(); ++i)
    {
        const auto id = sliders[i]->getProperties()["paramId"].toString();
        if (sync == nullptr)
            continue;
        const bool enabled = id == "note" ? synced : vfx::isSyncedTimeParam (id) ? ! synced : true;
        sliders[i]->setEnabled (enabled);
        sliders[i]->setAlpha (enabled ? 1.0f : 0.4f);
        labels[i]->setAlpha (enabled ? 1.0f : 0.4f);
    }
}

void BlockPanel::showNote (const juce::String& text)
{
    noteUntil = juce::Time::getMillisecondCounter() + 6000;
    status.setText (text, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, Colours::accent);
}

// Pedal knobs and the plain controls under it show the same params: follow changes made on the
// pedal (or by automation) without fighting a control that is being dragged.
void BlockPanel::syncControls()
{
    if (block == nullptr)
        return;
    for (auto* s : sliders)
        if (! s->isMouseButtonDown())
            if (auto* prm = block->findParam (s->getProperties()["paramId"].toString()))
                if (std::abs (s->getValue() - (double) prm->get()) > 1.0e-6)
                    s->setValue (prm->get(), juce::dontSendNotification);
    bool syncChanged = false;
    for (auto* t : toggles)
        if (auto* prm = block->findParam (t->getProperties()["paramId"].toString()))
            if (const bool on = prm->get() > 0.5f; on != t->getToggleState())
            {
                t->setToggleState (on, juce::dontSendNotification);
                syncChanged = syncChanged || prm->id == "sync";
            }
    if (syncChanged)
        updateSyncControls();
    updateModeLabels();
}

// multi-mode units: the knob captions say what the knob does in the current mode ("-" = unused)
void BlockPanel::updateModeLabels()
{
    if (block == nullptr || modeLabels.empty())
        return;
    for (int i = 0; i < sliders.size() && i < labels.size(); ++i)
    {
        const auto id = sliders[i]->getProperties()["paramId"].toString();
        auto it = modeLabels.find (id);
        if (it == modeLabels.end())
            continue;
        auto* sel = block->findParam (it->second.first);
        auto* prm = block->findParam (id);
        if (sel == nullptr || prm == nullptr)
            continue;
        const int ci = juce::roundToInt (sel->get());
        juce::String text = prm->name.toUpperCase();
        bool unused = false;
        if (juce::isPositiveAndBelow (ci, it->second.second.size()))
        {
            const auto& lab = it->second.second[ci];
            unused = lab == "-";
            if (! unused) text << " (" << lab << ")";
        }
        if (labels[i]->getText() != text)
            labels[i]->setText (text, juce::dontSendNotification);
        labels[i]->setAlpha (unused ? 0.4f : 1.0f);
        sliders[i]->setAlpha (unused ? 0.4f : 1.0f);
    }
}

int BlockPanel::currentPackIndex() const
{
    for (size_t i = 0; i < pack.size(); ++i)
        if (pack[i].local != juce::File() && pack[i].local == packFor)
            return (int) i;
    const auto name = packFor.getFileNameWithoutExtension();
    for (size_t i = 0; i < pack.size(); ++i) // not on disk under the expected name: match by name
        if (pack[i].name == name)
            return (int) i;
    return -1;
}

void BlockPanel::updatePack (bool force)
{
    const auto f = block != nullptr && block->acceptsFiles() ? block->getStateFile() : juce::File();
    if (! force && f == packFor)
        return;
    packFor = f;
    pack.clear();
    packTotal = 0;
    packTone = juce::var();
    packSlot.clear();

    const auto json = f != juce::File() ? toneJsonFor (f) : juce::var();
    const auto tone = vfx::t3k::Tone::fromVar (json["tone"]);
    if (tone.id > 0)
    {
        packTone = json["tone"];
        packSlot = json["vibefx"]["category"].toString();
        packTotal = tone.modelsCount;
        const auto lib = editor.proc.getLibraryFolder();
        const auto cache = vfx::t3k::Client::getPreviewCacheRoot();
        if (auto it = editor.packModels.find (tone.id); it != editor.packModels.end())
        {
            for (auto& m : it->second)
            {
                PackEntry e { m.name, m, {} };
                const auto lf = vfx::t3k::Client::fileForModel (lib, tone, m), cf = vfx::t3k::Client::fileForModel (cache, tone, m);
                e.local = lf.existsAsFile() ? lf : cf.existsAsFile() ? cf : juce::File();
                pack.push_back (e);
            }
            packTotal = juce::jmax (packTotal, (int) pack.size());
        }
        else
        {
            // until the full list arrives (or offline): the captures of this pack already on disk
            juce::StringArray seen;
            for (const auto& root : { lib, cache })
            {
                const auto dir = vfx::t3k::Client::folderForTone (root, tone);
                if (! dir.isDirectory()) continue;
                auto files = dir.findChildFiles (juce::File::findFiles, false, "*.nam;*.wav");
                files.sort();
                for (auto& file : files)
                    if (! seen.contains (file.getFileName()))
                    {
                        seen.add (file.getFileName());
                        pack.push_back ({ file.getFileNameWithoutExtension(), {}, file });
                    }
            }
            if (pack.empty())
                pack.push_back ({ f.getFileNameWithoutExtension(), {}, f });
            if (packTotal > (int) pack.size())
                editor.requestPackModels (tone);
        }
    }

    packBox.clear (juce::dontSendNotification);
    for (size_t i = 0; i < pack.size(); ++i)
        packBox.addItem (pack[i].name + (pack[i].local == juce::File() ? juce::String ("   (download)") : juce::String()), (int) i + 1);
    const int cur = currentPackIndex();
    if (cur >= 0)
        packBox.setSelectedItemIndex (cur, juce::dontSendNotification);

    const bool show = block != nullptr && juce::jmax (packTotal, (int) pack.size()) > 1;
    const int n = juce::jmax (packTotal, (int) pack.size());
    packCaption.setText ("Pack: " + juce::String (cur >= 0 ? cur + 1 : 0) + " of " + juce::String (n)
                         + (n > (int) pack.size() ? "  (loading...)" : juce::String()), juce::dontSendNotification);
    const bool changed = show != packBox.isVisible();
    for (juce::Component* c : { (juce::Component*) &packCaption, (juce::Component*) &packBox, (juce::Component*) &packPrev, (juce::Component*) &packNext })
        c->setVisible (show);
    packPrev.setEnabled (pack.size() > 1);
    packNext.setEnabled (pack.size() > 1);
    if (changed)
        resized();
}

void BlockPanel::choosePackEntry (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) pack.size()) || block == nullptr)
        return;
    const auto e = pack[(size_t) index];
    if (index == currentPackIndex())
        return;
    if (e.local.existsAsFile())
    {
        showNote (editor.loadFileForSlot (e.local, packSlot, false));
        return;
    }
    if (e.model.id == 0)
        return;
    const auto tone = vfx::t3k::Tone::fromVar (packTone);
    const auto cacheRoot = vfx::t3k::Client::getPreviewCacheRoot();
    const auto cacheFile = vfx::t3k::Client::fileForModel (cacheRoot, tone, e.model);
    showNote ("Downloading " + e.name + " from TONE3000...");
    editor.proc.tone3000->downloadModels (tone, { e.model }, cacheRoot, nullptr,
        [safe = juce::Component::SafePointer<BlockPanel> (this), cacheFile, slot = packSlot] (vfx::t3k::Result r, juce::Array<juce::File> files)
        {
            if (safe == nullptr) return;
            if (files.contains (cacheFile))
                safe->showNote (safe->editor.loadFileForSlot (cacheFile, slot, false) + "  (Live / Temp - Save to keep it)");
            else
                safe->showNote ("Download failed: " + (r.error.isNotEmpty() ? r.error : juce::String ("no file")));
            safe->updatePack (true);
        });
}

void BlockPanel::refreshStatus()
{
    updatePack();
    if (block == nullptr || juce::Time::getMillisecondCounter() < noteUntil)
        return;
    juce::String txt, details, warning;
    if (block->isFileMissing())
    {
        txt = "File not found - click Load... to find it";
        warning = "This preset uses a file that is not on this computer any more:\n" + block->getRequestedFile().getFullPathName();
    }
    else if (block->loadError.isNotEmpty() && block->getLoadedFile() == juce::File())
    {
        txt = "Could not load " + block->getRequestedFile().getFileName();
        warning = "The file could not be opened:\n" + block->loadError;
    }
    else if (block->acceptsFiles())
    {
        txt = block->getStatusText();
        details = block->getDetailsText();
        warning = block->getWarningText();
    }
    else if (auto* m = vfx::findModel (categoryOf (block.get()), block->modelName))
        txt = m->info;
    if (const auto* sync = block->findParam ("sync"); sync != nullptr && sync->get() > 0.5f)
    {
        const double bpm = editor.proc.currentBpm.load();
        const auto* note = block->findParam ("note");
        const int idx = note != nullptr ? juce::roundToInt (note->get()) : 4;
        const double ms = vfx::noteDivisionBeats (idx) * 60000.0 / bpm;
        txt = "Sync " + vfx::noteDivisionNames()[idx] + " @ " + juce::String (bpm, 1) + " BPM"
            + (editor.proc.tempoFromHost.load() ? " (DAW)" : " (internal)") + " = "
            + (block->typeId == "delay" || categoryOf (block.get()) == "Delay" ? juce::String (juce::roundToInt (ms)) + " ms" : juce::String (1000.0 / ms, 2) + " Hz")
            + (txt.isNotEmpty() ? "  |  " + txt : juce::String());
    }
    if (txt != status.getText())
        status.setText (txt, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, Colours::textDim);
    status.setTooltip (details);
    if (warnBadge.getTooltip() != warning || warnBadge.isVisible() != warning.isNotEmpty())
    {
        warnBadge.setTooltip (warning);
        warnBadge.setVisible (warning.isNotEmpty());
        resized();
    }
}

vfx::BlockParam* BlockPanel::lfoRateParam() const
{
    if (block == nullptr) return nullptr;
    for (auto* id : { "rate", "speed" })
        if (auto* p = block->findParam (id)) return p;
    return nullptr;
}

vfx::BlockParam* BlockPanel::lfoWaveParam() const
{
    if (block == nullptr) return nullptr;
    for (auto* id : { "wave", "shape", "waveform" })
        if (auto* p = block->findParam (id)) return p;
    return nullptr;
}

namespace
{
    // LFO shape from the wave param's choice name: 0 sine, 1 triangle, 2 square, 3 saw, 4 random
    int lfoShapeOf (const vfx::BlockParam* wave)
    {
        if (wave == nullptr || wave->choices.isEmpty()) return 0;
        const auto n = wave->choices[juce::jlimit (0, wave->choices.size() - 1, juce::roundToInt (wave->get()))].toLowerCase();
        if (n.contains ("tri")) return 1;
        if (n.contains ("squ") || n.contains ("pulse")) return 2;
        if (n.contains ("saw") || n.contains ("ramp")) return 3;
        if (n.contains ("rand") || n.contains ("s&h") || n.contains ("sample")) return 4;
        return 0;
    }

    float lfoValue (int shape, float ph) // -1..1
    {
        ph -= std::floor (ph);
        switch (shape)
        {
            case 1: return 1.0f - 4.0f * std::abs (ph - 0.5f);
            case 2: return ph < 0.5f ? 1.0f : -1.0f;
            case 3: return 2.0f * ph - 1.0f;
            case 4: { const int step = (int) (ph * 8.0f); return std::sin ((float) step * 12.9898f) * 0.9f; }
            default: return std::sin (ph * juce::MathConstants<float>::twoPi);
        }
    }

    // LFO rate in Hz for the animation: the value if the param is in Hz, otherwise ~0.1..8 Hz
    float lfoHz (const vfx::BlockParam& rate)
    {
        if (rate.suffix.containsIgnoreCase ("hz")) return juce::jlimit (0.02f, 20.0f, rate.get());
        return 0.1f * std::pow (80.0f, vfx::ui::paramToNorm (rate));
    }

    void levelBar (juce::Graphics& g, juce::Rectangle<float> r, float peak, const juce::String& label)
    {
        const float db = juce::Decibels::gainToDecibels (peak, -60.0f);
        const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (Colours::caption);
        g.setFont (capsFont (10.0f));
        g.drawText (label, r.removeFromLeft (30.0f), juce::Justification::centredLeft);
        auto val = r.removeFromRight (42.0f);
        g.setColour (db > -60.0f ? Colours::text.withAlpha (0.85f) : Colours::textDim);
        g.setFont (uiFont (10.5f, Weight::semiBold));
        g.drawText (db > -60.0f ? juce::String (db, 1) : juce::String ("-inf"), val, juce::Justification::centredRight);
        const auto bar = r.withSizeKeepingCentre (r.getWidth() - 4.0f, 6.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (db > -1.0f ? juce::Colour (0xffd8644f) : db > -9.0f ? Colours::warn : Colours::good);
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (bar.getHeight(), bar.getWidth() * frac)), 3.0f);
    }
}

void BlockPanel::paintLfoCard (juce::Graphics& g, juce::Rectangle<float> r)
{
    depth::card (g, r);
    auto in = r.reduced (10.0f, 8.0f);
    auto head = in.removeFromTop (16.0f);
    depth::caption (g, "LFO", head);
    const auto* rate = lfoRateParam();
    const auto* wave = lfoWaveParam();
    if (rate != nullptr)
    {
        g.setColour (Colours::good);
        g.setFont (uiFont (11.0f, Weight::semiBold));
        g.drawText (rate->name + " " + vfx::ui::formatParam (*rate), head, juce::Justification::centredRight, true);
    }
    const int shape = lfoShapeOf (wave);
    auto foot = in.removeFromBottom (14.0f);
    if (wave != nullptr) // a choice reads as its name (Sine, Square...), a blend as "Wave 30 %"
        depth::caption (g, wave->choices.isEmpty() ? wave->name + "  " + vfx::ui::formatParam (*wave) : vfx::ui::formatParam (*wave),
                        foot, juce::Justification::centredLeft, Colours::textDim);
    else
        depth::caption (g, shape == 0 ? "Sine" : "", foot, juce::Justification::centredLeft, Colours::textDim);

    const auto area = in.reduced (2.0f, 6.0f);
    if (area.getHeight() < 10.0f || area.getWidth() < 20.0f)
        return;
    g.setColour (Colours::outline.withAlpha (0.6f));
    g.fillRect (area.getX(), area.getCentreY(), area.getWidth(), 1.0f);
    // the wave is a cached stroked outline: rebuilt only when the shape or the card size changes
    if (shape != waveShapeCached || area.toNearestInt() != waveCachedFor)
    {
        waveShapeCached = shape;
        waveCachedFor = area.toNearestInt();
        juce::Path line;
        constexpr int N = 96;
        for (int i = 0; i <= N; ++i)
        {
            const float ph = (float) i / (float) N;
            const juce::Point<float> p (area.getX() + ph * area.getWidth(), area.getCentreY() - lfoValue (shape, ph) * area.getHeight() * 0.45f);
            if (i == 0) line.startNewSubPath (p); else line.lineTo (p);
        }
        wavePath.clear();
        juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (wavePath, line);
    }
    g.setColour (Colours::good);
    g.fillPath (wavePath);
    if (rate != nullptr)
    {
        const juce::Point<float> dot (area.getX() + lfoPhase * area.getWidth(), area.getCentreY() - lfoValue (shape, lfoPhase) * area.getHeight() * 0.45f);
        g.setColour (Colours::good.withAlpha (0.25f));
        g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (dot));
        g.setColour (Colours::text);
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (dot));
    }
}

void BlockPanel::paintCompareCard (juce::Graphics& g, juce::Rectangle<float> r)
{
    depth::card (g, r);
    auto in = r.reduced (10.0f, 8.0f);
    depth::caption (g, "Compare", in.removeFromTop (16.0f));
    if (abVisible)
    {
        g.setColour (Colours::accent);
        g.fillEllipse (r.getRight() - 16.0f, r.getY() + 12.0f, 6.0f, 6.0f); // comparing
    }
}

void BlockPanel::paintScope (juce::Graphics& g, juce::Rectangle<float> r)
{
    depth::card (g, r);
    auto in = r.reduced (10.0f, 8.0f);
    auto head = in.removeFromTop (16.0f);
    depth::caption (g, "Output", head); // short: the level reading sits on the same line
    {
        const float db = juce::Decibels::gainToDecibels (outLevel, -60.0f);
        g.setColour (Colours::textDim);
        g.setFont (uiFont (10.5f));
        g.drawText (db > -60.0f ? juce::String (db, 1) + " dB" : juce::String ("-inf dB"), head, juce::Justification::centredRight);
    }
    const auto area = in.reduced (0.0f, 4.0f);
    if (area.getHeight() < 8.0f)
        return;
    g.setColour (Colours::outline.withAlpha (0.6f));
    g.fillRect (area.getX(), area.getCentreY(), area.getWidth(), 1.0f);
    // the output level over the last ~5 s as a mirrored trace (oldest left); the path is reused
    scopePath.clear();
    auto ampAt = [this] (int i)
    {
        const float v = scope[(size_t) ((scopePos + i) % scopeSize)];
        return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (v, -60.0f) + 60.0f) / 60.0f);
    };
    const float dx = area.getWidth() / (float) (scopeSize - 1), half = area.getHeight() * 0.5f, cy = area.getCentreY();
    for (int i = 0; i < scopeSize; ++i)
    {
        const juce::Point<float> p (area.getX() + (float) i * dx, cy - ampAt (i) * half);
        if (i == 0) scopePath.startNewSubPath (p); else scopePath.lineTo (p);
    }
    for (int i = scopeSize - 1; i >= 0; --i)
        scopePath.lineTo (area.getX() + (float) i * dx, cy + ampAt (i) * half);
    scopePath.closeSubPath();
    if (outLevel < 0.001f) // silence: say so instead of a flat line that looks broken
    {
        g.setColour (Colours::textDim);
        g.setFont (uiFont (10.5f));
        g.drawText ("no signal", area.withTrimmedBottom (area.getHeight() * 0.5f + 2.0f), juce::Justification::centredBottom);
    }
    g.setColour (Colours::good.withAlpha (0.35f));
    g.fillPath (scopePath);
    g.setColour (Colours::good);
    g.fillRect (area.getRight() - 2.0f, cy - ampAt (scopeSize - 1) * half, 2.0f, juce::jmax (1.0f, ampAt (scopeSize - 1) * half * 2.0f));
}

void BlockPanel::tick (float inPeak, float outPeak)
{
    inLevel = inPeak;
    outLevel = outPeak;
    scope[(size_t) scopePos] = outPeak;
    scopePos = (scopePos + 1) % scopeSize;
    if (block == nullptr || ! isShowing())
        return;
    if (auto* rate = lfoRateParam(); rate != nullptr && ! lfoCard.isEmpty())
    {
        lfoPhase += lfoHz (*rate) / 20.0f;
        lfoPhase -= std::floor (lfoPhase);
        repaint (lfoCard);
    }
    if (! scopeArea.isEmpty()) repaint (scopeArea);
}

void BlockPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    depth::raised (g, r, 12.0f);

    if (block == nullptr)
    {
        g.setFont (uiFont (18.0f, Weight::semiBold));
        g.setColour (Colours::textDim);
        g.drawText ("Select a block in the chain", getLocalBounds(), juce::Justification::centred);
        return;
    }

    // divider between model list and controls
    g.setColour (Colours::outline.withAlpha (0.7f));
    g.fillRect (selector.getRight() + 12, 14, 1, getHeight() - 28);

    // cards round the stage, the knob panel and the output scope under it
    if (! lfoCard.isEmpty())     paintLfoCard (g, lfoCard.toFloat());
    if (! compareCard.isEmpty()) paintCompareCard (g, compareCard.toFloat());
    if (! knobPanel.isEmpty())
    {
        depth::well (g, knobPanel.toFloat(), 12.0f);
        // a flowering branch grows into the free space right of the knobs (cached image)
        int used = knobPanel.getX();
        for (auto* c : getChildren())
            if (c->isVisible() && knobPanel.contains (c->getBounds().getCentre()))
                used = juce::jmax (used, c->getRight());
        const int right = (scopeArea.isEmpty() ? knobPanel.getRight() : scopeArea.getX() - 8) - 6;
        const juce::Rectangle<int> free (used + 14, knobPanel.getY() + 6, right - used - 14, knobPanel.getHeight() - 12);
        if (free.getWidth() > 70 && free.getHeight() > 40)
        {
            const float dpi = g.getInternalContext().getPhysicalPixelScaleFactor();
            if (free != branchFor || dpi != branchDpi || ! branchImage.isValid())
            {
                branchFor = free;
                branchDpi = dpi;
                branchImage = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt (free.getWidth() * dpi)),
                                           juce::jmax (1, juce::roundToInt (free.getHeight() * dpi)), true);
                juce::Graphics bg (branchImage);
                bg.addTransform (juce::AffineTransform::scale (dpi));
                const auto inks = vfx::ui::ornaments::uiInks().withAlpha (0.85f);
                const float sc = juce::jlimit (0.55f, 0.9f, (float) free.getHeight() / 110.0f);
                vfx::ui::ornaments::branch (bg, { (float) free.getWidth() + 6.0f, (float) free.getHeight() * 0.5f + 10.0f },
                                            juce::MathConstants<float>::pi + 0.05f, juce::jmin ((float) free.getWidth() * 0.85f, 320.0f), sc, inks, 17);
            }
            g.drawImageTransformed (branchImage, juce::AffineTransform::scale (1.0f / dpi).translated ((float) free.getX(), (float) free.getY()));
        }
    }
    if (! scopeArea.isEmpty())   paintScope (g, scopeArea.toFloat());

    int x = selector.getRight() + 26;
    g.setColour (block->colour);
    g.fillRoundedRectangle ((float) x, 18.0f, 5.0f, 34.0f, 2.5f);

    // picture of the model: TONE3000 cover saved next to the file (library or preview cache),
    // otherwise a drawn badge - also offline
    const juce::Rectangle<float> pic ((float) x + 14.0f, 10.0f, 48.0f, 48.0f);
    const auto picFile = block->getLoadedFile().getParentDirectory().getChildFile ("preview.jpg");
    if (picFile != pictureFile)
    {
        pictureFile = picFile;
        picture = block->getLoadedFile() != juce::File() && picFile.existsAsFile() ? juce::ImageFileFormat::loadFrom (picFile) : juce::Image();
    }
    if (picture.isValid())
    {
        juce::Path clip;
        clip.addRoundedRectangle (pic, 9.0f);
        g.saveState();
        g.reduceClipRegion (clip);
        g.setOpacity (1.0f);
        g.drawImage (picture, pic, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
        g.restoreState();
    }
    else
    {
        g.setColour (block->colour.withAlpha (0.85f));
        g.fillRoundedRectangle (pic, 9.0f);
        g.setColour (juce::Colours::white.withAlpha (0.92f));
        g.setFont (uiFont (10.5f, Weight::extraBold));
        const auto badge = VibeFXEditor::sourceBadge (*block);
        g.drawFittedText (vfx::getCategoryShort (categoryOf (block.get())) + juce::newLine + badge, pic.toNearestInt(), juce::Justification::centred, 2);
    }
    g.setColour (Colours::outline);
    g.drawRoundedRectangle (pic, 9.0f, 1.0f);
    x += 56;

    const auto catLabel = vfx::getCategoryLabel (categoryOf (block.get()));
    depth::caption (g, catLabel == block->name ? catLabel : catLabel + "  |  " + block->name,
                    juce::Rectangle<float> ((float) x + 14.0f, 12.0f, 400.0f, 16.0f));
    g.setFont (uiFont (22.0f, Weight::extraBold));
    g.setColour (Colours::text.withAlpha (block->bypassed.load() ? 0.5f : 1.0f));
    const int titleRight = (loadButton.isVisible() ? loadButton.getX() : bypassButton.getX()) - 8;
    g.drawText (editor.displayNameFor (*block), x + 14, 27, titleRight - x - 14, 30, juce::Justification::centredLeft, true);
}

void BlockPanel::resized()
{
    lfoCard = compareCard = knobPanel = scopeArea = {};
    auto r = getLocalBounds().reduced (14);
    selector.setBounds (r.removeFromLeft (226));
    r.removeFromLeft (26);

    auto top = r.removeFromTop (44);
    resetButton.setBounds (top.removeFromRight (80).withSizeKeepingCentre (80, 28));
    top.removeFromRight (8);
    bypassButton.setBounds (top.removeFromRight (84).withSizeKeepingCentre (84, 28));
    if (loadButton.isVisible())
    {
        top.removeFromRight (8);
        clearButton.setBounds (top.removeFromRight (60).withSizeKeepingCentre (60, 28));
        top.removeFromRight (8);
        loadButton.setBounds (top.removeFromRight (76).withSizeKeepingCentre (76, 28));
    }
    r.removeFromTop (4);
    if (packBox.isVisible())
    {
        auto row = r.removeFromTop (26).withTrimmedLeft (70);
        row.setWidth (juce::jmin (row.getWidth(), 560));
        packCaption.setBounds (row.removeFromLeft (150));
        packPrev.setBounds (row.removeFromLeft (28));
        row.removeFromLeft (4);
        packNext.setBounds (row.removeFromRight (28));
        row.removeFromRight (4);
        packBox.setBounds (row);
        r.removeFromTop (4);
    }
    {
        auto line = r.removeFromTop (18).withTrimmedLeft (70); // the model's description, small and dim
        if (warnBadge.isVisible())
        {
            warnBadge.setBounds (line.removeFromLeft (18));
            line.removeFromLeft (6);
        }
        status.setBounds (line);
    }
    r.removeFromTop (10);

    if (usingFace)
    {
        // knob panel along the bottom: every param of the block as a small knob (green value
        // ring), the output scope at its right; a second row only if the knobs can't fit
        constexpr int cellH = 78, toggleW = 84, minCellW = 54, maxCellW = 74;
        const int scopeW = juce::jlimit (120, 200, r.getWidth() / 4);
        const int width = r.getWidth() - scopeW - 24;
        const int nToggles = toggles.size();
        const int cellW = sliders.isEmpty() ? maxCellW
                        : juce::jlimit (minCellW, maxCellW, (width - nToggles * toggleW) / sliders.size());
        auto layoutRows = [&] (bool place, juce::Rectangle<int> area)
        {
            int x = 0, row = 0;
            auto next = [&] (int w)
            {
                if (x + w > width && x > 0) { x = 0; ++row; }
                juce::Rectangle<int> cell (area.getX() + x, area.getY() + row * cellH, w, cellH);
                x += w;
                return cell;
            };
            for (int i = 0; i < sliders.size(); ++i)
            {
                auto cell = next (cellW);
                if (! place) continue;
                labels[i]->setFont (capsFont (cellW < 64 ? 10.0f : 10.5f));
                labels[i]->setColour (juce::Label::textColourId, Colours::caption);
                labels[i]->setMinimumHorizontalScale (0.7f);
                labels[i]->setBounds (cell.removeFromTop (14));
                sliders[i]->setTextBoxStyle (juce::Slider::TextBoxBelow, false, cellW - 2, 17);
                sliders[i]->setBounds (cell.reduced (2, 0));
            }
            juce::Array<juce::ToggleButton*> order; // Sync first: it sits next to the Note knob
            for (auto* t : toggles) if (t->getProperties()["paramId"].toString() == "sync") order.add (t);
            for (auto* t : toggles) if (! order.contains (t)) order.add (t);
            for (auto* t : order)
            {
                auto cell = next (toggleW);
                if (place) t->setBounds (cell.withSizeKeepingCentre (toggleW, 24));
            }
            return (sliders.isEmpty() && toggles.isEmpty()) ? 0 : row + 1;
        };
        const int rows = layoutRows (false, {});
        const int qbH = quickButtons.isEmpty() ? 0 : 34;
        const int bottomH = juce::jmax (92, juce::jmin (rows * cellH, r.getHeight() / 3) + qbH + (rows > 0 ? 22 : 0));
        auto bottom = r.removeFromBottom (bottomH);
        knobPanel = bottom;
        scopeArea = bottom.removeFromRight (scopeW).reduced (8, 8);
        r.removeFromBottom (10);

        // cards to the right of the stage: LFO (blocks with a rate), levels, Compare (A/B)
        auto side = r.removeFromRight (juce::jlimit (128, 176, r.getWidth() * 3 / 10));
        r.removeFromRight (10);
        // levels live in the header meters and the output scope: no separate levels card here
        compareCard = side.removeFromTop (juce::jmin (side.getHeight(), 92));
        side.removeFromTop (8);
        if (lfoRateParam() != nullptr && side.getHeight() > 80)
            lfoCard = side;
        {
            auto c = compareCard.reduced (10, 8);
            c.removeFromTop (20);
            auto row = c.removeFromTop (26);
            const int n = abDone.isVisible() ? 4 : 3;
            const int bw = (row.getWidth() - (n - 1) * 4) / n;
            for (auto* bt : { &abA, &abB, &abMatch, &abDone })
            {
                if (bt == &abDone && ! abDone.isVisible()) continue;
                bt->setBounds (row.removeFromLeft (bw));
                row.removeFromLeft (4);
            }
            c.removeFromTop (6);
            abLevel.setBounds (c.removeFromTop (16));
        }
        face.setBounds (r);

        if (! quickButtons.isEmpty())
        {
            auto qa = bottom.removeFromBottom (30).reduced (6, 0);
            const int w = juce::jmin (46, qa.getWidth() / quickButtons.size());
            for (auto* qb : quickButtons)
                qb->setBounds (qa.removeFromLeft (w).reduced (2, 0));
        }
        bottom.removeFromTop (14); // labels sit inside the panel, clear of its top edge
        bottom.removeFromLeft (8);
        layoutRows (true, bottom);
        return;
    }

    constexpr int knobW = 92, knobH = 112;
    const int perRow = juce::jmax (1, r.getWidth() / knobW);
    for (int i = 0; i < sliders.size(); ++i)
    {
        const int row = i / perRow, col = i % perRow;
        juce::Rectangle<int> cell (r.getX() + col * knobW, r.getY() + row * knobH, knobW, knobH);
        labels[i]->setBounds (cell.removeFromTop (18));
        sliders[i]->setBounds (cell.reduced (4, 0));
    }
    const int rows = (sliders.size() + perRow - 1) / perRow;
    auto toggleArea = r.withTrimmedTop (rows * knobH + 6);
    for (auto* t : toggles)
        t->setBounds (toggleArea.removeFromLeft (120).withHeight (26));
    if (! quickButtons.isEmpty())
    {
        auto qa = r.withTrimmedTop (rows * knobH + 8).withHeight (28);
        const int w = juce::jmin (46, qa.getWidth() / quickButtons.size());
        for (auto* qb : quickButtons)
            qb->setBounds (qa.removeFromLeft (w).reduced (2, 0));
    }
}

// ===========================================================================
// LibraryPanel ("Local" tab)
// ===========================================================================
LibraryPanel::LibraryPanel (VibeFXEditor& owner) : editor (owner)
{
    folderButton.setTooltip ("Choose your library folder (TONE3000 downloads go into its TONE3000 subfolder)");
    folderButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Library folder", editor.proc.getLibraryFolder());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto dir = fc.getResult();
                                  if (dir.isDirectory())
                                  {
                                      editor.proc.appProperties.getUserSettings()->setValue ("libraryFolder", dir.getFullPathName());
                                      editor.proc.appProperties.saveIfNeeded();
                                      editor.rescanLibrary();
                                  }
                              });
    };
    rescanButton.onClick = [this] { editor.rescanLibrary(); };
    openButton.setTooltip ("Show the library folder in Explorer");
    openButton.onClick = [this] { editor.proc.getLibraryFolder().startAsProcess(); };

    typeFilter.addItem ("All slots", 1);
    for (int i = 0; i < vfx::getCategories().size(); ++i)
        typeFilter.addItem (vfx::getCategoryLabel (vfx::getCategories()[i]), i + 2);
    typeFilter.setSelectedId (1, juce::dontSendNotification);
    typeFilter.onChange = [this] { refresh(); };

    packFilter.setTooltip ("Show the files of one pack (a TONE3000 tone or a folder) - e.g. one IR out of a pack of mic positions");
    packFilter.addItem ("All packs", 1);
    packFilter.setSelectedId (1, juce::dontSendNotification);
    packFilter.onChange = [this] { refresh(); };

    sortBox.addItemList ({ "Sort: name", "Group: pack", "Group: creator", "Newest first" }, 1);
    sortBox.setSelectedId (juce::jlimit (1, 4, editor.proc.appProperties.getUserSettings()->getIntValue ("librarySort", 1)),
                           juce::dontSendNotification);
    sortBox.onChange = [this]
    {
        editor.proc.appProperties.getUserSettings()->setValue ("librarySort", sortBox.getSelectedId());
        refresh();
    };

    search.setTextToShowWhenEmpty ("Search your library...", Colours::textDim);
    search.onTextChange = [this] { refresh(); };
    search.onDownKey = [this]
    {
        const int r = firstItemRow();
        if (r >= 0) { list.selectRow (r); list.grabKeyboardFocus(); }
    };
    search.onReturnKey = [this]
    {
        const int sel = list.getSelectedRow();
        loadRow (itemAt (sel) != nullptr ? sel : firstItemRow());
    };

    folderLabel.setColour (juce::Label::textColourId, Colours::textDim);
    folderLabel.setFont (uiFont (11.0f));
    list.setRowHeight (26);
    list.addKeyListener (this);

    for (auto* c : std::initializer_list<juce::Component*> { &folderButton, &rescanButton, &openButton, &typeFilter, &packFilter, &sortBox,
                                                             &search, &list, &folderLabel })
        addAndMakeVisible (c);
}

void LibraryPanel::setSlot (const juce::String& category)
{
    const int id = category.isEmpty() ? 1 : vfx::getCategories().indexOf (category) + 2;
    if (id >= 1 && typeFilter.getSelectedId() != id)
    {
        // separate search text per slot
        const int oldId = typeFilter.getSelectedId();
        searchBySlot[oldId] = search.getText();
        typeFilter.setSelectedId (id, juce::dontSendNotification);
        search.setText (searchBySlot[id], false);
        search.setTextToShowWhenEmpty ("Search " + (id == 1 ? juce::String ("your library") : "your " + vfx::getCategoryLabel (category) + " models") + "...",
                                       Colours::textDim);
        packFilter.setSelectedId (1, juce::dontSendNotification);
    }
    refresh();
}

juce::String LibraryPanel::packOf (const LibraryItem& it)
{
    return it.tone.isNotEmpty() ? it.tone : it.file.getParentDirectory().getFileName();
}

void LibraryPanel::refresh()
{
    const int id = typeFilter.getSelectedId();
    const auto slot = id >= 2 ? vfx::getCategories()[id - 2] : juce::String();
    auto all = editor.libraryIndex.filter (slot, search.getText());

    // packs present in what the other filters left; keep the chosen pack if it is still there
    const auto chosenPack = packFilter.getSelectedId() > 1 ? packFilter.getText() : juce::String();
    std::map<juce::String, int> packs;
    for (auto& it : all)
        ++packs[packOf (it)];
    packFilter.clear (juce::dontSendNotification);
    packFilter.addItem ("All packs (" + juce::String ((int) packs.size()) + ")", 1);
    int pid = 2, chosenId = 1;
    for (auto& [name, n] : packs)
    {
        packFilter.addItem (name, pid);
        if (name == chosenPack) chosenId = pid;
        ++pid;
    }
    packFilter.setSelectedId (chosenId, juce::dontSendNotification);
    packFilter.setTooltip (chosenId > 1 ? packFilter.getText() : juce::String ("Show the files of one pack (a TONE3000 tone or a folder)"));

    filtered.clearQuick();
    for (auto& it : all)
        if (chosenId == 1 || packOf (it) == chosenPack)
            filtered.add (it);

    // order + group headings
    const int sort = sortBox.getSelectedId();
    auto groupOf = [sort] (const LibraryItem& it) -> juce::String
    {
        if (sort == 2) return packOf (it);
        if (sort == 3) return it.creator.isNotEmpty() ? it.creator : juce::String ("Your own files");
        return {};
    };
    if (sort == 4)
        std::stable_sort (filtered.begin(), filtered.end(), [] (const LibraryItem& a, const LibraryItem& b)
                          { return a.file.getLastModificationTime() > b.file.getLastModificationTime(); });
    else if (sort == 2 || sort == 3)
        std::stable_sort (filtered.begin(), filtered.end(), [&groupOf] (const LibraryItem& a, const LibraryItem& b)
        {
            const int c = groupOf (a).compareNatural (groupOf (b));
            return c != 0 ? c < 0 : a.name.compareNatural (b.name) < 0;
        });

    rows.clear();
    juce::String lastGroup;
    for (int i = 0; i < filtered.size(); ++i)
    {
        const auto grp = groupOf (filtered.getReference (i));
        if (grp.isNotEmpty() && (i == 0 || grp != lastGroup))
            rows.push_back ({ -1, grp });
        lastGroup = grp;
        rows.push_back ({ i, {} });
    }

    const auto dir = editor.libraryIndex.getFolder();
    folderLabel.setText (dir.getFullPathName() + "  (" + juce::String (filtered.size()) + " of "
                             + juce::String (editor.libraryIndex.getItems().size()) + ")",
                         juce::dontSendNotification);
    folderLabel.setTooltip (dir.getFullPathName());
    list.updateContent();
    list.repaint();
    repaint();
}

const LibraryItem* LibraryPanel::itemAt (int row) const
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()))
        return nullptr;
    const int i = rows[(size_t) row].item;
    return juce::isPositiveAndBelow (i, filtered.size()) ? &filtered.getReference (i) : nullptr;
}

int LibraryPanel::firstItemRow() const
{
    for (size_t r = 0; r < rows.size(); ++r)
        if (rows[r].item >= 0)
            return (int) r;
    return -1;
}

void LibraryPanel::reveal (const juce::File& f)
{
    auto* it = editor.libraryIndex.find (f);
    if (it == nullptr)
        return;
    // drop the filters that would hide it
    search.setText ({}, false);
    packFilter.setSelectedId (1, juce::dontSendNotification);
    refresh();
    for (size_t r = 0; r < rows.size(); ++r)
        if (const auto* item = itemAt ((int) r); item != nullptr && item->file == f)
        {
            list.selectRow ((int) r);
            list.scrollToEnsureRowIsOnscreen ((int) r);
            list.grabKeyboardFocus();
            return;
        }
}

void LibraryPanel::focusSearch()
{
    search.grabKeyboardFocus();
    search.selectAll();
}

bool LibraryPanel::keyPressed (const juce::KeyPress& key, juce::Component*)
{
    if (key == juce::KeyPress::escapeKey) // back to the search box
    {
        focusSearch();
        return true;
    }
    if (key == juce::KeyPress::upKey && list.getSelectedRow() <= firstItemRow())
    {
        focusSearch();
        return true;
    }
    return false;
}

void LibraryPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool isSelected)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()))
        return;
    if (rows[(size_t) row].item < 0)
    {
        drawHeaderRow (g, rows[(size_t) row].header, w, h);
        return;
    }
    const auto* itp = itemAt (row);
    if (itp == nullptr)
        return;
    const auto& it = *itp;
    const auto* sel = editor.getSelected().get();
    const bool loaded = sel != nullptr && sel->getLoadedFile() == it.file;

    if (isSelected || loaded)
        g.fillAll (Colours::accent.withAlpha (loaded ? 0.3f : 0.18f));
    g.setColour (Colours::outline.withAlpha (0.4f));
    g.fillRect (0, h - 1, w, 1);

    if (it.favorite) // shown only: favorites are set in the model list (left)
        drawStarShape (g, { 5.0f, (float) h * 0.5f - 6.0f, 12.0f, 12.0f }, true, juce::Colour (Colours::darkTheme() ? 0xfff2c14e : 0xffc0820e));

    const auto badge = it.file.hasFileExtension ("nam") ? juce::String ("NAM") : juce::String ("IR");
    drawBadge (g, badge, { 22.0f, (float) h * 0.5f - 7.0f, 30.0f, 14.0f });

    juce::String detail = sortBox.getSelectedId() == 3 ? packOf (it) : it.creator;
    if (it.category.isNotEmpty() && typeFilter.getSelectedId() == 1)
        detail = vfx::getCategoryShort (it.category) + (detail.isNotEmpty() ? "  " + detail : juce::String());
    const int detailW = detail.isNotEmpty() ? juce::jmin (130, w / 3) : 0;
    g.setColour (Colours::text);
    g.setFont (uiFont (13.0f, loaded ? Weight::semiBold : Weight::regular));
    g.drawText (it.name, 58, 0, w - 64 - detailW, h, juce::Justification::centredLeft, true);
    if (detailW > 0)
    {
        g.setColour (Colours::textDim);
        g.setFont (uiFont (11.0f));
        g.drawText (detail, w - detailW - 6, 0, detailW, h, juce::Justification::centredRight, true);
    }
}

juce::String LibraryPanel::getTooltipForRow (int row)
{
    const auto* it = itemAt (row);
    if (it == nullptr)
        return {};
    juce::String tip = it->name;
    if (it->tone.isNotEmpty() && it->tone != it->name) tip << "\nPack: " << it->tone;
    if (it->creator.isNotEmpty())                      tip << "\nBy " << it->creator;
    if (it->tags.size() > 0)                           tip << "\nTags: " << it->tags.joinIntoString (", ");
    tip << "\n" << it->file.getFullPathName()
        << "\n\nDouble-click / Enter: load  -  Drag onto a block in the chain  -  Favorites: star it in the model list (left)";
    return tip;
}

juce::var LibraryPanel::getDragSourceDescription (const juce::SparseSet<int>& rowsToDescribe)
{
    if (rowsToDescribe.isEmpty())
        return {};
    if (const auto* it = itemAt (rowsToDescribe[0]))
        return "file:" + it->file.getFullPathName();
    return {};
}

void LibraryPanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    const auto* it = itemAt (row);
    if (it == nullptr)
        return;
    if (e.mods.isPopupMenu())
        showItemMenu (row);
}

void LibraryPanel::showItemMenu (int row)
{
    if (const auto* it = itemAt (row))
        showMenuFor (*it);
}

void LibraryPanel::showMenuFor (const LibraryItem& item)
{
    juce::PopupMenu cats;
    cats.addItem (100, "Unknown (any slot)", true, item.category.isEmpty());
    for (int i = 0; i < vfx::getCategories().size(); ++i)
    {
        const auto& c = vfx::getCategories()[i];
        cats.addItem (101 + i, vfx::getCategoryLabel (c), vfx::categoryAcceptsFile (c, item.file), item.category == c);
    }

    juce::PopupMenu menu;
    menu.addSectionHeader (item.name);
    menu.addItem (1, "Load into the selected slot");
    menu.addItem (3, "Rename...");
    menu.addSubMenu ("Slot", cats);
    menu.addSeparator();
    menu.addItem (4, "Show in Explorer");
    if (item.description.isNotEmpty() || item.tags.size() > 0)
        menu.addItem (6, "Details...");
    menu.addSeparator();
    menu.addItem (5, "Move to Recycle Bin...");

    menu.showMenuAsync (juce::PopupMenu::Options(), [this, item] (int r)
    {
        auto& idx = editor.libraryIndex;
        if (r == 1)
            editor.loadFileForSelected (item.file);
        else if (r == 3)
        {
            auto* w = new juce::AlertWindow ("Rename", "Name shown in Susurrus (the file stays as it is):", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", item.name);
            w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, f = item.file] (int res)
            {
                if (res == 1)
                {
                    editor.libraryIndex.rename (f, w->getTextEditorContents ("name"));
                    editor.libraryChanged();
                }
            }), true);
        }
        else if (r == 4)
            item.file.revealToUser();
        else if (r == 5)
            editor.confirmDeleteFromLibrary (item.file);
        else if (r == 6)
        {
            juce::String txt;
            if (item.creator.isNotEmpty()) txt << "By " << item.creator << "\n";
            if (item.tags.size() > 0)      txt << "Tags: " << item.tags.joinIntoString (", ") << "\n";
            txt << "\n" << item.description;
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, item.name, txt.trim());
        }
        else if (r == 100)
        {
            idx.setCategory (item.file, {});
            editor.libraryChanged();
        }
        else if (r > 100)
        {
            idx.setCategory (item.file, vfx::getCategories()[r - 101]);
            editor.libraryChanged();
        }
    });
}

void LibraryPanel::loadRow (int row)
{
    if (const auto* it = itemAt (row))
        editor.loadFileForSelected (it->file);
}

void LibraryPanel::paint (juce::Graphics& g)
{
    depth::raised (g, getLocalBounds().toFloat(), 10.0f);
    if (filtered.isEmpty())
    {
        g.setColour (Colours::textDim);
        g.setFont (uiFont (12.5f));
        juce::String msg;
        if (editor.libraryIndex.getItems().isEmpty())
            msg = editor.libraryIndex.getFolder().isDirectory()
                      ? "Your library is empty.\nSave captures and IRs in the TONE3000 tab - they are kept here."
                      : "Library folder not found:\n" + editor.libraryIndex.getFolder().getFullPathName() + "\nChoose one with Folder...";
        else if (search.getText().isNotEmpty())
            msg = "Nothing matches \"" + search.getText() + "\".\nEsc clears the search.";
        else
            msg = "Nothing saved for this slot yet.\nTry the TONE3000 tab.";
        g.drawFittedText (msg, list.getBounds().reduced (12).withHeight (60), juce::Justification::centred, 4);
    }
}

void LibraryPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto row = r.removeFromTop (26);
    folderButton.setBounds (row.removeFromLeft (78));
    row.removeFromLeft (6);
    rescanButton.setBounds (row.removeFromLeft (64));
    row.removeFromLeft (6);
    openButton.setBounds (row.removeFromLeft (92));
    r.removeFromTop (4);
    folderLabel.setBounds (r.removeFromTop (18));
    r.removeFromTop (4);
    auto filters = r.removeFromTop (26);
    typeFilter.setBounds (filters.removeFromRight (juce::jmin (150, filters.getWidth() / 2)));
    filters.removeFromRight (6);
    search.setBounds (filters);
    r.removeFromTop (6);
    auto filters2 = r.removeFromTop (26);
    sortBox.setBounds (filters2.removeFromRight (juce::jmin (140, filters2.getWidth() / 2)));
    filters2.removeFromRight (6);
    packFilter.setBounds (filters2);
    r.removeFromTop (6);
    list.setBounds (r);
}

// ===========================================================================
// BrowserPanel
// ===========================================================================
BrowserPanel::BrowserPanel (VibeFXEditor& owner)
    : library (owner),
      tone3000 (*owner.proc.tone3000, [&owner] { return owner.proc.getLibraryFolder(); }),
      editor (owner)
{
    auto* settings = owner.proc.appProperties.getUserSettings();
    lastChosenTab = settings->getValue ("browserTab", "TONE3000");
    if (lastChosenTab == "Saved" || lastChosenTab == "Favorites") lastChosenTab = "Local"; // older names (favorites moved to the model list)
    followButton.setToggleState (settings->getBoolValue ("browserFollow", true), juce::dontSendNotification);
    followButton.onClick = [this]
    {
        editor.proc.appProperties.getUserSettings()->setValue ("browserFollow", followButton.getToggleState());
        editor.proc.appProperties.saveIfNeeded();
        auto* b = lastBlock;
        lastBlock = nullptr;
        setBlock (b);
    };

    tone3000.onLoadFile = [this] (const juce::File& f, const juce::String& slot) { return editor.loadFileForSlot (f, slot, true); };
    tone3000.onLibraryChanged = [this] { editor.rescanLibrary(); };
    tone3000.onModelSaved = [this] (const juce::File& cacheCopy, const juce::File& libCopy) { editor.onModelSaved (cacheCopy, libCopy); };

    tabs.setTabBarDepth (30);
    tabs.setOutline (0);
    auto& bar = tabs.getTabbedButtonBar();
    bar.setColour (juce::TabbedButtonBar::tabTextColourId, Colours::textDim);
    bar.setColour (juce::TabbedButtonBar::frontTextColourId, Colours::text);
    bar.setColour (juce::TabbedButtonBar::frontOutlineColourId, Colours::accent);
    bar.addChangeListener (this);

    addAndMakeVisible (tabs);
    addAndMakeVisible (followButton);
    setBlock (nullptr);
}

BrowserPanel::~BrowserPanel()
{
    tabs.getTabbedButtonBar().removeChangeListener (this);
}

void BrowserPanel::setBlock (const vfx::Block* b)
{
    lastBlock = b;
    const auto* info = b != nullptr ? vfx::findBlockType (b->typeId) : nullptr;
    const auto cat = info != nullptr ? info->category : juce::String();
    const bool strict = followButton.getToggleState();

    // Local = what you keep on disk, TONE3000 = the cloud catalog. Favorites are starred in the
    // model list on the left (they float to its top), not here.
    const juce::StringArray names { "Local", "TONE3000" };
    if (b == nullptr)
    {
        headerTitle = "Everything";
        headerSub = "Select a block to browse models for its slot";
        headerColour = Colours::textDim;
        targetText = "Loads into the slot each model belongs to";
    }
    else
    {
        headerTitle = "Slot: " + vfx::getCategoryLabel (cat);
        headerColour = b->colour;
        headerSub = strict ? "Showing only what fits this slot" : "Filter unlocked: showing every slot";
        targetText = strict ? "Loads into: " + b->name + " (selected block only)"
                            : "Loads into: the matching slot - may switch block or add one";
    }
    followButton.setTooltip (strict ? "Locked: the browser shows only models for the selected block, and nothing loads into another slot.\nUntick to browse every slot."
                                    : "Unlocked: every slot is shown; a model goes into the block of its own slot (one is added if needed).");
    const bool nowWanted = b == nullptr || ! juce::StringArray { "Modulation", "Delay", "Reverb", "Pitch" }.contains (cat);

    const auto slot = strict ? cat : juce::String();
    library.setSlot (slot);
    tone3000.setSlot (slot);
    rebuildTabs (names);
    repaint();
    if (nowWanted != wanted)
    {
        wanted = nowWanted;
        if (auto* parent = getParentComponent())
            parent->resized();
    }
}

void BrowserPanel::rebuildTabs (const juce::StringArray& names)
{
    if (names != currentTabs)
    {
        const juce::ScopedValueSetter<bool> svs (rebuilding, true);
        tabs.clearTabs();
        for (auto& n : names)
        {
            juce::Component* c = n == "Local" ? static_cast<juce::Component*> (&library)
                                              : static_cast<juce::Component*> (&tone3000);
            tabs.addTab (n, Colours::bg, c, false);
        }
        currentTabs = names;
        tabs.setCurrentTabIndex (juce::jmax (0, names.indexOf (lastChosenTab)), false);
    }
}

void BrowserPanel::showTab (const juce::String& name)
{
    const int idx = currentTabs.indexOf (name);
    if (idx >= 0)
        tabs.setCurrentTabIndex (idx);
}

void BrowserPanel::revealInLibrary (const juce::File& f)
{
    showTab ("Local");
    library.reveal (f);
}

void BrowserPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (rebuilding)
        return;
    const auto name = tabs.getCurrentTabName();
    if (name.isNotEmpty())
    {
        lastChosenTab = name;
        editor.proc.appProperties.getUserSettings()->setValue ("browserTab", name);
        editor.proc.appProperties.saveIfNeeded();
    }
}

void BrowserPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().removeFromTop (70).toFloat();
    depth::raised (g, r, 10.0f);
    vfx::ui::ornaments::cornerFlourish (g, r.reduced (5.0f), 2, 34.0f, vfx::ui::ornaments::uiInks().withAlpha (0.55f), 6);
    g.setColour (headerColour);
    g.fillRoundedRectangle (12.0f, 10.0f, 5.0f, 32.0f, 2.5f);

    g.setColour (Colours::textDim);
    g.setFont (uiFont (10.5f, Weight::semiBold));
    g.drawText ("BROWSER", 26, 8, 120, 14, juce::Justification::centredLeft);
    g.setColour (Colours::text);
    g.setFont (uiFont (16.0f, Weight::semiBold));
    g.drawText (headerTitle, 26, 20, followButton.getX() - 30, 18, juce::Justification::centredLeft, true);
    g.setColour (Colours::textDim);
    g.setFont (uiFont (11.0f));
    g.drawText (headerSub, 26, 37, getWidth() - 36, 13, juce::Justification::centredLeft, true);

    // where a model picked here will go: arrow chip in the slot's colour (dim when unlocked)
    const bool strict = followButton.getToggleState() && lastBlock != nullptr;
    const juce::Rectangle<float> chip (12.0f, 52.0f, r.getWidth() - 24.0f, 14.0f);
    g.setColour ((strict ? headerColour : Colours::textDim).withAlpha (0.18f));
    g.fillRoundedRectangle (chip, 4.0f);
    g.setColour (strict ? headerColour.brighter (0.3f) : Colours::textDim);
    juce::Path arrow;
    arrow.addTriangle (chip.getX() + 7.0f, chip.getCentreY() - 3.5f, chip.getX() + 7.0f, chip.getCentreY() + 3.5f,
                       chip.getX() + 12.5f, chip.getCentreY());
    g.fillPath (arrow);
    g.setFont (uiFont (10.5f, Weight::semiBold));
    g.drawText (targetText, chip.withTrimmedLeft (17.0f), juce::Justification::centredLeft, true);
}

void BrowserPanel::resized()
{
    auto r = getLocalBounds();
    auto header = r.removeFromTop (70);
    followButton.setBounds (header.removeFromRight (124).withTrimmedTop (8).withHeight (24));
    r.removeFromTop (8);
    tabs.setBounds (r);
}

// ===========================================================================
// Editor
// ===========================================================================
VibeFXEditor::VibeFXEditor (VibeFXProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf.get());
    buildLogo();

    auto setupKnob = [this] (juce::Slider& s, juce::Label& l)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 18);
        s.setTextValueSuffix (" dB");
        s.setColour (juce::Slider::textBoxTextColourId, Colours::text);
        s.setColour (juce::Slider::textBoxBackgroundColourId, Colours::field);
        s.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent);
        l.setFont (uiFont (12.5f, Weight::semiBold));
        l.setColour (juce::Label::textColourId, Colours::caption);
        addAndMakeVisible (s);
        addAndMakeVisible (l);
    };
    setupKnob (inputKnob, inputLabel);
    setupKnob (outputKnob, outputLabel);
    inAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "input", inputKnob);
    outAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "output", outputKnob);

    // Tempo: the DAW's when it sends one, otherwise the plugin's own "bpm" parameter (standalone)
    bpmSlider.setSliderStyle (juce::Slider::LinearBar);
    bpmSlider.setTextValueSuffix (" BPM");
    bpmSlider.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    bpmSlider.setColour (juce::Slider::trackColourId, Colours::accent.withAlpha (0.28f));
    bpmSlider.setTooltip ("Tempo for synced Delay / Tremolo / Phaser when the host sends none. Drag or double-click to type.");
    bpmAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "bpm", bpmSlider);
    bpmSlider.setNumDecimalPlacesToDisplay (1);
    bpmLabel.setFont (uiFont (12.5f, Weight::semiBold));
    bpmLabel.setColour (juce::Label::textColourId, Colours::textDim);
    hostBpmLabel.setJustificationType (juce::Justification::centred);
    hostBpmLabel.setFont (uiFont (14.0f, Weight::semiBold));
    hostBpmLabel.setColour (juce::Label::textColourId, Colours::text);
    hostBpmLabel.setColour (juce::Label::backgroundColourId, Colours::field);
    hostBpmLabel.setTooltip ("Tempo from your DAW");
    tunerButton.setTooltip ("Tuner (opens over the inspector; can mute the output)");
    tunerButton.setClickingTogglesState (true);
    tunerButton.setColour (juce::TextButton::buttonOnColourId, Colours::accent);
    tunerButton.onClick = [this] { tuner.setOpen (tunerButton.getToggleState()); };
    tuner.onClose = [this] { tunerButton.setToggleState (false, juce::dontSendNotification); };
    // Live tuner: a small strip at the bottom of the window, switched on from the tuner
    liveTuner.onClick = [this] { showTuner (true); };
    tuner.onLiveChanged = [this] (bool on)
    {
        liveTuner.setVisible (on);
        liveTuner.setRunning (on);
        resized();
    };
    addChildComponent (liveTuner);
    liveTuner.setVisible (tuner.isLive());
    liveTuner.setRunning (tuner.isLive());
    proc.tunerActive = tuner.isLive();
    addAndMakeVisible (tunerButton);
    addAndMakeVisible (bpmSlider);
    addAndMakeVisible (bpmLabel);
    addChildComponent (hostBpmLabel);

    // Transpose: the whole rig, -12..+12 semitones (play in Eb / D / ... without retuning)
    transposeSlider.setSliderStyle (juce::Slider::LinearBar);
    transposeSlider.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    transposeSlider.setColour (juce::Slider::trackColourId, Colours::accent.withAlpha (0.28f));
    transposeSlider.setTooltip ("Transpose the whole rig in semitones (-1 = Eb standard, -2 = D ...). Drag, or double-click for 0.");
    transposeAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "transpose", transposeSlider);
    transposeSlider.textFromValueFunction = [] (double v)
    {
        const int st = juce::roundToInt (v);
        return (st > 0 ? "+" : "") + juce::String (st) + " st";
    };
    transposeSlider.valueFromTextFunction = [] (const juce::String& t) { return (double) t.retainCharacters ("-0123456789").getIntValue(); };
    transposeSlider.updateText();
    transposeSlider.setDoubleClickReturnValue (true, 0.0);
    transposeSlider.setMouseDragSensitivity (24 * 12);
    transposeLabel.setFont (capsFont (10.5f));
    transposeLabel.setColour (juce::Label::textColourId, Colours::caption);
    addAndMakeVisible (transposeSlider);
    addAndMakeVisible (transposeLabel);

    // Gate: one for the whole rig, switch + threshold
    gateSwitch.setTooltip ("Noise gate for the whole rig (at the input)");
    gateOnAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "gateOn", gateSwitch);
    gateSlider.setSliderStyle (juce::Slider::LinearBar);
    gateSlider.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    gateSlider.setColour (juce::Slider::trackColourId, Colours::accent.withAlpha (0.28f));
    gateSlider.setTooltip ("Gate threshold: quieter than this is muted. Drag, or double-click for -60 dB.");
    gateThrAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "gateThreshold", gateSlider);
    gateSlider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " dB"; };
    gateSlider.valueFromTextFunction = [] (const juce::String& t) { return (double) t.retainCharacters ("-0123456789.").getDoubleValue(); };
    gateSlider.updateText();
    gateSlider.setDoubleClickReturnValue (true, -60.0);
    gateSwitch.onStateChange = [this] { gateSlider.setAlpha (gateSwitch.getToggleState() ? 1.0f : 0.45f); };
    gateSlider.setAlpha (gateSwitch.getToggleState() ? 1.0f : 0.45f);
    gateLabel.setFont (capsFont (10.5f));
    gateLabel.setColour (juce::Label::textColourId, Colours::caption);
    addAndMakeVisible (gateSwitch);
    addAndMakeVisible (gateSlider);
    addAndMakeVisible (gateLabel);

    menuButton.setTooltip ("Settings: input channel, MIDI, undo / redo");
    menuButton.onClick = [this] { showSettingsMenu(); };
    addAndMakeVisible (menuButton);

    // preset arrows either side of the preset list
    prevPresetButton.setTooltip ("Previous preset (Ctrl+Left)");
    nextPresetButton.setTooltip ("Next preset (Ctrl+Right)");
    prevPresetButton.onClick = [this] { stepPresetUI (-1); };
    nextPresetButton.onClick = [this] { stepPresetUI (1); };
    addAndMakeVisible (prevPresetButton);
    addAndMakeVisible (nextPresetButton);
    proc.onPresetStep = [safe = juce::Component::SafePointer<VibeFXEditor> (this)] (int dir)
    {
        if (safe != nullptr) safe->stepPresetUI (dir);
    };

    // bottom bar: scenes 1-8 and the MIDI light
    for (int i = 0; i < VibeFXProcessor::numScenes; ++i)
    {
        auto* b = sceneButtons.add (new juce::TextButton (juce::String (i + 1)));
        b->setTooltip ("Scene " + juce::String (i + 1) + " (key " + juce::String (i + 1)
                       + "): knobs and on/off switches of this preset. Changes stay in the scene.");
        b->setColour (juce::TextButton::buttonColourId, Colours::field);
        b->setColour (juce::TextButton::buttonOnColourId, Colours::accent);
        b->setColour (juce::TextButton::textColourOffId, Colours::caption);
        b->setColour (juce::TextButton::textColourOnId, Colours::field);
        b->onClick = [this, i] { chooseScene (i); };
        addAndMakeVisible (b);
    }
    sceneLabel.setFont (capsFont (10.5f));
    sceneLabel.setColour (juce::Label::textColourId, Colours::onDark.withAlpha (0.7f));
    sceneLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (sceneLabel);
    midiLight.setFont (capsFont (10.5f));
    midiLight.setColour (juce::Label::textColourId, Colours::onDark.withAlpha (0.45f));
    midiLight.setJustificationType (juce::Justification::centredRight);
    midiLight.setText ("MIDI", juce::dontSendNotification);
    midiLight.setTooltip ("Lights up on incoming MIDI. Program Change = presets, CC 69 = scene (0-7), CC 80 / 81 = previous / next preset. Change in the settings menu.");
    addAndMakeVisible (midiLight);
    setWantsKeyboardFocus (true);
    addMouseListener (this, true);

    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setTooltip ("Presets - pick one to load it (picking the current one again undoes your changes)");
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedItemIndex();
        if (juce::isPositiveAndBelow (idx, presetFiles.size()))
        {
            selected = nullptr;
            if (! proc.loadPreset (presetFiles[idx]))
                panel.showNote ("Could not read the preset " + presetFiles[idx].getFileName());
        }
        updatePresetDisplay();
    };
    for (auto* b : { &saveButton, &saveAsButton, &newButton }) // small text links above the preset list
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        b->setColour (juce::TextButton::textColourOffId, Colours::caption);
        b->setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
        b->setButtonText (b->getButtonText().toUpperCase());
        b->getProperties().set ("flat", true);
    }
    saveButton.setTooltip ("Save (Ctrl+S)");
    newButton.setTooltip ("New preset: start from the default chain (Ctrl+N)");
    saveButton.onClick = [this] { saveCurrentPreset(); };
    saveAsButton.setTooltip ("Save as a new preset, asks for a name (Ctrl+Shift+S)");
    saveAsButton.onClick = [this] { savePresetAs(); };
    newButton.onClick = [this] { startNewPreset(); };
    addAndMakeVisible (presetBox);
    addAndMakeVisible (saveButton);
    addAndMakeVisible (saveAsButton);
    addAndMakeVisible (newButton);
    refreshPresetList();

    stripViewport.setViewedComponent (&strip, false);
    stripViewport.setScrollBarsShown (false, true);
    stripViewport.setScrollBarThickness (8);
    addAndMakeVisible (stripViewport);
    addAndMakeVisible (panel);
    addAndMakeVisible (browser);
    addChildComponent (tuner); // above the inspector when open

    proc.chain.onStructureChanged = [safe = juce::Component::SafePointer<VibeFXEditor> (this)]
    {
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->rebuild(); });
    };

    setResizable (true, true);
    setResizeLimits (1060, 660, 2400, 1600);
    setSize (1280, 780);

    libraryIndex.rescan (proc.getLibraryFolder());
    rebuild();
    const auto blocks = proc.chain.getBlocks();
    for (auto& b : blocks)
        if (b->typeId == "nam_amp") { select (b); break; }

    startTimerHz (20);
    runUiSnapshotsIfRequested (*this);
    runPedalTestIfRequested();

    // VIBEFX_STRESS=<file>: switch models of every block very fast (stock and library files),
    // then write "ok" to the file. A crash shows up as a missing file.
    const auto stressOut = juce::SystemStats::getEnvironmentVariable ("VIBEFX_STRESS", {});
    if (stressOut.isNotEmpty())
    {
        stressTimer = std::make_unique<juce::TimedCallback> ([this, stressOut, n = 0]() mutable
        {
            auto blocks = proc.chain.getBlocks();
            if (blocks.empty()) return;
            auto& rng = juce::Random::getSystemRandom();
            auto b = blocks[(size_t) rng.nextInt ((int) blocks.size())];
            select (b);
            auto entries = getModelEntries (b.get());
            if (! entries.empty())
                applyEntry (entries[(size_t) rng.nextInt ((int) entries.size())]);
            if (++n % 3 == 0)
                panel.pickRandomModel();
            if (n == 1500)
            {
                stressTimer->stopTimer();
                juce::File (stressOut).replaceWithText ("ok " + juce::String (n));
            }
        });
        stressTimer->startTimer (6);
    }
}

VibeFXEditor::~VibeFXEditor()
{
    proc.chain.onStructureChanged = nullptr;
    proc.onPresetStep = nullptr;
    stopTimer();
    setLookAndFeel (nullptr);
}

void VibeFXEditor::PillSwitch::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = getToggleState();
    g.setColour (on ? Colours::onGreen : Colours::field);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (on ? Colours::onGreen.brighter (0.2f) : (over ? Colours::caption : Colours::outline));
    g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.5f, 1.0f);
    const float d = r.getHeight() - 4.0f;
    const float x = on ? r.getRight() - d - 2.0f : r.getX() + 2.0f;
    g.setColour (on ? juce::Colours::white : Colours::caption);
    g.fillEllipse (x, r.getY() + 2.0f, d, d);
}

void VibeFXEditor::MenuButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat();
    if (over || down)
    {
        g.setColour (Colours::panelHi);
        g.fillRoundedRectangle (r, 6.0f);
    }
    g.setColour (over ? Colours::text : Colours::caption);
    for (int i = -1; i <= 1; ++i)
        g.fillEllipse (r.getCentreX() - 2.0f, r.getCentreY() + (float) i * 6.0f - 2.0f, 4.0f, 4.0f);
}

void VibeFXEditor::showSettingsMenu()
{
    juce::PopupMenu menu;
    auto* modeParam = proc.apvts.getParameter ("inputMode");
    const int mode = juce::roundToInt (proc.apvts.getRawParameterValue ("inputMode")->load());
    juce::PopupMenu input;
    const auto names = modeParam->getAllValueStrings();
    for (int i = 0; i < names.size(); ++i)
        input.addItem (100 + i, names[i], true, i == mode);
    menu.addSubMenu ("Input channel", input);
    menu.addSeparator();
    menu.addItem (1, "Undo   (Ctrl+Z)", ! undoStack.empty());
    menu.addItem (2, "Redo   (Ctrl+Y)", ! redoStack.empty());
    menu.addSeparator();
    auto* st = proc.appProperties.getUserSettings();
    juce::PopupMenu midiMenu;
    midiMenu.addItem (200, "Program Change selects presets", true, st->getBoolValue ("midiProgramChange", true));
    midiMenu.addItem (201, "Learn scene CC (now CC " + juce::String (proc.getMidiCC ("midiSceneCC", 69)) + ", value 0-7)");
    midiMenu.addItem (202, "Learn previous preset CC (now CC " + juce::String (proc.getMidiCC ("midiPrevCC", 80)) + ")");
    midiMenu.addItem (203, "Learn next preset CC (now CC " + juce::String (proc.getMidiCC ("midiNextCC", 81)) + ")");
    midiMenu.addSeparator();
    midiMenu.addItem (204, "Forget pedal on / off assignments", st->getValue ("midiBypass").isNotEmpty());
    menu.addSubMenu ("MIDI", midiMenu);
    {
        const bool clean = st->getBoolValue ("transposeClean", true);
        juce::PopupMenu tr;
        tr.addItem (300, "Clean chords (about 15 ms more delay while shifting)", true, clean);
        tr.addItem (301, "Low latency", true, ! clean);
        menu.addSubMenu ("Transpose quality", tr);
    }
    menu.addItem (3, "Keyboard shortcuts...");
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButton),
                        [safe = juce::Component::SafePointer<VibeFXEditor> (this)] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r >= 100 && r < 110)
            if (auto* p = safe->proc.apvts.getParameter ("inputMode"))
                p->setValueNotifyingHost (p->convertTo0to1 ((float) (r - 100)));
        auto* st = safe->proc.appProperties.getUserSettings();
        using L = VibeFXProcessor::MidiLearn;
        switch (r)
        {
            case 1: safe->undo(); break;
            case 2: safe->redo(); break;
            case 3: safe->showShortcuts(); break;
            case 200: st->setValue ("midiProgramChange", ! st->getBoolValue ("midiProgramChange", true)); break;
            case 201: safe->proc.startMidiLearn (L::sceneCC); safe->panel.showNote ("MIDI learn: move the control that should pick scenes"); break;
            case 202: safe->proc.startMidiLearn (L::prevCC); safe->panel.showNote ("MIDI learn: press the button for the previous preset"); break;
            case 203: safe->proc.startMidiLearn (L::nextCC); safe->panel.showNote ("MIDI learn: press the button for the next preset"); break;
            case 204: safe->proc.clearBlockMidi(); break;
            case 300: safe->proc.setTransposeClean (true); break;
            case 301: safe->proc.setTransposeClean (false); break;
            default: break;
        }
        safe->proc.appProperties.saveIfNeeded();
    });
}

void VibeFXEditor::ArrowButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat();
    if (over || down)
    {
        g.setColour (Colours::panelHi);
        g.fillRoundedRectangle (r, 5.0f);
    }
    const auto c = r.getCentre();
    juce::Path p;
    const float s = 4.0f, d = left ? 1.0f : -1.0f;
    p.startNewSubPath (c.x + d * s * 0.6f, c.y - s);
    p.lineTo (c.x - d * s * 0.6f, c.y);
    p.lineTo (c.x + d * s * 0.6f, c.y + s);
    g.setColour (over ? Colours::text : Colours::caption);
    g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void VibeFXEditor::stepPresetUI (int dir)
{
    selected = nullptr;
    proc.stepPreset (dir);
    updatePresetDisplay();
}

void VibeFXEditor::chooseScene (int index)
{
    proc.selectScene (index);
    updateSceneButtons();
}

void VibeFXEditor::updateSceneButtons()
{
    const int cur = proc.getCurrentScene();
    for (int i = 0; i < sceneButtons.size(); ++i)
    {
        auto* b = sceneButtons[i];
        b->setToggleState (i == cur, juce::dontSendNotification);
        // scenes in use read brighter than empty ones
        b->setColour (juce::TextButton::textColourOffId, proc.sceneUsed (i) ? Colours::text : Colours::textDim.withAlpha (0.7f));
    }
}

void VibeFXEditor::showShortcuts()
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::NoIcon, "Keyboard shortcuts",
        "Ctrl+S          Save preset\n"
        "Ctrl+Shift+S    Save preset as...\n"
        "Ctrl+N          New preset\n"
        "Ctrl+Z          Undo\n"
        "Ctrl+Y          Redo (also Ctrl+Shift+Z)\n"
        "Ctrl+Left/Right Previous / next preset\n"
        "1 ... 8         Scene 1 ... 8\n"
        "Delete          Remove the selected block\n"
        "Ctrl+D          Duplicate the selected block\n"
        "B               Selected block on / off\n"
        "T               Tuner\n"
        "Esc             Close the tuner");
}

void VibeFXEditor::mouseDown (const juce::MouseEvent&)
{
    // a text field keeps its focus; anything else hands the keyboard to the shortcuts
    if (! hasKeyboardFocus (true))
        grabKeyboardFocus();
}

bool VibeFXEditor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const bool cmd = mods.isCommandDown();
    const int code = key.getKeyCode();
    auto is = [&] (int c) { return code == c || code == juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) c); };

    if (cmd && is ('s')) { mods.isShiftDown() ? savePresetAs() : saveCurrentPreset(); return true; }
    if (cmd && is ('n')) { startNewPreset(); return true; }
    if (cmd && is ('z')) { mods.isShiftDown() ? redo() : undo(); return true; }
    if (cmd && is ('y')) { redo(); return true; }
    if (cmd && code == juce::KeyPress::leftKey)  { stepPresetUI (-1); return true; }
    if (cmd && code == juce::KeyPress::rightKey) { stepPresetUI (1); return true; }
    if (cmd && is ('d') && selected != nullptr)
    {
        if (const int idx = proc.chain.indexOf (selected.get()); idx >= 0)
            if (auto nb = proc.chain.duplicateBlock (idx)) selected = nb;
        return true;
    }
    if (mods.isAnyModifierKeyDown() && ! mods.isShiftDown())
        return false;
    if ((code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) && selected != nullptr)
    {
        removeBlock (selected);
        return true;
    }
    if (code == juce::KeyPress::escapeKey && tuner.isOpen()) { showTuner (false); return true; }
    if (is ('t')) { showTuner (! tuner.isOpen()); return true; }
    if (is ('b') && selected != nullptr) { toggleBypass (selected); return true; }
    if (code >= '1' && code <= '8') { chooseScene (code - '1'); return true; }
    return false;
}

// Undo: a snapshot of the whole state is kept when a change has settled (no mouse button held).
void VibeFXEditor::resetUndo()
{
    undoStack.clear();
    redoStack.clear();
    undoCurrent = proc.createStateTree();
    undoCurrent.removeProperty ("preset", nullptr);
    undoCurrent.removeProperty ("presetModified", nullptr);
    undoXml = undoCurrent.toXmlString();
    undoPresetFile = proc.getCurrentPreset();
}

void VibeFXEditor::trackUndo()
{
    if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        return; // mid-drag: wait until the knob is let go
    if (proc.getCurrentPreset() != undoPresetFile || ! undoCurrent.isValid())
    {
        resetUndo(); // another preset: its own history
        return;
    }
    auto now = proc.createStateTree();
    now.removeProperty ("preset", nullptr);
    now.removeProperty ("presetModified", nullptr);
    const auto xml = now.toXmlString();
    if (resyncUndo)
    {
        resyncUndo = false;
        undoCurrent = now;
        undoXml = xml;
        return;
    }
    if (xml == undoXml)
        return;
    undoStack.push_back (undoCurrent);
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
    undoCurrent = now;
    undoXml = xml;
}

void VibeFXEditor::undo()
{
    trackUndo(); // the last change may not have been picked up yet
    if (undoStack.empty())
        return;
    redoStack.push_back (undoCurrent);
    undoCurrent = undoStack.back();
    undoStack.pop_back();
    undoXml = undoCurrent.toXmlString();
    proc.applyState (undoCurrent);
    resyncUndo = true;
    rebuild();
    updateSceneButtons();
    panel.showNote ("Undo");
}

void VibeFXEditor::redo()
{
    if (redoStack.empty())
        return;
    undoStack.push_back (undoCurrent);
    undoCurrent = redoStack.back();
    redoStack.pop_back();
    undoXml = undoCurrent.toXmlString();
    proc.applyState (undoCurrent);
    resyncUndo = true;
    rebuild();
    updateSceneButtons();
    panel.showNote ("Redo");
}

void VibeFXEditor::refreshPresetList()
{
    presetFiles.clear();
    for (const auto& e : juce::RangedDirectoryIterator (VibeFXProcessor::getPresetFolder(), false, "*.vfx"))
        presetFiles.add (e.getFile());
    presetFiles.sort();
    presetBox.clear (juce::dontSendNotification);
    for (int i = 0; i < presetFiles.size(); ++i)
        presetBox.addItem (presetFiles[i].getFileNameWithoutExtension(), i + 1);
    updatePresetDisplay();
}

void VibeFXEditor::requestPackModels (const vfx::t3k::Tone& tone)
{
    if (tone.id <= 0 || packRequested.count (tone.id) > 0 || proc.tone3000 == nullptr || ! proc.tone3000->isSignedIn())
        return;
    packRequested.insert (tone.id);
    proc.tone3000->fetchModels (tone.id, [safe = juce::Component::SafePointer<VibeFXEditor> (this), id = tone.id]
                                         (vfx::t3k::Result r, juce::Array<vfx::t3k::Model> ms)
    {
        if (safe == nullptr) return;
        if (! r.ok || ms.isEmpty())
        {
            safe->packRequested.erase (id); // try again next time
            return;
        }
        safe->packModels[id] = ms;
        safe->panel.updatePack (true);
    });
}

void VibeFXEditor::updatePresetDisplay()
{
    const auto cur = proc.getCurrentPreset();
    const bool modified = proc.isPresetModified();
    const int idx = presetFiles.indexOf (cur);
    const auto name = cur != juce::File() ? cur.getFileNameWithoutExtension() : juce::String ("New preset");

    if (idx >= 0 && ! modified)
    {
        if (presetBox.getSelectedItemIndex() != idx)
            presetBox.setSelectedItemIndex (idx, juce::dontSendNotification);
    }
    else if (const auto text = name + (modified ? " *" : ""); presetBox.getText() != text || presetBox.getSelectedId() != 0)
    {
        presetBox.setSelectedId (0, juce::dontSendNotification);
        presetBox.setText (text, juce::dontSendNotification);
    }

    const bool canOverwrite = cur != juce::File() && cur.existsAsFile();
    saveButton.setTooltip ((canOverwrite ? "Save the changes to \"" + name + "\"" : juce::String ("Save as a new preset")) + " (Ctrl+S)");
}

void VibeFXEditor::saveCurrentPreset()
{
    const auto cur = proc.getCurrentPreset();
    if (cur == juce::File() || ! cur.existsAsFile())
    {
        savePresetAs();
        return;
    }
    if (proc.savePreset (cur))
        panel.showNote ("Saved \"" + cur.getFileNameWithoutExtension() + "\"");
    else
        panel.showNote ("Could not save " + cur.getFullPathName() + " - is the folder read-only?");
    updatePresetDisplay();
}

void VibeFXEditor::savePresetAs()
{
    const auto cur = proc.getCurrentPreset();
    auto* w = new juce::AlertWindow ("Save preset as", "Name of the new preset:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", cur != juce::File() ? cur.getFileNameWithoutExtension() + " 2" : juce::String ("My Preset"));
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<VibeFXEditor> (this), w] (int res)
    {
        if (safe == nullptr || res != 1)
            return;
        const auto name = juce::File::createLegalFileName (w->getTextEditorContents ("name").trim());
        if (name.isEmpty())
            return;
        const auto file = VibeFXProcessor::getPresetFolder().getChildFile (name + ".vfx");
        auto write = [safe, file]
        {
            if (safe == nullptr) return;
            if (safe->proc.savePreset (file))
                safe->panel.showNote ("Saved as \"" + file.getFileNameWithoutExtension() + "\"");
            else
                safe->panel.showNote ("Could not save " + file.getFullPathName() + " - is the folder read-only?");
            safe->refreshPresetList();
        };
        if (file.existsAsFile())
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Replace preset?",
                                                "A preset called \"" + name + "\" already exists. Replace it?", "Replace", "Cancel", nullptr,
                                                juce::ModalCallbackFunction::create ([write] (int r) { if (r == 1) write(); }));
        else
            write();
    }), true);
}

void VibeFXEditor::startNewPreset()
{
    auto start = [safe = juce::Component::SafePointer<VibeFXEditor> (this)]
    {
        if (safe == nullptr) return;
        safe->selected = nullptr;
        safe->proc.newPreset();
        safe->updatePresetDisplay();
    };
    if (! proc.isPresetModified())
    {
        start();
        return;
    }
    const auto cur = proc.getCurrentPreset();
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "New preset",
                                        cur != juce::File() ? "Unsaved changes to \"" + cur.getFileNameWithoutExtension() + "\" will be lost."
                                                            : juce::String ("The current sound is not saved and will be lost."),
                                        "New preset", "Cancel", nullptr,
                                        juce::ModalCallbackFunction::create ([start] (int r) { if (r == 1) start(); }));
}

void VibeFXEditor::requestRebuild()
{
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<VibeFXEditor> (this)]
    {
        if (safe != nullptr) safe->rebuild();
    });
}

void VibeFXEditor::rebuild()
{
    const auto blocks = proc.chain.getBlocks();
    if (selected != nullptr && std::find (blocks.begin(), blocks.end(), selected) == blocks.end())
        selected = nullptr;

    strip.setSize (strip.getWidth(), stripViewport.getHeight() - 10);
    strip.rebuild();
    panel.setBlock (selected);
    browser.setBlock (selected.get());
}

void VibeFXEditor::refreshTiles()
{
    for (auto* t : strip.tiles)
        t->repaint();
}

void VibeFXEditor::rescanLibrary()
{
    libraryIndex.rescan (proc.getLibraryFolder());
    browser.library.refresh();
    panel.refreshModels();
}

void VibeFXEditor::select (vfx::BlockPtr b)
{
    if (selected == b)
        return;
    selected = std::move (b);
    for (auto* t : strip.tiles)
    {
        t->selected = (t->block == selected);
        t->repaint();
    }
    panel.setBlock (selected);
    browser.setBlock (selected.get());
}

void VibeFXEditor::loadFileIntoBlock (vfx::BlockPtr b, const juce::File& f, std::function<void (bool, juce::String)> afterLoad)
{
    // not in the library: it takes the slot's Live / Temp position (replacing the previous one)
    if (b != nullptr && f != juce::File() && libraryIndex.find (f) == nullptr)
        liveTemp[categoryOf (b.get())] = f;
    proc.chain.loadFileAsync (b, f, [safe = juce::Component::SafePointer<VibeFXEditor> (this), f, afterLoad,
                                      weak = std::weak_ptr<vfx::Block> (b)] (bool ok, juce::String err)
    {
        if (safe == nullptr)
            return;
        if (! ok)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not load file",
                                                    f.getFileName() + "\n\n" + err);
        // the capture was measured while it loaded: now the Cab blocks can follow it
        juce::String note;
        if (auto blk = weak.lock(); ok && blk != nullptr)
            note = safe->applyCabForCapture (blk);
        safe->rebuild();
        if (afterLoad)
            afterLoad (ok, note);
        else if (note.isNotEmpty())
            safe->panel.showNote (note.fromFirstOccurrenceOf ("  -  ", false, false));
    });
}

juce::String VibeFXEditor::slotHintFor (const juce::File& f) const
{
    if (const auto* it = libraryIndex.find (f); it != nullptr && it->category.isNotEmpty())
        return it->category;
    return toneJsonFor (f)["vibefx"]["category"].toString();
}

void VibeFXEditor::loadFileForSelected (juce::File f)
{
    const auto msg = loadFileForSlot (f, slotHintFor (f), true);
    if (msg.isNotEmpty())
        panel.showNote (msg);
}

void VibeFXEditor::loadFileSmart (juce::File f)
{
    const auto msg = loadFileForSlot (f, slotHintFor (f), false);
    if (msg.isNotEmpty())
        panel.showNote (msg);
}

// The one place that decides which block a capture / IR goes into:
//  1. its slot: the hint (TONE3000 / library category) if it fits the file, else the selected
//     block's slot if that can hold it, else Amp for .nam and Cab for IRs;
//  2. with "Lock to slot" on, a file for another slot than the selected block is not loaded
//     (it never overwrites another slot behind your back);
//  3. the block: the selected one if it is in that slot, else the first block of that slot,
//     else a new one after the selection. A stock block in the slot is swapped for the capture
//     type in place (bypass kept). One Amp slot means a new amp replaces the old amp model;
//  4. Amp + Cab captures: the Cab block is bypassed (unlocked) or you get a hint (locked).
juce::String VibeFXEditor::loadFileForSlot (juce::File f, juce::String slot, bool respectLock)
{
    if (! f.existsAsFile())
        return "File not found: " + f.getFullPathName();

    const auto* selInfo = selected != nullptr ? vfx::findBlockType (selected->typeId) : nullptr;
    const auto selCat = selInfo != nullptr ? selInfo->category : juce::String();

    if (slot.isNotEmpty() && ! vfx::categoryAcceptsFile (slot, f))
        slot = {};
    if (slot.isEmpty())
        slot = selCat.isNotEmpty() && vfx::categoryAcceptsFile (selCat, f) ? selCat : defaultSlotFor (f);
    if (slot.isEmpty())
        return "Susurrus can't load " + f.getFileName();

    const auto slotLabel = vfx::getCategoryLabel (slot);
    if (respectLock && browser.isLockedToSlot() && selected != nullptr && slot != selCat)
        return "This model belongs in the " + slotLabel + " slot - select the " + vfx::getCategoryShort (slot)
             + " block, or untick Lock to slot, to load it.";

    const auto type = vfx::typeForFileInCategory (slot, f);
    if (type.isEmpty())
        return "Susurrus can't load " + f.getFileName() + " into " + slotLabel;

    vfx::BlockPtr target;
    if (selected != nullptr && selCat == slot)
        target = selected;
    else
        for (auto& b : proc.chain.getBlocks())
            if (const auto* info = vfx::findBlockType (b->typeId); info != nullptr && info->category == slot)
            {
                target = b;
                break;
            }

    juce::String msg;
    if (target == nullptr)
    {
        const int idx = selected != nullptr ? proc.chain.indexOf (selected.get()) + 1 : -1;
        target = proc.chain.addBlock (type, idx);
        if (target == nullptr)
            return "Could not add a " + slotLabel + " block.";
        msg = "Added a " + slotLabel + " block: " + f.getFileNameWithoutExtension();
    }
    else if (target->typeId != type)
    {
        beginModelChange (target);
        const int idx = proc.chain.indexOf (target.get());
        const bool wasBypassed = target->bypassed.load();
        const auto keep = keepsSettingsOnModelChange() && ! resetNextModelChange ? sharedParams (*target) : ParamValues();
        if (auto nb = proc.chain.replaceBlock (idx, type))
        {
            nb->bypassed = wasBypassed;
            applySharedParams (*nb, keep);
            target = nb;
        }
        endModelChange (target);
        msg = slotLabel + ": " + f.getFileNameWithoutExtension();
    }
    else
    {
        beginModelChange (target);
        // same block type: a new file keeps every setting, unless asked to start from defaults
        if (resetNextModelChange || ! keepsSettingsOnModelChange())
            for (auto& prm : target->params)
                if (! prm->hidden)
                    prm->set (prm->defaultValue);
        endModelChange (target);
        msg = slotLabel + ": " + f.getFileNameWithoutExtension();
    }

    select (target);
    // The capture is measured while it loads (level, cab, effects): the Cab blocks follow once it is in.
    loadFileIntoBlock (target, f, [safe = juce::Component::SafePointer<VibeFXEditor> (this), msg] (bool ok, juce::String note)
    {
        if (ok && safe != nullptr && note.isNotEmpty())
            safe->panel.showNote (msg + note);
    });
    return msg;
}

// Cab decision for a NAM capture that just loaded: bypass the Cab block(s) when the capture has a cab
// (measured, from its gear type, or set by the user); switch back on the ones we bypassed when it has none.
juce::String VibeFXEditor::applyCabForCapture (const vfx::BlockPtr& b)
{
    auto* nb = dynamic_cast<vfx::NamBlock*> (b.get());
    if (nb == nullptr || proc.chain.indexOf (b.get()) < 0)
        return {};
    const auto prof = nb->getProfile();
    if (! prof.isValid())
        return {};
    const bool ampSlot = categoryOf (b.get()) == "Amp";

    std::vector<vfx::BlockPtr> cabs;
    for (auto& c : proc.chain.getBlocks())
        if (const auto* info = vfx::findBlockType (c->typeId); info != nullptr && info->category == "Cab")
            cabs.push_back (c);

    const auto why = prof.overrides.cab != vfx::Tri::unknown ? juce::String ("set by you") : prof.cabReason;
    juce::String msg;
    if (prof.hasCab())
    {
        // a double cab is never wanted: bypass ours (it comes back on with the next plain amp)
        bool changed = false;
        for (auto& c : cabs)
            if (! c->bypassed.load())
            {
                c->bypassed = true;
                c->autoBypassed = true;
                bypassChanged (c.get());
                changed = true;
            }
        if (changed)
            msg << "  -  cab in the capture (" << why << "), so the Cab block is off";
    }
    else if (ampSlot)
    {
        // an amp without a cab (or nothing says it has one) needs one: the Cab blocks go on,
        // whoever switched them off
        bool restored = false;
        for (auto& c : cabs)
        {
            c->autoBypassed = false;
            if (c->bypassed.load())
            {
                c->bypassed = false;
                bypassChanged (c.get());
                restored = true;
            }
        }
        if (restored)
            msg << "  -  no cab in the capture (" << why << "), so the Cab block is on";
    }

    if (prof.hasEffects())
        msg << "  -  effects baked in ("
            << (prof.overrides.effects != vfx::Tri::unknown ? juce::String ("set by you") : prof.fxReason) << ")";

    refreshTiles();
    return msg;
}

void VibeFXEditor::addModelProfileMenu (juce::PopupMenu& menu, const vfx::BlockPtr& b, int idBase)
{
    auto* nb = dynamic_cast<vfx::NamBlock*> (b.get());
    if (nb == nullptr)
        return;
    const auto prof = nb->getProfile();
    if (! prof.isValid())
        return;

    auto detected = [] (vfx::Tri t) { return t == vfx::Tri::yes ? juce::String ("yes") : t == vfx::Tri::no ? juce::String ("no") : juce::String ("unclear"); };
    const auto& ov = prof.overrides;
    const auto* lvl = b->findParam ("output");
    const float lv = lvl != nullptr ? lvl->get() : 0.0f;

    juce::PopupMenu sub;
    sub.addSectionHeader (prof.summary());
    sub.addItem (idBase + 0, "Cab in the capture: auto (detected " + detected (prof.autoCab) + " - " + prof.cabReason + ")", true, ov.cab == vfx::Tri::unknown);
    sub.addItem (idBase + 1, "Cab in the capture: yes (bypass the Cab block)", true, ov.cab == vfx::Tri::yes);
    sub.addItem (idBase + 2, "Cab in the capture: no", true, ov.cab == vfx::Tri::no);
    sub.addSeparator();
    sub.addItem (idBase + 3, "Effects baked in: auto (detected " + detected (prof.autoEffects)
                                 + (prof.fxReason.isNotEmpty() ? " - " + prof.fxReason : juce::String()) + ")", true, ov.effects == vfx::Tri::unknown);
    sub.addItem (idBase + 4, "Effects baked in: yes", true, ov.effects == vfx::Tri::yes);
    sub.addItem (idBase + 5, "Effects baked in: no", true, ov.effects == vfx::Tri::no);
    sub.addSeparator();
    sub.addItem (idBase + 6, "Remember the Level knob (" + juce::String (lv, 1) + " dB) as this model's trim", lvl != nullptr && std::abs (lv) > 0.05f);
    sub.addItem (idBase + 7, ov.trimDb ? "Clear the stored trim (" + juce::String (*ov.trimDb, 1) + " dB)" : juce::String ("Clear the stored trim"), ov.trimDb.has_value());
    sub.addItem (idBase + 8, "Measure this model again");
    menu.addSubMenu ("This model: level / cab / effects", sub);
}

void VibeFXEditor::handleModelProfileMenu (const vfx::BlockPtr& b, int item)
{
    auto* nb = dynamic_cast<vfx::NamBlock*> (b.get());
    if (nb == nullptr)
        return;
    const auto prof = nb->getProfile();
    if (! prof.isValid())
        return;
    auto ov = prof.overrides;
    juce::String note;
    switch (item)
    {
        case 0: case 1: case 2:
            ov.cab = item == 0 ? vfx::Tri::unknown : item == 1 ? vfx::Tri::yes : vfx::Tri::no;
            nb->setOverrides (ov);
            note = "Saved for this model." + applyCabForCapture (b);
            break;
        case 3: case 4: case 5:
            ov.effects = item == 3 ? vfx::Tri::unknown : item == 4 ? vfx::Tri::yes : vfx::Tri::no;
            nb->setOverrides (ov);
            note = "Saved for this model.";
            break;
        case 6:
            if (auto* lvl = b->findParam ("output"))
            {
                ov.trimDb = juce::jlimit (-24.0f, 24.0f, ov.trimDb.value_or (0.0f) + lvl->get());
                nb->setOverrides (ov);
                lvl->set (0.0f);
                note = "Trim of " + juce::String (*ov.trimDb, 1) + " dB stored with this model (it applies wherever you load it); Level knob back to 0.";
            }
            break;
        case 7:
            ov.trimDb.reset();
            nb->setOverrides (ov);
            note = "Stored trim cleared.";
            break;
        case 8:
            vfx::ModelProfileStore::instance().forgetAnalysis (prof.hash);
            loadFileIntoBlock (b, b->getLoadedFile(), [safe = juce::Component::SafePointer<VibeFXEditor> (this),
                                                         weak = std::weak_ptr<vfx::Block> (b)] (bool ok, juce::String)
            {
                auto blk = weak.lock();
                if (ok && safe != nullptr && blk != nullptr)
                    if (auto* n = dynamic_cast<vfx::NamBlock*> (blk.get()))
                        safe->panel.showNote ("Measured again: " + n->getProfile().summary());
            });
            note = "Measuring the model again...";
            break;
        default: break;
    }
    if (note.isNotEmpty())
        panel.showNote (note);
    refreshTiles();
}

void VibeFXEditor::applyEffectModel (const vfx::EffectModel& m)
{
    if (selected == nullptr)
        return;

    beginModelChange (selected);
    const auto keep = keepsSettingsOnModelChange() && ! resetNextModelChange ? sharedParams (*selected) : ParamValues();

    if (selected->typeId == m.typeId)
    {
        if (selected->acceptsFiles() && selected->getStateFile() != juce::File())
        {
            selected->clearFile(); // e.g. Stock Cab Sim picked on a cab with an IR loaded
            selected->setRequestedFile ({});
        }
        vfx::applyModelParams (*selected, m);
        applySharedParams (*selected, keep);
        endModelChange (selected);
        panel.setBlock (selected);
        browser.setBlock (selected.get());
        refreshTiles();
        return;
    }

    // Model of another block type in the same category (e.g. Graphic EQ): swap the block in place.
    const int idx = proc.chain.indexOf (selected.get());
    const bool wasBypassed = selected->bypassed.load();
    if (auto nb = proc.chain.replaceBlock (idx, m.typeId))
    {
        vfx::applyModelParams (*nb, m);
        applySharedParams (*nb, keep);
        nb->bypassed = wasBypassed;
        selected = nb; // the structure-change rebuild picks this up
        endModelChange (nb);
    }
}

std::vector<ModelEntry> VibeFXEditor::getModelEntries (const vfx::Block* b) const
{
    std::vector<ModelEntry> out;
    if (b == nullptr)
        return out;
    const auto* info = vfx::findBlockType (b->typeId);
    if (info == nullptr)
        return out;

    std::vector<ModelEntry> favs, files, stock;
    for (auto* m : vfx::getModelsForCategory (info->category))
    {
        ModelEntry e;
        e.label = e.fullName = m->name;
        e.detail = m->info;
        e.model = m;
        e.favorite = isFavorite (e);
        (e.favorite ? favs : stock).push_back (e);
    }
    for (auto& it : libraryIndex.filter (info->category, {}))
    {
        ModelEntry e;
        e.label = e.fullName = it.name;
        e.detail = it.creator.isNotEmpty() ? "by " + it.creator : it.file.getFileName();
        e.file = it.file;
        e.favorite = it.favorite;
        (e.favorite ? favs : files).push_back (e);
    }

    // Live / Temp: the last file not in the library played in this slot (a TONE3000 preview, a
    // file loaded from disk) - or what the block plays now if that is such a file (preset, A/B)
    auto temp = liveTempFor (info->category);
    if (const auto loaded = b->getLoadedFile(); temp == juce::File() && loaded != juce::File() && libraryIndex.find (loaded) == nullptr)
        temp = loaded;
    std::optional<ModelEntry> live;
    if (temp != juce::File() && b->acceptsFiles() && vfx::categoryAcceptsFile (info->category, temp))
    {
        ModelEntry e;
        e.label = e.fullName = temp.getFileNameWithoutExtension();
        const auto tone = toneJsonFor (temp)["tone"];
        const auto title = tone["title"].toString();
        e.detail = title.isNotEmpty() && title != e.label ? "TONE3000: " + title + "  -  not saved" : juce::String ("not saved - Save to keep it");
        e.file = temp;
        e.preview = true;
        live = e;
    }

    // favorites: stock and files together, by name
    std::stable_sort (favs.begin(), favs.end(), [] (const ModelEntry& x, const ModelEntry& y) { return x.label.compareNatural (y.label) < 0; });

    const int sections = (live ? 1 : 0) + (favs.empty() ? 0 : 1) + (files.empty() ? 0 : 1) + (stock.empty() ? 0 : 1);
    auto section = [&out, sections] (const juce::String& title, std::vector<ModelEntry>& items)
    {
        if (items.empty())
            return;
        if (sections > 1)
        {
            ModelEntry h;
            h.header = true;
            h.label = title;
            out.push_back (h);
        }
        for (auto& e : items) out.push_back (e);
    };
    if (live)
    {
        std::vector<ModelEntry> one { *live };
        section ("Live / Temp  -  not saved", one);
    }
    section (juce::String (juce::CharPointer_UTF8 ("\xe2\x98\x85 Favorites")), favs);
    section ("My library", files);
    section ("Stock", stock);

    // Same name twice (e.g. two captures of one amp): add what tells them apart - the file name,
    // else the pack (folder), else the creator - so truncated rows never look identical.
    std::map<juce::String, int> count;
    for (auto& e : out)
        if (e.isLibraryFile())
            ++count[e.label.toLowerCase()];
    for (auto& e : out)
    {
        if (! e.isLibraryFile() || count[e.label.toLowerCase()] < 2)
            continue;
        juce::String extra = e.file.getFileNameWithoutExtension();
        if (extra.equalsIgnoreCase (e.label))
            extra = e.file.getParentDirectory().getFileName();
        if (const auto* it = libraryIndex.find (e.file); it != nullptr && it->creator.isNotEmpty()
            && (extra.isEmpty() || extra.equalsIgnoreCase (e.label)))
            extra = it->creator;
        if (extra.isNotEmpty() && ! extra.equalsIgnoreCase (e.label))
        {
            e.label << "  -  " << extra;
            e.fullName = e.label;
        }
    }
    return out;
}

bool VibeFXEditor::isCurrentEntry (const ModelEntry& e, const vfx::Block* b)
{
    if (b == nullptr || e.header)
        return false;
    if (e.model != nullptr)
        return (! b->acceptsFiles() || b->getLoadedFile() == juce::File())
               && e.model->typeId == b->typeId && e.model->name == b->modelName;
    return b->acceptsFiles() && e.file != juce::File() && b->getLoadedFile() == e.file;
}

juce::String VibeFXEditor::displayNameFor (const vfx::Block& b) const
{
    if (const auto* it = libraryIndex.find (b.getLoadedFile()))
        return it->name;
    return currentModelName (b);
}

juce::String VibeFXEditor::sourceBadge (const vfx::Block& b)
{
    const auto* info = vfx::findBlockType (b.typeId);
    if (info == nullptr)
        return {};
    if (info->source == vfx::BlockSource::stock)
        return b.acceptsFiles() && b.getLoadedFile() != juce::File() ? "IR" : "STOCK";
    if (b.getLoadedFile() == juce::File())
        return b.modelName.isNotEmpty() ? "STOCK" : ""; // e.g. Stock Cab Sim
    return info->source == vfx::BlockSource::nam ? "NAM" : "IR";
}

void VibeFXEditor::applyEntry (ModelEntry e, bool resetToDefaults)
{
    if (e.header || selected == nullptr)
        return;
    if (isCurrentEntry (e, selected.get()) && ! resetToDefaults)
        return; // already playing: no reload, no A/B step
    const juce::ScopedValueSetter<bool> svs (resetNextModelChange, resetToDefaults);
    if (e.model != nullptr)
        applyEffectModel (*e.model);
    else if (e.file.existsAsFile())
        loadFileForSelected (e.file);
    else if (e.file != juce::File())
        panel.showNote ("File not found: " + e.file.getFullPathName());
}

// ---------------------------------------------------------------------------
// Favorites, chain helpers
// ---------------------------------------------------------------------------
bool VibeFXEditor::isFavorite (const ModelEntry& e) const
{
    if (e.model != nullptr)
        return juce::StringArray::fromLines (proc.appProperties.getUserSettings()->getValue ("favoriteModels"))
                   .contains (stockFavoriteKey (*e.model));
    if (const auto* it = libraryIndex.find (e.file))
        return it->favorite;
    return false;
}

void VibeFXEditor::toggleFavorite (const ModelEntry& e)
{
    if (e.model != nullptr)
    {
        auto* settings = proc.appProperties.getUserSettings();
        auto favs = juce::StringArray::fromLines (settings->getValue ("favoriteModels"));
        favs.removeEmptyStrings();
        const auto key = stockFavoriteKey (*e.model);
        if (favs.contains (key)) favs.removeString (key);
        else                     favs.add (key);
        settings->setValue ("favoriteModels", favs.joinIntoString ("\n"));
        proc.appProperties.saveIfNeeded();
        panel.refreshModels();
        return;
    }
    const auto* it = libraryIndex.find (e.file);
    if (it == nullptr)
    {
        panel.showNote ("Only saved models can be favorites - press Save on the Live / Temp card first.");
        return;
    }
    const bool fav = ! it->favorite;
    if (! libraryIndex.setFavorite (e.file, fav))
        panel.showNote ("Could not write the library data (" + libraryIndex.getFolder().getFullPathName() + ") - is the folder read-only?");
    libraryChanged();
}

void VibeFXEditor::libraryChanged()
{
    browser.library.refresh();
    panel.refreshModels();
    refreshTiles();
}

// ---------------------------------------------------------------------------
// Live / Temp, save, delete
// ---------------------------------------------------------------------------
juce::File VibeFXEditor::liveTempFor (const juce::String& category) const
{
    const auto it = liveTemp.find (category);
    if (it == liveTemp.end() || ! it->second.existsAsFile() || libraryIndex.find (it->second) != nullptr)
        return {};
    return it->second;
}

void VibeFXEditor::discardLiveTemp (const juce::String& category)
{
    liveTemp.erase (category);
    panel.refreshModels();
}

juce::String VibeFXEditor::saveToLibrary (const juce::File& f)
{
    if (! f.existsAsFile())
        return "File not found: " + f.getFullPathName();
    if (libraryIndex.find (f) != nullptr)
        return "Already in your library: " + f.getFileNameWithoutExtension();

    const auto lib = proc.getLibraryFolder();
    const auto cacheRoot = vfx::t3k::Client::getPreviewCacheRoot();
    juce::File dest;
    juce::String slot;
    for (auto& b : proc.chain.getBlocks())
        if (b->getStateFile() == f) { slot = categoryOf (b.get()); break; }

    if (f.isAChildOf (cacheRoot))
    {
        // a TONE3000 preview: same place as a Save in the TONE3000 tab, with its tone.json
        // (creator, license, slot) and picture - so it works offline right away
        dest = lib.getChildFile (f.getRelativePathFrom (cacheRoot));
        const auto srcDir = f.getParentDirectory(), dstDir = dest.getParentDirectory();
        if (! dstDir.createDirectory())
            return "Could not create " + dstDir.getFullPathName();
        for (const auto* extra : { "tone.json", "preview.jpg" })
            if (srcDir.getChildFile (extra).existsAsFile() && ! dstDir.getChildFile (extra).existsAsFile())
                srcDir.getChildFile (extra).copyFileTo (dstDir.getChildFile (extra));
    }
    else
    {
        const auto dir = lib.getChildFile ("Imported");
        if (! dir.createDirectory())
            return "Could not create " + dir.getFullPathName();
        dest = dir.getChildFile (f.getFileName());
        if (dest.existsAsFile() && dest.getSize() != f.getSize())
            dest = dest.getNonexistentSibling (false);
    }
    if (! dest.existsAsFile() && ! f.copyFileTo (dest))
        return "Could not save to " + dest.getFullPathName();

    libraryIndex.rescan (lib);
    if (slot.isNotEmpty() && ! f.isAChildOf (cacheRoot) && vfx::categoryAcceptsFile (slot, dest))
        libraryIndex.setCategory (dest, slot); // own files: remember which slot it was saved from
    browser.library.refresh();
    onModelSaved (f, dest);
    browser.tone3000.repaint(); // its "saved" stars
    return "Saved to My library: " + dest.getFileNameWithoutExtension();
}

void VibeFXEditor::onModelSaved (const juce::File& tempCopy, const juce::File& libCopy)
{
    for (auto it = liveTemp.begin(); it != liveTemp.end();)
        it = it->second == tempCopy ? liveTemp.erase (it) : std::next (it);
    // blocks (and the A/B sides) playing the temp copy now point into the library: presets and
    // projects keep working after the cache is cleared
    for (auto& b : proc.chain.getBlocks())
        if (b->getStateFile() == tempCopy)
            loadFileIntoBlock (b, libCopy);
    for (auto* side : { &ab.a, &ab.b })
        if (side->isValid() && side->getProperty ("file").toString() == tempCopy.getFullPathName())
            side->setProperty ("file", libCopy.getFullPathName(), nullptr);
    panel.refreshModels();
}

void VibeFXEditor::confirmDeleteFromLibrary (const juce::File& f)
{
    const auto* it = libraryIndex.find (f);
    if (it == nullptr)
    {
        panel.showNote ("Only models saved in your library can be deleted here.");
        return;
    }
    const auto name = it->name;
    int users = 0;
    for (auto& b : proc.chain.getBlocks())
        if (b->getStateFile() == f) ++users;
    const auto path = f.getFullPathName();
    const bool inAb = (ab.a.isValid() && ab.a.getProperty ("file").toString() == path)
                   || (ab.b.isValid() && ab.b.getProperty ("file").toString() == path);

    juce::String msg = "Move \"" + name + "\" to the Recycle Bin?\n" + f.getFileName() + "\n";
    if (users > 0)
        msg << "\nIt is loaded in " << users << (users == 1 ? " block" : " blocks")
            << " - that slot is cleared (no sound from it until you pick another model).";
    if (inAb)
        msg << "\nIt is one side of the A/B comparison - the comparison ends.";
    msg << "\n\nYou can restore it from the Recycle Bin.";

    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Delete from library", msg, "Move to Recycle Bin", "Cancel", nullptr,
                                        juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<VibeFXEditor> (this), f, name, inAb] (int res)
    {
        if (res != 1 || safe == nullptr)
            return;
        auto& ed = *safe;
        const bool ok = ed.libraryIndex.moveToTrash (f);
        if (ok) // only then: a file that could not be deleted keeps playing
        {
            if (inAb)
                ed.abClear();
            for (auto& b : ed.proc.chain.getBlocks())
                if (b->getStateFile() == f)
                {
                    b->clearFile();
                    b->setRequestedFile ({});
                }
        }
        ed.rescanLibrary();
        ed.requestRebuild();
        ed.panel.showNote (ok ? "Moved "" + name + "" to the Recycle Bin."
                              : "Could not move "" + name + "" to the Recycle Bin - is the file in use or read-only?");
    }));
}

bool VibeFXEditor::usedElsewhereInChain (const ModelEntry& e, const vfx::Block* except) const
{
    if (e.header)
        return false;
    for (auto& b : proc.chain.getBlocks())
        if (b.get() != except && isCurrentEntry (e, b.get()))
            return true;
    return false;
}

bool VibeFXEditor::isEdited (const vfx::Block& b)
{
    if (b.acceptsFiles() && b.getLoadedFile() != juce::File())
        return false;
    const auto* m = vfx::findModel (categoryOf (&b), b.modelName);
    if (m == nullptr || m->typeId != b.typeId)
        return false;
    for (auto& prm : b.params)
    {
        if (prm->hidden)
            continue;
        float want = prm->defaultValue;
        for (auto& [id, v] : m->values)
            if (id == prm->id) want = juce::jlimit (prm->minValue, prm->maxValue, v);
        if (std::abs (prm->get() - want) > juce::jmax (1.0e-4f, (prm->maxValue - prm->minValue) * 1.0e-3f))
            return true;
    }
    return false;
}

void VibeFXEditor::duplicateWithEntry (ModelEntry e)
{
    if (selected == nullptr || e.header)
        return;
    const auto original = selected;
    const int idx = proc.chain.indexOf (original.get());
    auto copy = proc.chain.duplicateBlock (idx);
    if (copy == nullptr)
        return;
    original->bypassed = true; // the copy plays; switch the LEDs to compare
    selected = copy;
    for (auto* t : strip.tiles) t->selected = (t->block == selected);
    if (! isCurrentEntry (e, copy.get()))
    {
        const juce::ScopedValueSetter<bool> svs (abSwitching, true); // a fresh copy is not an A/B step
        applyEntry (e);
    }
    panel.showNote ("Duplicated - the original is bypassed. Click the LEDs in the chain to compare.");
}

void VibeFXEditor::revealInBrowser (const juce::File& f)
{
    if (! browser.isVisible())
    {
        panel.showNote ("This slot has no browser.");
        return;
    }
    browser.revealInLibrary (f);
}

void VibeFXEditor::toggleBypass (const vfx::BlockPtr& b)
{
    if (b == nullptr) return;
    b->bypassed = ! b->bypassed.load(); // the audio thread reads it (with its own short crossfade)
    b->autoBypassed = false;            // switched by hand: the plugin leaves it alone from now on
    bypassChanged (b.get());
}

void VibeFXEditor::bypassChanged (const vfx::Block* b)
{
    if (auto* t = strip.tileFor (b))
        t->syncState();
    if (b != nullptr && b == selected.get())
    {
        panel.refreshBypass();
        panel.refreshModels();
    }
    panel.refreshAb();
}

void VibeFXEditor::removeBlock (const vfx::BlockPtr& b)
{
    const int idx = proc.chain.indexOf (b.get());
    if (idx >= 0)
        proc.chain.removeBlock (idx);
}

void VibeFXEditor::clearBlockFile (const vfx::BlockPtr& b)
{
    if (b == nullptr || ! b->acceptsFiles())
        return;
    beginModelChange (b);
    b->clearFile();
    b->setRequestedFile ({});
    endModelChange (b);
    requestRebuild();
}

bool VibeFXEditor::keepsSettingsOnModelChange() const
{
    return proc.appProperties.getUserSettings()->getBoolValue ("keepModelSettings", true);
}

void VibeFXEditor::setKeepsSettingsOnModelChange (bool keep)
{
    proc.appProperties.getUserSettings()->setValue ("keepModelSettings", keep);
    proc.appProperties.saveIfNeeded();
}

// ---------------------------------------------------------------------------
// Drag-and-drop from the model list / browser onto the chain
// ---------------------------------------------------------------------------
juce::String VibeFXEditor::dropOnBlock (vfx::BlockPtr target, const juce::String& description)
{
    if (target == nullptr || proc.chain.indexOf (target.get()) < 0)
        return {};
    const auto cat = categoryOf (target.get());
    juce::String msg;
    if (description.startsWith ("model:"))
    {
        const auto body = description.fromFirstOccurrenceOf ("model:", false, false);
        const auto mcat = body.upToFirstOccurrenceOf ("|", false, false);
        const auto* m = vfx::findModel (mcat, body.fromFirstOccurrenceOf ("|", false, false));
        if (m == nullptr)
            return {};
        if (mcat != cat)
            msg = m->name + " is a " + vfx::getCategoryLabel (mcat) + " model - drop it on that block, or between blocks to add one.";
        else
        {
            select (target);
            applyEffectModel (*m);
        }
    }
    else if (description.startsWith ("file:"))
    {
        const juce::File f (description.fromFirstOccurrenceOf ("file:", false, false));
        if (! f.existsAsFile())
            msg = "File not found: " + f.getFullPathName();
        else if (! vfx::categoryAcceptsFile (cat, f))
            msg = "The " + vfx::getCategoryLabel (cat) + " block can't load " + f.getFileName() + ".";
        else
        {
            select (target);
            msg = loadFileForSlot (f, cat, false); // dropped on this block: it goes here whatever the lock says
        }
    }
    if (msg.isNotEmpty())
        panel.showNote (msg);
    return msg;
}

juce::String VibeFXEditor::dropAtIndex (int index, const juce::String& description)
{
    juce::String msg;
    if (description.startsWith ("model:"))
    {
        const auto body = description.fromFirstOccurrenceOf ("model:", false, false);
        const auto* m = vfx::findModel (body.upToFirstOccurrenceOf ("|", false, false), body.fromFirstOccurrenceOf ("|", false, false));
        if (m == nullptr)
            return {};
        if (auto nb = proc.chain.addBlock (m->typeId, index))
        {
            vfx::applyModelParams (*nb, *m);
            selected = nb;
            msg = "Added " + m->name;
        }
    }
    else if (description.startsWith ("file:"))
    {
        const juce::File f (description.fromFirstOccurrenceOf ("file:", false, false));
        auto slot = slotHintFor (f);
        if (slot.isEmpty() || ! vfx::categoryAcceptsFile (slot, f))
            slot = defaultSlotFor (f);
        const auto type = vfx::typeForFileInCategory (slot, f);
        if (! f.existsAsFile() || type.isEmpty())
            msg = "Susurrus can't load " + f.getFileName();
        else if (auto nb = proc.chain.addBlock (type, index))
        {
            selected = nb;
            loadFileIntoBlock (nb, f);
            msg = "Added a " + vfx::getCategoryLabel (slot) + " block: " + f.getFileNameWithoutExtension();
        }
    }
    if (msg.isNotEmpty())
        panel.showNote (msg);
    return msg;
}

// ---------------------------------------------------------------------------
// A/B
// ---------------------------------------------------------------------------
void VibeFXEditor::beginModelChange (const vfx::BlockPtr& target)
{
    if (abSwitching || target == nullptr)
        return;
    if (ab.block.lock() != target)
    {
        ab = {};
        ab.block = target;
        ab.a = target->toValueTree();
        ab.nameA = displayNameFor (*target);
    }
    // same block: A stays what the slot had before you started; the new pick becomes B
    ab.onB = true;
    ab.b = {};
    ab.nameB = {};
    ab.countB = 0;
}

void VibeFXEditor::endModelChange (const vfx::BlockPtr& replacement)
{
    // beginModelChange made the pair for this slot; follow the block if it was swapped for another type
    if (! abSwitching && replacement != nullptr && ab.a.isValid())
        ab.block = replacement;
}

bool VibeFXEditor::hasAbFor (const vfx::Block* b) const
{
    const auto blk = ab.block.lock();
    return b != nullptr && blk.get() == b && ab.a.isValid();
}

vfx::BlockPtr VibeFXEditor::restoreBlockState (vfx::BlockPtr b, const juce::ValueTree& state)
{
    const auto type = state.getProperty ("type").toString();
    const bool bypass = b->bypassed.load(); // A/B compares models, not bypass
    if (type.isNotEmpty() && type != b->typeId)
    {
        const int idx = proc.chain.indexOf (b.get());
        auto nb = proc.chain.replaceBlock (idx, type);
        if (nb == nullptr)
            return b;
        if (selected == b) selected = nb;
        b = nb;
    }
    if (! state.hasProperty ("model"))
        b->modelName = {};
    const auto path = b->restoreFromValueTree (state);
    b->bypassed = bypass;
    if (b->acceptsFiles())
    {
        if (path.isEmpty())
        {
            if (b->getStateFile() != juce::File())
            {
                b->clearFile();
                b->setRequestedFile ({});
            }
        }
        else if (juce::File (path) != b->getLoadedFile())
        {
            if (juce::File (path).existsAsFile())
                loadFileIntoBlock (b, juce::File (path));
            else
                panel.showNote ("File not found: " + path);
        }
    }
    return b;
}

void VibeFXEditor::abSelect (bool wantB)
{
    auto blk = ab.block.lock();
    if (blk == nullptr || ! ab.a.isValid() || wantB == ab.onB)
        return;
    // remember the side we leave (its params may have been tweaked meanwhile)
    if (ab.onB) { ab.b = blk->toValueTree(); ab.nameB = displayNameFor (*blk); }
    else        { ab.a = blk->toValueTree(); ab.nameA = displayNameFor (*blk); }
    const auto target = wantB ? ab.b : ab.a;
    if (! target.isValid())
        return;
    {
        const juce::ScopedValueSetter<bool> svs (abSwitching, true);
        blk = restoreBlockState (blk, target);
    }
    ab.block = blk;
    ab.onB = wantB;
    if (selected == blk)
    {
        panel.setBlock (selected);
        browser.setBlock (selected.get());
    }
    refreshTiles();
    if (blk->bypassed.load())
        panel.showNote ("The block is bypassed - switch it on to hear A/B.");
}

void VibeFXEditor::abClear()
{
    ab = {};
    panel.refreshAb();
}

void VibeFXEditor::abMatchLevel()
{
    auto blk = ab.block.lock();
    if (blk == nullptr || ! ab.onB || ab.countA <= 10 || ab.countB <= 10)
        return;
    auto* prm = blk->findParam ("level");
    if (prm == nullptr) prm = blk->findParam ("output");
    if (prm == nullptr)
        return;
    const float diff = ab.levelA - ab.levelB;
    const float before = prm->get();
    prm->set (before + diff);
    ab.countB = 0; // measure again
    panel.showNote ("B trimmed by " + juce::String (prm->get() - before, 1) + " dB (" + prm->name + ")"
                    + (std::abs (prm->get() - before - diff) > 0.05f ? " - limited by the knob's range" : ""));
    panel.setBlock (selected);
}

juce::PopupMenu VibeFXEditor::buildTypeMenu (int idOffset, const juce::String& header) const
{
    juce::PopupMenu menu;
    if (header.isNotEmpty())
        menu.addSectionHeader (header);
    const auto& types = vfx::getBlockTypes();
    for (auto& cat : vfx::getCategories())
    {
        juce::PopupMenu sub;
        int count = 0, onlyId = 0;
        for (int i = 0; i < (int) types.size(); ++i)
            if (types[(size_t) i].category == cat && types[(size_t) i].listed)
            {
                sub.addItem (idOffset + i + 1, types[(size_t) i].displayName);
                onlyId = idOffset + i + 1;
                ++count;
            }
        if (count == 1)
            menu.addItem (onlyId, vfx::getCategoryLabel (cat));
        else if (count > 1)
            menu.addSubMenu (vfx::getCategoryLabel (cat), sub);
    }
    return menu;
}

void VibeFXEditor::showAddMenu (int insertIndex)
{
    auto menu = buildTypeMenu (0, "Add block");
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&strip),
                        [this, insertIndex] (int result)
                        {
                            if (result <= 0)
                                return;
                            if (auto b = proc.chain.addBlock (vfx::getBlockTypes()[(size_t) result - 1].typeId, insertIndex))
                                selected = b;
                        });
}

void VibeFXEditor::showTileMenu (BlockTile& tile)
{
    auto block = tile.block;
    juce::PopupMenu menu;
    menu.addSectionHeader (block->name);
    menu.addItem (1, block->bypassed.load() ? "Enable" : "Bypass");
    menu.addSubMenu ("Replace with", buildTypeMenu (1000));
    menu.addItem (2, "Duplicate");
    menu.addSeparator();
    menu.addSubMenu ("Insert before", buildTypeMenu (2000));
    menu.addSubMenu ("Insert after", buildTypeMenu (3000));
    menu.addSeparator();
    menu.addItem (5, "MIDI learn: on / off (move a pedal / button)");
    menu.addSeparator();
    menu.addItem (4, "Delete");

    menu.showMenuAsync (juce::PopupMenu::Options(), [this, block] (int result)
    {
        const int idx = proc.chain.indexOf (block.get());
        if (idx < 0 || result <= 0)
            return;
        const auto& types = vfx::getBlockTypes();
        auto typeFor = [&types] (int id) { return types[(size_t) (id % 1000) - 1].typeId; };

        if (result == 1)
        {
            toggleBypass (block);
        }
        else if (result == 2)
        {
            if (auto nb = proc.chain.duplicateBlock (idx)) selected = nb;
        }
        else if (result == 4)
        {
            proc.chain.removeBlock (idx);
        }
        else if (result == 5)
        {
            proc.startMidiLearn (VibeFXProcessor::MidiLearn::bypassCC, idx);
            panel.showNote ("MIDI learn: move a control on your MIDI device to switch \"" + block->name + "\" on / off");
        }
        else if (result > 1000 && result < 2000)
        {
            if (auto nb = proc.chain.replaceBlock (idx, typeFor (result))) selected = nb;
        }
        else if (result > 2000 && result < 3000)
        {
            if (auto nb = proc.chain.addBlock (typeFor (result), idx)) selected = nb;
        }
        else if (result > 3000)
        {
            if (auto nb = proc.chain.addBlock (typeFor (result), idx + 1)) selected = nb;
        }
    });
}

bool VibeFXEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (typeForExtension (juce::File (f)).isNotEmpty())
            return true;
    return false;
}

void VibeFXEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        loadFileSmart (juce::File (f));
}

void VibeFXEditor::timerCallback()
{
    const float in = proc.inputPeak.load(), out = proc.outputPeak.load();
    if (std::abs (in - inMeter) > 0.001f || std::abs (out - outMeter) > 0.001f)
    {
        inMeter = in;
        outMeter = out;
        repaint (inMeterArea.getSmallestIntegerContainer().expanded (2));
        repaint (outMeterArea.getSmallestIntegerContainer().expanded (2));
    }

    // scene / MIDI / undo changed the knobs behind our back: the tiles and panel follow
    if (const int v = proc.stateVersion.load(); v != seenStateVersion)
    {
        seenStateVersion = v;
        rebuild();
        updateSceneButtons();
    }
    if (const int m = proc.midiActivity.load(); m != seenMidiActivity)
    {
        seenMidiActivity = m;
        midiFlashUntil = juce::Time::getMillisecondCounter() + 250;
        midiLight.setColour (juce::Label::textColourId, Colours::good.brighter (0.3f));
        midiLight.setTooltip ("Last: " + proc.lastMidiText);
    }
    else if (midiFlashUntil != 0 && juce::Time::getMillisecondCounter() > midiFlashUntil)
    {
        midiFlashUntil = 0;
        midiLight.setColour (juce::Label::textColourId, Colours::onDark.withAlpha (0.45f));
    }

    panel.syncControls();
    panel.tick (in, out);
    if (++statusTick % 10 == 0)
    {
        panel.refreshStatus();
        updatePresetDisplay();
        updateSceneButtons();
    }
    if (statusTick % 8 == 0)
        trackUndo();
    if (statusTick % 4 == 0) // bypass changed by a preset, A/B or the host: tiles and the On button follow
    {
        for (auto* t : strip.tiles)
            t->syncState();
        panel.refreshBypass();
    }

    // A/B: smoothed output level of each side while you play (silence ignored)
    if (auto blk = ab.block.lock(); blk != nullptr && ab.a.isValid())
    {
        const float db = juce::Decibels::gainToDecibels (out, -100.0f);
        if (! blk->bypassed.load() && db > -45.0f)
        {
            float& lvl = ab.onB ? ab.levelB : ab.levelA;
            int& n = ab.onB ? ab.countB : ab.countA;
            lvl = n == 0 ? db : lvl * 0.97f + db * 0.03f;
            ++n;
        }
        if (statusTick % 5 == 0)
            panel.refreshAb();
    }
    else if (ab.a.isValid() && statusTick % 5 == 0)
    {
        ab = {}; // the block is gone (preset load, deleted)
        panel.refreshAb();
    }

    const bool host = proc.tempoFromHost.load();
    if (host != hostBpmLabel.isVisible())
    {
        hostBpmLabel.setVisible (host);
        bpmSlider.setVisible (! host);
        bpmLabel.setText (host ? "DAW" : "TEMPO", juce::dontSendNotification);
    }
    if (host)
    {
        const auto txt = juce::String (proc.currentBpm.load(), 1) + " BPM" + (proc.hostPlaying.load() ? "  >" : "");
        if (txt != hostBpmLabel.getText())
            hostBpmLabel.setText (txt, juce::dontSendNotification);
    }
}

void VibeFXEditor::drawMeter (juce::Graphics& g, juce::Rectangle<float> r, float level, const juce::String&)
{
    g.setColour (Colours::field);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    const float db = juce::Decibels::gainToDecibels (level, -60.0f);
    const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    if (frac > 0.0f)
    {
        g.setColour (db > -1.0f ? juce::Colour (0xffd8644f) : db > -9.0f ? Colours::warn : Colours::good);
        g.fillRoundedRectangle (r.withWidth (juce::jmax (r.getHeight(), r.getWidth() * frac)), r.getHeight() * 0.5f);
    }
}

// Logo ("whisper"): a leaf, the word "Susurrus", and three fading arcs after it - a rustle.
// Fits the header's left slot (x 12..172, see resized()). Built once (needs the font for the
// word's width); painted into the cached background.
void VibeFXEditor::buildLogo()
{
    constexpr float cy = 32.0f; // header centre line

    // leaf: stem end bottom-left, tip top-right, a vein cut through it in the header colour
    const juce::Point<float> base (13.0f, cy + 12.0f), tip (31.0f, cy - 13.0f);
    logoLeaf.clear();
    logoLeaf.startNewSubPath (base);
    logoLeaf.quadraticTo (13.0f, cy - 9.0f, tip.x, tip.y);
    logoLeaf.quadraticTo (33.0f, cy + 8.0f, base.x, base.y);
    logoLeaf.closeSubPath();
    juce::Path vein;
    vein.startNewSubPath (base.x + 1.0f, base.y - 1.5f);
    vein.quadraticTo (21.0f, cy, tip.x - 2.5f, tip.y + 3.0f);
    logoVein.clear();
    juce::PathStrokeType (1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (logoVein, vein);

    // three arcs after the word, each a little taller and further out
    logoTextX = 37.0f;
    const float x0 = logoTextX + uiTextWidth (uiFont (24.0f, Weight::extraBold), "Susurrus") + 5.0f;
    for (int i = 0; i < 3; ++i)
    {
        const float x = x0 + 4.5f * (float) i, h = 5.0f + 4.0f * (float) i, bulge = 4.0f + 2.5f * (float) i;
        juce::Path arc;
        arc.startNewSubPath (x, cy - h);
        arc.quadraticTo (x + bulge * 2.0f, cy, x, cy + h);
        logoWaves[i].clear();
        juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (logoWaves[i], arc);
    }
}

void VibeFXEditor::paint (juce::Graphics& g)
{
    // ground, header and logo change only with the size: rendered once into an image
    const float dpi = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int pw = juce::jmax (1, juce::roundToInt ((float) getWidth() * dpi)), ph = juce::jmax (1, juce::roundToInt ((float) getHeight() * dpi));
    if (! background.isValid() || background.getWidth() != pw || background.getHeight() != ph || backgroundDpi != dpi)
    {
        backgroundDpi = dpi;
        background = juce::Image (juce::Image::RGB, pw, ph, true);
        juce::Graphics bg (background);
        bg.addTransform (juce::AffineTransform::scale (dpi));
        bg.fillAll (Colours::bg);
        vfx::ui::ornaments::fillDamask (bg, getLocalBounds(), Colours::bg); // tone-on-tone vines and flowers
        depth::texture (bg, getLocalBounds().toFloat(), 0.0f, 1.0f);
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            bg.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, c.x, c.y + 60.0f,
                                                      juce::Colours::black.withAlpha (0.45f), 0.0f, 0.0f, true));
            bg.fillAll();
        }
        {
            // ivy climbing the ground from the bottom corners, mostly behind the panels
            const auto inks = vfx::ui::ornaments::uiInks().withAlpha (0.6f);
            const float W = (float) getWidth(), H = (float) getHeight();
            vfx::ui::ornaments::branch (bg, { 2.0f, H + 4.0f }, -1.35f, H * 0.55f, 0.9f, inks, 41);
            vfx::ui::ornaments::branch (bg, { W - 2.0f, H + 4.0f }, -1.8f, H * 0.5f, 0.9f, inks, 53);
        }
        for (auto* c : { (juce::Component*) &panel, (juce::Component*) &browser })
            if (c->isVisible())
                depth::dropShadow (bg, c->getBounds().toFloat(), 12.0f, 14, 0.5f);
        depth::dropShadow (bg, stripViewport.getBounds().toFloat().withTrimmedBottom (10.0f), 12.0f, 12, 0.55f);

        // header: the panel surface (grain under a dark veil), a hairline and a soft shadow
        const auto header = getLocalBounds().removeFromTop (64).toFloat();
        depth::surface (bg, header, 0.0f, Colours::panel, 0.2f);
        vfx::ui::ornaments::fillDamask (bg, header.toNearestInt(), Colours::panel); // tone-on-tone vines and flowers
        bg.setColour (Colours::outline);
        bg.fillRect (0.0f, header.getBottom() - 1.0f, header.getWidth(), 1.0f);
        bg.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.4f), 0, header.getBottom(),
                                                  juce::Colours::transparentBlack, 0, header.getBottom() + 10.0f, false));
        bg.fillRect (0.0f, header.getBottom(), header.getWidth(), 10.0f);

        // logo
        bg.setColour (Colours::vine);
        bg.fillPath (logoLeaf);
        bg.setColour (Colours::panel);
        bg.fillPath (logoVein);
        bg.setColour (Colours::accent);
        bg.setFont (uiFont (24.0f, Weight::extraBold));
        bg.drawText ("Susurrus", juce::Rectangle<float> (logoTextX, 14.0f, 160.0f, 36.0f), juce::Justification::centredLeft);
        const float waveAlpha[] = { 1.0f, 0.7f, 0.4f };
        for (int i = 0; i < 3; ++i)
        {
            bg.setColour (Colours::vine.withAlpha (waveAlpha[i]));
            bg.fillPath (logoWaves[i]);
        }
    }
    g.drawImageTransformed (background, juce::AffineTransform::scale (1.0f / dpi));

    drawMeter (g, inMeterArea, inMeter, "IN");
    drawMeter (g, outMeterArea, outMeter, "OUT");
}

void VibeFXEditor::resized()
{
    auto r = getLocalBounds();
    background = {}; // ground, shadows and header are re-rendered for the new layout
    auto header = r.removeFromTop (64).reduced (12, 10);
    header.removeFromLeft (160); // logo: leaf + word + arcs (x 12..157), then a gap before INPUT

    auto inArea = header.removeFromLeft (188);
    inputLabel.setBounds (inArea.removeFromLeft (48));
    inputKnob.setBounds (inArea.removeFromLeft (104));
    inMeterArea = inArea.reduced (4, 19).toFloat();

    // GATE and TRANSPOSE: caption above the control, like the amp-sim headers
    auto stacked = [] (juce::Rectangle<int> area, juce::Label& label)
    {
        label.setBounds (area.removeFromTop (14));
        return area.withTrimmedTop (2).withHeight (juce::jmin (24, area.getHeight()));
    };
    header.removeFromLeft (8);
    {
        auto gate = stacked (header.removeFromLeft (118), gateLabel);
        gateSwitch.setBounds (gate.removeFromLeft (32).withSizeKeepingCentre (32, 18));
        gate.removeFromLeft (6);
        gateSlider.setBounds (gate);
    }
    header.removeFromLeft (10);
    transposeSlider.setBounds (stacked (header.removeFromLeft (84), transposeLabel));
    header.removeFromLeft (8);
    // tempo: the bar says "BPM" itself, so no caption (the room goes to the preset box)
    bpmLabel.setBounds ({});
    bpmSlider.setBounds (header.removeFromLeft (92).reduced (0, 9));
    hostBpmLabel.setBounds (bpmSlider.getBounds());
    header.removeFromLeft (8);
    tunerButton.setBounds (header.removeFromLeft (62).reduced (0, 8));
    header.removeFromLeft (10);

    auto outArea = header.removeFromRight (206);
    outputLabel.setBounds (outArea.removeFromLeft (56));
    outputKnob.setBounds (outArea.removeFromLeft (104));
    outMeterArea = outArea.reduced (4, 19).toFloat();

    // presets: small Save / Save as / New / menu links above the list, arrows either side of it
    header.removeFromRight (10);
    {
        auto area = header.removeFromRight (juce::jlimit (0, 330, header.getWidth()));
        auto links = area.removeFromTop (17);
        menuButton.setBounds (links.removeFromRight (20));
        links.removeFromRight (4);
        for (auto* b : { &newButton, &saveAsButton, &saveButton })
        {
            const int w = b == &saveAsButton ? 58 : 42;
            b->setBounds (links.removeFromRight (w));
            links.removeFromRight (2);
        }
        auto row = area.withTrimmedTop (3).withHeight (juce::jmin (26, area.getHeight() - 3));
        prevPresetButton.setBounds (row.removeFromLeft (20));
        nextPresetButton.setBounds (row.removeFromRight (20));
        presetBox.setBounds (row.reduced (2, 0));
    }

    r.reduce (12, 0);
    stripViewport.setBounds (r.removeFromTop (tileH + stripPad * 2 + 10));
    strip.setSize (juce::jmax (strip.getWidth(), stripViewport.getWidth()), stripViewport.getHeight() - 10);
    strip.updateSize(); // layout only: tiles are rebuilt when the chain changes, never here (a tile may be mid-click)

    {
        // bottom bar: live tuner (left), scenes (middle), MIDI light (right)
        auto bar = r.removeFromBottom (32).withTrimmedBottom (4).withTrimmedTop (4);
        liveTuner.setBounds (bar.withWidth (240).withTrimmedLeft (6));
        midiLight.setBounds (bar.removeFromRight (60));
        const int bw = 26, gap = 4, n = sceneButtons.size();
        auto scenesArea = bar.withSizeKeepingCentre (n * (bw + gap) + 50, bar.getHeight());
        sceneLabel.setBounds (scenesArea.removeFromLeft (46));
        scenesArea.removeFromLeft (4);
        for (auto* b : sceneButtons)
        {
            b->setBounds (scenesArea.removeFromLeft (bw));
            scenesArea.removeFromLeft (gap);
        }
    }
    browser.setVisible (browser.wanted);
    if (browser.wanted)
        browser.setBounds (r.removeFromRight (390));
    r.removeFromRight (12);
    panel.setBounds (r);
    tuner.setBounds (r);
}
