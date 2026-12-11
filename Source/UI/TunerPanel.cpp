#include "TunerPanel.h"
#include "Carpet.h"
#include "Ornaments.h"

namespace vfx::ui
{

namespace
{
// enclosure: the interface's copper / brown family
const juce::Colour bodyTop    { 0xff7a4b33 };
const juce::Colour bodyBottom { 0xff55331f };
const juce::Colour bodyInk    { 0xfff3e4cc };
const juce::Colour glass      { 0xff140d09 };
const juce::Colour ledGreen   { 0xff7fe0a0 };
const juce::Colour ledAmber   { 0xffffb85c };
const juce::Colour ledRed     { 0xffff6a4a };

constexpr int ledCols = 19, ledRows = 6; // needle matrix: centre column = in tune

} // namespace

TunerPanel::TunerPanel (VibeFXProcessor& p) : proc (p)
{
    setOpaque (false);
    auto* settings = proc.appProperties.getUserSettings();

    refSlider.setSliderStyle (juce::Slider::IncDecButtons);
    refSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 52, 26);
    refSlider.setIncDecButtonsMode (juce::Slider::incDecButtonsDraggable_Vertical);
    refSlider.setRange (430.0, 450.0, 0.5);
    refSlider.setNumDecimalPlacesToDisplay (1);
    refSlider.setValue (settings->getDoubleValue ("tunerA4", 440.0), juce::dontSendNotification);
    refSlider.setDoubleClickReturnValue (true, 440.0);
    refSlider.setTooltip ("Reference pitch for A4 (Hz)");
    refSlider.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    refSlider.setColour (juce::Slider::textBoxBackgroundColourId, Colours::field);
    refSlider.setColour (juce::Slider::textBoxOutlineColourId, Colours::outline);
    refSlider.onValueChange = [this]
    {
        proc.appProperties.getUserSettings()->setValue ("tunerA4", refSlider.getValue());
        repaint();
    };
    refLabel.setColour (juce::Label::textColourId, Colours::caption);
    refLabel.setFont (uiFont (12.0f, Weight::semiBold));
    refLabel.setJustificationType (juce::Justification::centredRight);

    closeButton.setTooltip ("Close the tuner");
    closeButton.draw = [] (juce::Graphics& g, juce::Rectangle<float> r, bool, bool over)
    {
        g.setColour (over ? Colours::panelHi : Colours::field);
        g.fillEllipse (r.reduced (1.0f));
        g.setColour (Colours::outline);
        g.drawEllipse (r.reduced (1.5f), 1.0f);
        const auto c = r.reduced (r.getWidth() * 0.34f);
        g.setColour (over ? Colours::text : Colours::caption);
        g.drawLine ({ c.getTopLeft(), c.getBottomRight() }, 1.6f);
        g.drawLine ({ c.getBottomLeft(), c.getTopRight() }, 1.6f);
    };
    closeButton.onClick = [this] { close(); };

