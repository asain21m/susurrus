#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../Blocks/Block.h"

#include <optional>

// Pedal faces: blocks are shown as illustrated pedals - recognisable enclosure, colour and control
// layout, drawn as clean vector art with soft gradients, metal parts and light paint wear.
// A face is data (FaceSpec) in base units (1 unit ~ 0.5 mm), drawn with juce::Path at any scale.
namespace vfx::ui
{

// One switch / button position: a label plus the parameter values it sets.
struct LeverPosition
{
    juce::String label;
    std::vector<std::pair<juce::String, float>> values;
};

enum class KnobStyle { boss, black, chicken, metal, cream, mini, skirt };
enum class Finish { paint, metal, gold, textured };

struct FKnob
{
    juce::String param, label;
    float x = 0, y = 0, r = 12;
    KnobStyle style = KnobStyle::black;
    bool ticks = true, inverted = false, labelAbove = false;
    // optional: the label follows a choice param (multi-mode units: what A / B / C do in this mode);
    // "-" = the knob does nothing in that mode (drawn as a dimmed dash)
    juce::String labelParam;
    juce::StringArray labelsByChoice;
};

struct FSwitch   // mini toggle: one position per label, bat leans towards the active one
{
    juce::String label;
    float x = 0, y = 0;
    std::vector<LeverPosition> positions;
};

struct FButtons  // row of push buttons with LEDs, one is active
{
    juce::String label;
    float x = 0, y = 0, spacing = 22;
    std::vector<LeverPosition> positions;
};

struct FFader
{
    juce::String param, label;
    float x = 0, y = 0, length = 90;
};

struct FStomp { float x = 0, y = 0, r = 13; juce::String label; bool bypass = true; juce::String param; }; // param: toggles it instead of bypass
struct FLed   { float x = 0, y = 0; juce::Colour colour { 0xfff0442b }; bool bypass = true; juce::String param; }; // param: lit while the toggle is on

struct FText
{
    juce::String text;
    float x = 0, y = 0, size = 8;
    juce::Colour colour;
    bool heavy = true, shadow = false, left = false;
    float maxWidth = 0; // 0 = no limit
};

struct FScreen
{
    juce::Rectangle<float> r;
    juce::String text, param; // param: show that parameter's value (choices) instead of text
    juce::Colour glow { 0xfff3b33d };
};

struct FPanel
{
    juce::Rectangle<float> r;
    juce::Colour colour;
    float corner = 5;
    bool inset = true;
};

struct FaceSpec
{
    float width = 150, height = 262, corner = 12;
    juce::Colour body, ink;
    Finish finish = Finish::paint;
    bool jacks = true;
    std::vector<FPanel> panels;
    std::vector<juce::Rectangle<float>> plates;   // Boss-style footplates (rubber pad + bypass)
    std::vector<FKnob> knobs;
    std::vector<FSwitch> switches;
    std::vector<FButtons> buttons;
    std::vector<FFader> faders;
    std::vector<FStomp> stomps;
    std::vector<FLed> leds;
    std::vector<FText> texts;
    std::vector<FScreen> screens;
    juce::String key; // seeds the paint wear

