#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace vfx::ui
{

// Eased mouse-wheel scrolling for a ListBox. The list's own wheel step is cut to a pixel and the
// scroller glides the viewport to a target that each wheel tick moves.
class SmoothScroller : private juce::MouseListener, private juce::ComponentListener, private juce::Timer
{
public:
    explicit SmoothScroller (juce::ListBox& lb) : list (lb)
    {
        list.addMouseListener (this, true);
        list.addComponentListener (this);
        fixSteps();
    }
    ~SmoothScroller() override
    {
        list.removeMouseListener (this);
        list.removeComponentListener (this);
    }

private:
    void fixSteps()
    {
        if (auto* vp = list.getViewport())
            vp->setSingleStepSizes (1, 1);
    }

    void componentMovedOrResized (juce::Component&, bool, bool) override { fixSteps(); }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        auto* vp = list.getViewport();
        if (vp == nullptr || w.deltaY == 0.0f)
            return;
        fixSteps();
        const float maxY = (float) juce::jmax (0, vp->getViewedComponent() != nullptr
                                                      ? vp->getViewedComponent()->getHeight() - vp->getViewHeight() : 0);
        if (! isTimerRunning())
            pos = target = (float) vp->getViewPositionY();
        const float speed = w.isSmooth ? 380.0f : 520.0f;
        target = juce::jlimit (0.0f, maxY, target - w.deltaY * speed);
        startTimerHz (60);
    }

    void timerCallback() override
    {
        auto* vp = list.getViewport();
        if (vp == nullptr) { stopTimer(); return; }
        pos += (target - pos) * 0.28f;
        if (std::abs (target - pos) < 0.5f)
        {
            pos = target;
            stopTimer();
        }
        vp->setViewPosition (vp->getViewPositionX(), juce::roundToInt (pos));
    }

    juce::ListBox& list;
    float pos = 0, target = 0;
};

} // namespace vfx::ui