    const bool hz = settings->getBoolValue ("tunerHz", false);
    for (auto* b : { &centsButton, &hzButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (0x7a11);
        b->setColour (juce::TextButton::buttonColourId, Colours::field);
        b->setColour (juce::TextButton::buttonOnColourId, Colours::panelHi);
        b->setColour (juce::TextButton::textColourOffId, Colours::textDim);
        b->setColour (juce::TextButton::textColourOnId, Colours::text);
        b->onClick = [this]
        {
            proc.appProperties.getUserSettings()->setValue ("tunerHz", hzButton.getToggleState());
            repaint();
        };
    }
    centsButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    hzButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    (hz ? hzButton : centsButton).setToggleState (true, juce::dontSendNotification);

    liveButton.setToggleState (settings->getBoolValue ("tunerLive", false), juce::dontSendNotification);
    liveButton.setTooltip ("Keep a small tuner at the bottom of the window while you play");
    liveButton.setColour (juce::ToggleButton::textColourId, Colours::caption);
    liveButton.onClick = [this]
    {
        proc.appProperties.getUserSettings()->setValue ("tunerLive", isLive());
        proc.tunerActive = isVisible() || isLive();
        if (onLiveChanged) onLiveChanged (isLive());
    };

    muted = settings->getBoolValue ("tunerMute", true);
    ledLevel = muted ? 1.0f : 0.0f;

    for (auto* c : std::initializer_list<juce::Component*> { &refSlider, &refLabel, &closeButton, &centsButton, &hzButton, &liveButton })
        addAndMakeVisible (c);
    setVisible (false);
}

TunerPanel::~TunerPanel()
{
    proc.tunerActive = false;
    proc.tunerMute = false; // editor closed: never leave the output muted
    proc.appProperties.saveIfNeeded();
}

void TunerPanel::setOpen (bool shouldBeOpen)
{
    setVisible (shouldBeOpen);
    proc.tunerMute = shouldBeOpen && muted;
    proc.tunerActive = shouldBeOpen || isLive();
    if (shouldBeOpen)
    {
        toFront (false);
        startTimerHz (30);
    }
    else
    {
        stopTimer();
        proc.appProperties.saveIfNeeded();
    }
    freq = 0.0f;
    tracker.freq = 0.0f;
    repaint();
}

void TunerPanel::close()
{
    setOpen (false);
    if (onClose) onClose();
}

void TunerPanel::setMuted (bool shouldMute)
{
    muted = shouldMute;
    proc.tunerMute = isVisible() && muted;
    proc.appProperties.getUserSettings()->setValue ("tunerMute", muted);
    repaint();
}

void TunerPanel::mouseDown (const juce::MouseEvent& e)
{
    if (footswitch.expanded (6.0f).contains (e.position)) // stomp: mute / unmute the output
    {
        press = pressTarget = 1.0f; // goes down at once, springs back on release
        setMuted (! muted);
    }
}

void TunerPanel::mouseUp (const juce::MouseEvent&)
{
    pressTarget = 0.0f;
}

void TunerPanel::mouseMove (const juce::MouseEvent& e)
{
    const bool over = footswitch.expanded (6.0f).contains (e.position);
    setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    setTooltip (over ? juce::String ("Footswitch: mute / unmute the output while tuning") : juce::String());
}

void TunerPanel::timerCallback()
{
    static const float demoHz = juce::SystemStats::getEnvironmentVariable ("VIBEFX_TUNER_DEMO", {}).getFloatValue();
    freq = demoHz > 0.0f ? demoHz : tracker.update (proc);
    press += (pressTarget - press) * 0.4f;
    ledLevel += ((muted ? 1.0f : 0.0f) - ledLevel) * 0.35f;
    repaint (window.getSmallestIntegerContainer().expanded (2));
    repaint (muteLed.getSmallestIntegerContainer().expanded (8));
    repaint (footswitch.getSmallestIntegerContainer().expanded ((int) (footswitch.getWidth() * 0.2f) + 4));
}

void TunerPanel::resized()
{
    background = {};
    auto area = getLocalBounds().toFloat();

    // settings strip along the bottom of the rug
    strip = area.removeFromBottom (52.0f).reduced (14.0f, 8.0f);
    auto row = strip.toNearestInt().reduced (8, 3);
    centsButton.setBounds (row.removeFromLeft (60));
    hzButton.setBounds (row.removeFromLeft (44));
    auto ref = row.removeFromRight (124);
    refLabel.setBounds (ref.removeFromLeft (28));
    ref.removeFromLeft (6);
    refSlider.setBounds (ref);
    liveButton.setBounds (row.withSizeKeepingCentre (juce::jmin (120, row.getWidth()), row.getHeight()));

    closeButton.setBounds (getWidth() - 44, 12, 30, 30);

    // the pedal: tall stompbox, centred on the rug
    const float h = juce::jmin (area.getHeight() - 40.0f, 470.0f);
    const float w = juce::jmin (h * 0.6f, area.getWidth() - 80.0f);
    pedal = area.withSizeKeepingCentre (w, h);

    window = juce::Rectangle<float> (pedal.getX() + w * 0.1f, pedal.getY() + h * 0.07f, w * 0.8f, h * 0.38f);
    muteLed = juce::Rectangle<float> (0, 0, 10, 10).withCentre ({ pedal.getCentreX(), pedal.getY() + h * 0.6f });
    const float fr = w * 0.16f;
    footswitch = juce::Rectangle<float> (fr * 2.0f, fr * 2.0f).withCentre ({ pedal.getCentreX(), pedal.getY() + h * 0.79f });
}

// rug, veil, shadow and the enclosure with its decals: everything that does not move
void TunerPanel::renderBackground (float dpi)
{
    const int W = juce::jmax (1, juce::roundToInt ((float) getWidth() * dpi));
    const int H = juce::jmax (1, juce::roundToInt ((float) getHeight() * dpi));
    background = juce::Image (juce::Image::ARGB, W, H, true);
    backgroundDpi = dpi;
    juce::Graphics g (background);

    juce::Path frameP;
    frameP.addRoundedRectangle (juce::Rectangle<float> ((float) W, (float) H), 12.0f * dpi);
    g.reduceClipRegion (frameP);
    // the amps' backdrop: brown wall with the faint damask, the pedal stands on the floor band
    const float floorFrac = juce::jlimit (0.5f, 0.92f, (pedal.getBottom() - pedal.getHeight() * 0.07f) / (float) juce::jmax (1, getHeight()));
    g.drawImageAt (wallImage (getWidth(), getHeight(), dpi, floorFrac), 0, 0);
    g.addTransform (juce::AffineTransform::scale (dpi));

    // contact shadow on the floor
    {
        const auto foot = juce::Rectangle<float> (pedal.getWidth() * 1.35f, pedal.getHeight() * 0.09f)
                              .withCentre ({ pedal.getCentreX(), pedal.getBottom() - pedal.getHeight() * 0.005f });
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.6f), foot.getCentreX(), foot.getCentreY(),
                                                 juce::Colours::transparentBlack, foot.getRight(), foot.getCentreY(), true));
        g.fillEllipse (foot);
    }

    // settings strip: a felt mat in the panel colour
    g.setColour (Colours::panel.withAlpha (0.92f));
    g.fillRoundedRectangle (strip, 9.0f);
    g.setColour (Colours::outline);
    g.drawRoundedRectangle (strip.reduced (0.5f), 9.0f, 1.0f);

    const float w = pedal.getWidth(), h = pedal.getHeight();
    const float rad = w * 0.07f;

    // jacks on both sides
    for (int side = 0; side < 2; ++side)
    {
        const float jx = side == 0 ? pedal.getX() - w * 0.05f : pedal.getRight() - w * 0.01f;
        const juce::Rectangle<float> jack (jx, pedal.getY() + h * 0.2f, w * 0.06f, h * 0.09f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc9c2b5), jack.getX(), jack.getY(), juce::Colour (0xff6d665d), jack.getX(), jack.getBottom(), false));
        g.fillRoundedRectangle (jack, 2.0f);
    }

    // drop shadow + extruded side
    juce::DropShadow (juce::Colours::black.withAlpha (0.6f), (int) (w * 0.08f), { 0, (int) (h * 0.02f) }).drawForRectangle (g, pedal.toNearestInt());
    g.setColour (bodyBottom.darker (0.55f));
    g.fillRoundedRectangle (pedal.translated (0.0f, h * 0.014f), rad);

    // die-cast body: vertical gradient, soft top light, bevel lines
    g.setGradientFill (juce::ColourGradient (bodyTop, 0.0f, pedal.getY(), bodyBottom, 0.0f, pedal.getBottom(), false));
    g.fillRoundedRectangle (pedal, rad);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f), pedal.getCentreX(), pedal.getY(),
                                             juce::Colours::transparentWhite, pedal.getCentreX(), pedal.getY() + h * 0.3f, false));
    g.fillRoundedRectangle (pedal.reduced (2.0f), rad);
    g.setColour (juce::Colours::white.withAlpha (0.22f));
    g.drawRoundedRectangle (pedal.reduced (1.5f), rad, 1.2f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawRoundedRectangle (pedal.reduced (0.5f), rad, 1.0f);
    const auto top = pedal.reduced (w * 0.035f);
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.drawRoundedRectangle (top, rad * 0.7f, 1.0f);

    // painted vines up both sides and a bouquet under the footswitch, in the body's own family
    {
        const auto inks = ornaments::decalInks (bodyTop, bodyInk).withAlpha (0.75f);
        const float s = w / 280.0f;
        ornaments::branch (g, { pedal.getX() + w * 0.09f, pedal.getBottom() - h * 0.05f }, -juce::MathConstants<float>::halfPi + 0.12f, h * 0.36f, s * 0.8f, inks, 11);
        ornaments::branch (g, { pedal.getRight() - w * 0.09f, pedal.getBottom() - h * 0.05f }, -juce::MathConstants<float>::halfPi - 0.12f, h * 0.36f, s * 0.8f, inks, 23);
        ornaments::vineBand (g, juce::Rectangle<float> (pedal.getX() + w * 0.2f, window.getBottom() + h * 0.075f, w * 0.6f, h * 0.035f), inks, 5);
    }

    // screws
    for (auto pt : { top.getTopLeft(), top.getTopRight(), top.getBottomLeft(), top.getBottomRight() })
    {
        const auto sc = juce::Rectangle<float> (w * 0.04f, w * 0.04f).withCentre (pt + juce::Point<float> (pt.x < pedal.getCentreX() ? w * 0.03f : -w * 0.03f,
                                                                                                             pt.y < pedal.getCentreY() ? w * 0.03f : -w * 0.03f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8cfc0), sc.getX(), sc.getY(), juce::Colour (0xff6b6258), sc.getRight(), sc.getBottom(), false));
        g.fillEllipse (sc);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawLine (sc.getX() + sc.getWidth() * 0.25f, sc.getCentreY(), sc.getRight() - sc.getWidth() * 0.25f, sc.getCentreY(), 1.0f);
    }

    // glass window: dark bezel, recessed glass
    const auto bezel = window.expanded (w * 0.025f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (bezel, rad * 0.6f);
    g.setColour (bodyTop.brighter (0.5f).withAlpha (0.45f));
    g.drawRoundedRectangle (bezel.reduced (0.5f), rad * 0.6f, 1.0f);
    g.setColour (glass);
    g.fillRoundedRectangle (window, rad * 0.4f);

    // printed title between window and LED
    g.setColour (bodyInk);
    g.setFont (uiFont (juce::jlimit (12.0f, 20.0f, w * 0.068f), Weight::extraBold));
    g.drawText ("T U N E R", juce::Rectangle<float> (pedal.getX(), window.getBottom() + h * 0.02f, w, h * 0.055f), juce::Justification::centred);
    g.setFont (uiFont (juce::jlimit (8.0f, 11.0f, w * 0.036f), Weight::semiBold));
    g.setColour (bodyInk.withAlpha (0.7f));
    g.drawText ("MUTE", juce::Rectangle<float> (pedal.getX(), muteLed.getBottom() + 2.0f, w, 14.0f), juce::Justification::centred);

}

