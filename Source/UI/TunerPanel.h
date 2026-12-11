#pragma once

#include "../PluginProcessor.h"
#include "LookAndFeel.h"
#include "../Dsp/PitchDetector.h"

namespace vfx::ui
{

// Reads the processor's tuner ring and tracks the played pitch (median of the last readings,
// holds ~0.5 s after the note stops). Call update() from a ~25-30 Hz timer.
struct PitchTracker
{
    float update (VibeFXProcessor& proc);
    float freq = 0.0f; // 0 = no pitch
    PitchDetector detector;

private:
    std::vector<float> frame;
    std::array<float, 5> history {};
    int historyPos = 0, silentFrames = 100;
};

// note + cents for a frequency (chromatic)
struct NoteReading
{
    bool hasPitch = false;
    int midi = 0;
    float cents = 0.0f;
    static NoteReading of (float freq, float a4);
    static juce::String name (int midi);
};

// "Live tuner": a slim always-on strip (note + a row of dots with a moving marker) at the bottom
// of the window while you play. Click it to open the full tuner.
class LiveTunerBar : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit LiveTunerBar (VibeFXProcessor& p);
    void setRunning (bool shouldRun);
    std::function<void()> onClick;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }

private:
    void timerCallback() override;
    VibeFXProcessor& proc;
    PitchTracker tracker;
    float shownCents = 0.0f;
};

// Guitar / bass tuner shown over the inspector as a stompbox tuner standing on the rug:
// copper enclosure with painted vines, a glass window with an LED needle matrix and the note,
// a footswitch that mutes the output. Settings (A4, cents / Hz) sit on a strip below.
class TunerPanel : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit TunerPanel (VibeFXProcessor& p);
    ~TunerPanel() override;

    void setOpen (bool shouldBeOpen);
    bool isLive() const { return liveButton.getToggleState(); }
    std::function<void (bool)> onLiveChanged; // Live tuner switched on / off
    bool isOpen() const { return isVisible(); }
    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void close();
    void setMuted (bool shouldMute);
    void renderBackground (float dpi);


    struct IconButton : juce::Button
    {
        IconButton() : juce::Button ({}) {}
        std::function<void (juce::Graphics&, juce::Rectangle<float>, bool on, bool over)> draw;
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            if (draw) draw (g, getLocalBounds().toFloat(), getToggleState(), over);
        }
    };

    VibeFXProcessor& proc;
    PitchTracker tracker;

    juce::Slider refSlider;
    juce::Label refLabel { {}, "A4" };
    IconButton closeButton;
    juce::TextButton centsButton { "Cents" }, hzButton { "Hz" };
    juce::ToggleButton liveButton { "Live tuner" };

    // layout (resized) and the cached rug + enclosure art
    juce::Rectangle<float> pedal, window, footswitch, muteLed, strip;
    juce::Image background;
    float backgroundDpi = 0.0f;
    bool muted = true;
    float press = 0.0f, pressTarget = 0.0f; // footswitch travel 0..1 (animated)
    float ledLevel = 1.0f;                  // mute LED brightness, fades to `muted`
    void drawFootswitch (juce::Graphics&) const;

    float freq = 0.0f, shownCents = 0.0f;
};

} // namespace vfx::ui