    // builder helpers
    FKnob& knob (juce::String param, juce::String label, float x, float y, float r, KnobStyle s = KnobStyle::black);
    void knobRow (float y, float r, KnobStyle s, std::vector<std::pair<juce::String, juce::String>> params,
                  float x0 = -1, float x1 = -1);
    FSwitch& toggle (juce::String label, float x, float y, std::vector<LeverPosition> positions);
    FStomp& stomp (float x, float y, float r = 13, juce::String label = {});
    FLed& led (float x, float y, juce::Colour c = juce::Colour (0xfff0442b));
    FText& text (juce::String t, float x, float y, float size, juce::Colour c, bool heavy = true);
    FText& title (juce::String t, float x, float y, float size, float maxWidth = 0);
    // small labels around a selector knob (one per choice, over its 300 degree sweep)
    void dialLabels (const FKnob& k, const juce::StringArray& labels, float size = 6.0f, float gap = 13.0f);
};

// Common enclosures (positions in base units).
FaceSpec bossCompact (juce::Colour body, juce::Colour ink, const juce::String& title,
                      std::vector<std::pair<juce::String, juce::String>> knobs);
FaceSpec bossTwin (juce::Colour body, juce::Colour ink, const juce::String& title, juce::Colour panel,
                   std::vector<std::pair<juce::String, juce::String>> top,
                   std::vector<std::pair<juce::String, juce::String>> bottom);
FaceSpec box (float w, float h, juce::Colour body, juce::Colour ink, float corner = 9);

// Switch positions for a choice parameter (one per choice) / a toggle.
std::vector<LeverPosition> choicePositions (const juce::String& param, const juce::StringArray& labels);
std::vector<LeverPosition> togglePositions (const juce::String& param, const juce::String& off, const juce::String& on);

// The face of a block: the pedal's own face, a generated one for other stock blocks,
// nothing for capture / IR blocks.
std::optional<FaceSpec> faceFor (const vfx::Block& block);

// Normalised 0..1 position of a parameter (skew + step aware) and back.
float paramToNorm (const vfx::BlockParam& p);
float normToParam (const vfx::BlockParam& p, float norm);
juce::String formatParam (const vfx::BlockParam& p);

void paintFaceArt (juce::Graphics& g, const FaceSpec& spec);                        // static parts
void paintFaceLive (juce::Graphics& g, const FaceSpec& spec, const vfx::Block& block, bool labels); // moving parts + text
void paintFaceIcon (juce::Graphics& g, const FaceSpec& spec, const vfx::Block& block, juce::Rectangle<float> area);


// ---------------------------------------------------------------------------
// Inspector view: the pedal on a stage; knobs, switches, buttons, faders and footswitches are live.
class PedalFaceView : public juce::Component, private juce::Timer
{
public:
    PedalFaceView();
    ~PedalFaceView() override;

    void setBlock (vfx::BlockPtr b, FaceSpec spec);
    // Amp / cab / capture blocks: the same stage with a drawn picture of the gear, no live controls.
    using GearPainter = std::function<void (juce::Graphics&, juce::Rectangle<float>, const vfx::Block&)>;
    // Live knobs on the gear picture (e.g. the amp's panel): where they land for a given area.
    struct GearKnob { juce::String param; juce::Point<float> centre; float radius; };
    using GearKnobs = std::function<std::vector<GearKnob> (juce::Rectangle<float>)>;
    static constexpr const char* powerSpot = "__power"; // a GearKnob with this param is the gear's on / off switch
    void setGear (vfx::BlockPtr b, GearPainter painter, GearKnobs knobs = {});
    std::function<void()> onBypassChanged, onParamChanged;
    // dev checks: where each live knob sits (component coordinates) and its param
    struct DevControl { juce::String param; juce::Point<float> pos; };
    std::vector<DevControl> devControls() const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct Hit { enum Kind { none, knob, toggle, button, fader, stomp } kind = none; int index = -1, sub = -1; };

    void timerCallback() override;
    juce::AffineTransform faceTransform() const;
    juce::Point<float> toFace (juce::Point<float> p) const;
    Hit hitTest (juce::Point<float> facePos) const;
    juce::Rectangle<float> gearArea() const;
    int gearKnobAt (juce::Point<float> p) const;
    bool gearPowerAt (juce::Point<float> p) const;
    vfx::BlockParam* gearParam (int index) const;
    vfx::BlockParam* controlParam (const Hit& h) const;
    float controlNorm (const Hit& h) const;
    void setControlNorm (const Hit& h, float norm);
    void applyPosition (const LeverPosition& pos);
    float snapshot() const;
    void changed();

    vfx::BlockPtr block;
    FaceSpec spec;
    GearPainter gear;
    GearKnobs gearKnobs;
    int gearHover = -1, gearDrag = -1;
    juce::Image art, stage;
    bool stageIsWall = false;
    float artScale = 0;
    Hit hover, drag;
    float dragStartNorm = 0;
    float lastSnapshot = 0;

    // footswitch press: the switch / footplate dips while held, a ring and the LED flash after a
    // toggle. Runs the timer at 60 Hz only while something moves.
    int pressStomp = -1, animStomp = -1;   // Hit::stomp index (plates first, then stomps)
    float pressAmt = 0, flash = 0;
    bool flashOn = true;                    // the toggle switched the block / control on
    void animate();
    void paintStompFeedback (juce::Graphics&) const; // in face coordinates
};

} // namespace vfx::ui