void TunerPanel::drawFootswitch (juce::Graphics& g) const
{
    // knurled metal ring + domed cap; the cap sinks and darkens while pressed
    const auto fs = footswitch;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (fs.expanded (fs.getWidth() * 0.12f).translated (0.0f, 2.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9a948b), fs.getX(), fs.getY(), juce::Colour (0xff3e3a35), fs.getRight(), fs.getBottom(), false));
    g.fillEllipse (fs.expanded (fs.getWidth() * 0.1f));
    for (int i = 0; i < 36; ++i) // knurling on the ring
    {
        const float a = (float) i / 36.0f * juce::MathConstants<float>::twoPi;
        const auto cc = fs.getCentre();
        const float r0 = fs.getWidth() * 0.46f, r1 = fs.getWidth() * 0.58f;
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawLine (cc.x + std::cos (a) * r0, cc.y + std::sin (a) * r0, cc.x + std::cos (a) * r1, cc.y + std::sin (a) * r1, 0.8f);
    }
    // the well the cap moves in
    const auto well = fs.reduced (fs.getWidth() * 0.06f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (well);

    const float p = press;
    const auto cap = fs.reduced (fs.getWidth() * (0.08f + 0.025f * p)).translated (0.0f, fs.getHeight() * 0.035f * p - fs.getHeight() * 0.015f * (1.0f - p));
    // cast shadow below the cap shrinks as it goes down
    g.setColour (juce::Colours::black.withAlpha (0.35f * (1.0f - p)));
    g.fillEllipse (cap.translated (0.0f, fs.getHeight() * 0.04f));
    const auto hi = juce::Colour (0xfff1ebe1).interpolatedWith (juce::Colour (0xffb9b2a7), p * 0.6f);
    g.setGradientFill (juce::ColourGradient (hi, cap.getX() + cap.getWidth() * 0.3f, cap.getY() + cap.getHeight() * 0.25f,
                                             juce::Colour (0xff8c857b).darker (0.25f * p), cap.getRight(), cap.getBottom(), true));
    g.fillEllipse (cap);
    g.setColour (juce::Colours::black.withAlpha (0.35f + 0.2f * p));
    g.drawEllipse (cap, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f * (1.0f - p))); // specular dot
    g.fillEllipse (juce::Rectangle<float> (cap.getWidth() * 0.18f, cap.getHeight() * 0.12f)
                       .withCentre ({ cap.getX() + cap.getWidth() * 0.36f, cap.getY() + cap.getHeight() * 0.24f }));
}

void TunerPanel::paint (juce::Graphics& g)
{
    const float dpi = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (! background.isValid() || backgroundDpi != dpi)
        renderBackground (dpi);
    g.drawImageTransformed (background, juce::AffineTransform::scale (1.0f / dpi));

    // ---- pitch -> note / cents ----
    const float a4 = (float) refSlider.getValue();
    const auto rd = NoteReading::of (freq, a4);
    const bool hasPitch = rd.hasPitch;
    const int noteMidi = rd.midi;
    const float cents = rd.cents;
    shownCents += 0.45f * (juce::jlimit (-50.0f, 50.0f, cents) - shownCents);
    const bool inTune = hasPitch && std::abs (cents) < 3.0f;
    const auto col = ! hasPitch ? ledAmber : inTune ? ledGreen : std::abs (cents) < 15.0f ? ledAmber : ledRed;

    // ---- window contents ----
    auto win = window.reduced (window.getWidth() * 0.06f, window.getHeight() * 0.07f);
    auto glow = [&g] (const juce::String& text, juce::Rectangle<float> r, juce::Colour c, juce::Justification j)
    {
        g.setColour (c.withAlpha (0.25f)); // a little bloom behind the LED text
        g.drawText (text, r.translated (0.0f, 1.0f), j);
        g.drawText (text, r.translated (1.0f, 0.0f), j);
        g.setColour (c);
        g.drawText (text, r, j);
    };

    // top line: string / octave on the left, readout on the right
    auto topLine = win.removeFromTop (win.getHeight() * 0.13f);
    g.setFont (uiFont (juce::jmax (9.0f, topLine.getHeight() * 0.85f), Weight::semiBold));
    const auto dim = juce::Colour (0xffb09a84);
    if (hasPitch)
    {
        glow ("OCT " + juce::String (noteMidi / 12 - 1), topLine, dim, juce::Justification::centredLeft);
        const auto readout = hzButton.getToggleState() ? juce::String (freq, 1) + " Hz"
                                                        : (cents > 0.05f ? "+" : "") + juce::String (cents, 1) + " ct";
        glow (readout, topLine, dim, juce::Justification::centredRight);
    }
    else
        glow ("A4 " + juce::String (a4, 1), topLine, dim.withAlpha (0.7f), juce::Justification::centredLeft);

    // note: big LED letters, flat / sharp arrows either side
    auto noteArea = win.removeFromTop (win.getHeight() * 0.5f);
    g.setFont (uiFont (noteArea.getHeight() * 0.92f, Weight::extraBold));
    glow (hasPitch ? NoteReading::name (noteMidi) : juce::String ("--"), noteArea, hasPitch ? col : col.withAlpha (0.35f), juce::Justification::centred);
    auto arrow = [&] (bool left, bool lit)
    {
        const float s = noteArea.getHeight() * 0.18f;
        const float x = left ? noteArea.getX() + s * 1.4f : noteArea.getRight() - s * 1.4f;
        const float y = noteArea.getCentreY();
        const float d = left ? 1.0f : -1.0f; // left arrow points right (towards the centre) and vice versa
        juce::Path p;
        p.addTriangle (x - d * s * 0.6f, y - s, x - d * s * 0.6f, y + s, x + d * s * 0.6f, y);
        g.setColour (lit ? col : juce::Colour (0xff3a2a20));
        g.fillPath (p);
    };
    arrow (true, hasPitch && cents < -3.0f);  // flat: tune up
    arrow (false, hasPitch && cents > 3.0f);  // sharp: tune down

    // LED needle matrix
    auto matrix = win.withTrimmedTop (win.getHeight() * 0.08f);
    const float pitch = juce::jmin (matrix.getWidth() / (float) ledCols, matrix.getHeight() / (float) ledRows);
    const float led = pitch * 0.62f;
    const float x0 = matrix.getCentreX() - pitch * (float) ledCols * 0.5f + pitch * 0.5f;
    const float y0 = matrix.getCentreY() - pitch * (float) ledRows * 0.5f + pitch * 0.5f;
    const int centreCol = ledCols / 2;
    const float pos = (float) centreCol + shownCents / 50.0f * (float) centreCol; // fractional column
    for (int cI = 0; cI < ledCols; ++cI)
    {
        // a lit column follows the needle; it spreads a little between two columns
        float level = 0.0f;
        if (hasPitch)
            level = juce::jlimit (0.0f, 1.0f, 1.0f - std::abs ((float) cI - pos) * 0.9f);
        if (inTune && std::abs (cI - centreCol) <= 1)
            level = juce::jmax (level, cI == centreCol ? 1.0f : 0.55f);
        for (int rI = 0; rI < ledRows; ++rI)
        {
            const auto dot = juce::Rectangle<float> (led, led).withCentre ({ x0 + pitch * (float) cI, y0 + pitch * (float) rI });
            const bool centre = cI == centreCol;
            const auto off = centre ? juce::Colour (0xff243026) : juce::Colour (0xff2c1f17);
            if (level > 0.02f)
            {
                g.setColour (col.withAlpha (0.22f * level));
                g.fillEllipse (dot.expanded (led * 0.45f));
                g.setColour (off.interpolatedWith (col, level));
            }
            else
                g.setColour (off);
            g.fillEllipse (dot);
        }
    }

    // glass reflection over everything in the window
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.07f), window.getX(), window.getY(),
                                             juce::Colours::transparentWhite, window.getX(), window.getY() + window.getHeight() * 0.45f, false));
    g.fillRoundedRectangle (window, 4.0f);

    drawFootswitch (g);

    // mute LED (fades in / out)
    const float lv = ledLevel;
    g.setColour (ledRed.withAlpha (0.3f * lv));
    g.fillEllipse (muteLed.expanded (5.0f * lv));
    g.setColour (juce::Colour (0xff3a1a14).interpolatedWith (ledRed, lv));
    g.fillEllipse (muteLed);
    g.setColour (juce::Colours::white.withAlpha (0.15f + 0.45f * lv));
    g.fillEllipse (muteLed.reduced (3.0f).translated (-1.0f, -1.0f));
}

// ===========================================================================
float PitchTracker::update (VibeFXProcessor& proc)
{
    const int size = VibeFXProcessor::tunerRingSize;
    const int n = 2048; // ~170 ms at 12 kHz: enough periods for a low B
    frame.resize ((size_t) n);
    const int wp = proc.tunerWritePos.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        frame[(size_t) i] = proc.tunerRing[(size_t) ((wp - n + i + size) & (size - 1))];

    const float f = detector.detect (frame.data(), n, proc.tunerRate.load());
    if (f > 0.0f)
    {
        history[(size_t) historyPos] = f;
        historyPos = (historyPos + 1) % (int) history.size();
        auto sorted = history;
        std::sort (sorted.begin(), sorted.end());
        const float median = sorted[sorted.size() / 2];
        // jump straight to a new note, smooth small wobbles
        freq = (freq <= 0.0f || std::abs (std::log2 (median / freq)) > 0.04f) ? median : freq + 0.35f * (median - freq);
        silentFrames = 0;
    }
    else if (++silentFrames > 12) // hold the last reading for ~0.5 s
    {
        freq = 0.0f;
        history.fill (0.0f);
    }
    return freq;
}

NoteReading NoteReading::of (float freq, float a4)
{
    NoteReading r;
    if (freq <= 0.0f || a4 <= 0.0f)
        return r;
    const float midiF = 69.0f + 12.0f * std::log2 (freq / a4);
    r.hasPitch = true;
    r.midi = juce::roundToInt (midiF);
    r.cents = (midiF - (float) r.midi) * 100.0f;
    return r;
}

juce::String NoteReading::name (int midi)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[(midi % 12 + 12) % 12];
}

// ===========================================================================
LiveTunerBar::LiveTunerBar (VibeFXProcessor& p) : proc (p)
{
    setTooltip ("Live tuner - click to open the tuner");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LiveTunerBar::setRunning (bool shouldRun)
{
    if (shouldRun) startTimerHz (25);
    else { stopTimer(); tracker.freq = 0.0f; }
    repaint();
}

void LiveTunerBar::timerCallback()
{
    static const float demoHz = juce::SystemStats::getEnvironmentVariable ("VIBEFX_TUNER_DEMO", {}).getFloatValue();
    if (demoHz > 0.0f) tracker.freq = demoHz;
    else tracker.update (proc);
    repaint();
}

void LiveTunerBar::paint (juce::Graphics& g)
{
    const float a4 = (float) proc.appProperties.getUserSettings()->getDoubleValue ("tunerA4", 440.0);
    const auto rd = NoteReading::of (tracker.freq, a4);
    shownCents += 0.45f * ((rd.hasPitch ? juce::jlimit (-50.0f, 50.0f, rd.cents) : 0.0f) - shownCents);
    const bool inTune = rd.hasPitch && std::abs (rd.cents) < 3.0f;
    const auto col = ! rd.hasPitch ? Colours::textDim : inTune ? Colours::good.brighter (0.2f)
                   : std::abs (rd.cents) < 15.0f ? Colours::warn : Colours::accent;

    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::onDark.withAlpha (rd.hasPitch ? 1.0f : 0.55f));
    g.setFont (uiFont (13.0f, Weight::semiBold));
    g.drawText (rd.hasPitch ? NoteReading::name (rd.midi) : juce::String ("-"), r.removeFromLeft (26.0f), juce::Justification::centredLeft);

    // a row of dots; the big one rides on the cents, the centre dot marks "in tune"
    auto row = r.removeFromLeft (120.0f);
    constexpr int dots = 9;
    const float step = row.getWidth() / (float) dots, cy = row.getCentreY();
    for (int i = 0; i < dots; ++i)
    {
        const float x = row.getX() + step * ((float) i + 0.5f);
        const float d = i == dots / 2 ? 4.0f : 2.5f;
        g.setColour (Colours::onDark.withAlpha (i == dots / 2 ? 0.55f : 0.3f));
        g.fillEllipse (x - d * 0.5f, cy - d * 0.5f, d, d);
    }
    if (rd.hasPitch)
    {
        const float x = row.getCentreX() + shownCents / 50.0f * (row.getWidth() * 0.5f - step * 0.5f);
        if (inTune)
        {
            g.setColour (col.withAlpha (0.3f));
            g.fillEllipse (x - 8.0f, cy - 8.0f, 16.0f, 16.0f);
        }
        g.setColour (col);
        g.fillEllipse (x - 5.0f, cy - 5.0f, 10.0f, 10.0f);
    }
    g.setColour (Colours::onDark.withAlpha (0.45f));
    g.setFont (uiFont (11.0f));
    g.drawText (rd.hasPitch ? (juce::roundToInt (rd.cents) > 0 ? "+" : "") + juce::String (juce::roundToInt (rd.cents)) + " ct" : juce::String ("live tuner"),
                r.removeFromLeft (70.0f).withTrimmedLeft (8.0f), juce::Justification::centredLeft);
}

} // namespace vfx::ui
