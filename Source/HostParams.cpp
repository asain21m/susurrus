#include "HostParams.h"

namespace vfx
{

// ===========================================================================
// One host parameter: a block knob, or a block's On switch (knob == -1)
// ===========================================================================
class HostParams::SlotParam : public juce::AudioProcessorParameterWithID
{
public:
    SlotParam (int bankIndex, int knobIndex)
        : juce::AudioProcessorParameterWithID (juce::ParameterID { idFor (bankIndex, knobIndex), 1 }, emptyName (bankIndex, knobIndex)),
          bank (bankIndex), knob (knobIndex), title (emptyName (bankIndex, knobIndex))
    {
    }

    static juce::String idFor (int b, int k)
    {
        return "b" + juce::String (b + 1).paddedLeft ('0', 2) + (k < 0 ? juce::String ("_on") : "_k" + juce::String (k + 1).paddedLeft ('0', 2));
    }
    static juce::String prefix (int b) { return juce::String (b + 1).paddedLeft ('0', 2) + " "; }
    static juce::String emptyName (int b, int k)
    {
        return prefix (b) + "(empty slot): " + (k < 0 ? juce::String ("On") : "Knob " + juce::String (k + 1));
    }

    // ---- message thread ------------------------------------------------------------------------
    // Returns true when the name the host shows changed.
    bool bind (Block* blk, BlockParam* prm, const juce::String& blockName)
    {
        juce::String newTitle;
        Range r;
        if (blk != nullptr && knob < 0)
        {
            newTitle = prefix (bank) + blockName + ": On";
            r.isBool = true;
            r.range = { 0.0f, 1.0f, 1.0f };
            r.def = 1.0f;
        }
        else if (blk != nullptr && prm != nullptr)
        {
            newTitle = prefix (bank) + blockName + ": " + prm->name;
            r.range = juce::NormalisableRange<float> (prm->minValue, prm->maxValue);
            if (prm->isToggle)
            {
                r.range.interval = 1.0f;
                r.isBool = true;
            }
            else if (prm->choices.size() > 0 || prm->step > 0.0f)
                r.range.interval = prm->choices.size() > 0 ? 1.0f : prm->step;
            else if (prm->skewCentre > prm->minValue && prm->skewCentre < prm->maxValue)
                r.range.setSkewForCentre (prm->skewCentre);
            r.choices = prm->choices;
            r.suffix = prm->display == BlockParam::Display::percent ? juce::String ("%")
                     : prm->display == BlockParam::Display::dial10 ? juce::String() : prm->suffix;
            r.display = prm->display;
            r.def = prm->defaultValue;
        }
        else
        {
            newTitle = emptyName (bank, knob);
            r.def = 0.0f;
        }

        {
            const juce::SpinLock::ScopedLockType sl (lock);
            range = r;
            target.store (blk != nullptr && knob >= 0 ? prm : nullptr);
            bypass.store (blk != nullptr && knob < 0 ? &blk->bypassed : nullptr);
        }
        lastNorm.store (currentNorm());
        endGesture();

        const bool changed = newTitle != title;
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            title = newTitle;
        }
        return changed;
    }

    // UI turned the knob (or switched the block): tell the host, inside a gesture so touch / latch record it
    void poll (juce::uint32 now)
    {
        if (target.load() == nullptr && bypass.load() == nullptr)
            return;
        const float n = currentNorm();
        if (std::abs (n - lastNorm.load()) > 1.0e-5f)
        {
            if (! inGesture)
            {
                beginChangeGesture();
                inGesture = true;
            }
            lastNorm.store (n);
            lastChangeMs = now;
            sendValueChangedMessageToListeners (n);
        }
        else if (inGesture && now - lastChangeMs > 350)
            endGesture();
    }

    // ---- AudioProcessorParameter (any thread) --------------------------------------------------
    float getValue() const override
    {
        const float n = currentNorm();
        return n >= 0.0f ? n : fallback.load();
    }

    void setValue (float v) override
    {
        fallback.store (v);
        const juce::SpinLock::ScopedLockType sl (lock);
        if (auto* p = target.load())
            p->set (range.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, v)));
        else if (auto* b = bypass.load())
            b->store (v < 0.5f);
        lastNorm.store (v); // from the host: not an edit to send back
    }

    float getDefaultValue() const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        return range.range.convertTo0to1 (juce::jlimit (range.range.start, range.range.end, range.def));
    }

    juce::String getName (int maximumLength) const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        return title.substring (0, maximumLength);
    }

    juce::String getLabel() const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        return range.choices.isEmpty() && ! range.isBool ? range.suffix.trim() : juce::String();
    }

    juce::String getText (float v, int) const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        const float x = range.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, v));
        if (range.isBool) return x > 0.5f ? "On" : "Off";
        if (range.choices.size() > 0) return range.choices[juce::jlimit (0, range.choices.size() - 1, juce::roundToInt (x))];
        if (range.display == BlockParam::Display::dial10) return juce::String (juce::jlimit (0.0f, 1.0f, v) * 10.0f, 1);
        if (range.display == BlockParam::Display::percent) return juce::String (juce::roundToInt (juce::jlimit (0.0f, 1.0f, v) * 100.0f));
        const float span = range.range.end - range.range.start;
        return juce::String (x, span >= 100.0f ? 0 : (span >= 10.0f ? 1 : 2));
    }

    float getValueForText (const juce::String& text) const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        const auto t = text.trim();
        if (range.isBool) return (t.equalsIgnoreCase ("on") || t.getFloatValue() > 0.5f) ? 1.0f : 0.0f;
        if (const int i = range.choices.indexOf (t, true); i >= 0) return range.range.convertTo0to1 ((float) i);
        if (range.display != BlockParam::Display::raw) return scaledDisplayToNorm (range.display, t);
        return range.range.convertTo0to1 (juce::jlimit (range.range.start, range.range.end, t.getFloatValue()));
    }

    bool isDiscrete() const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        return range.isBool || range.range.interval >= 1.0f;
    }
    bool isBoolean() const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        return range.isBool;
    }
    int getNumSteps() const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (range.range.interval > 0.0f)
            return juce::jmax (2, juce::roundToInt ((range.range.end - range.range.start) / range.range.interval) + 1);
        return juce::AudioProcessor::getDefaultNumParameterSteps();
    }

private:
    struct Range
    {
        juce::NormalisableRange<float> range { 0.0f, 1.0f };
        juce::StringArray choices;
        juce::String suffix;
        BlockParam::Display display = BlockParam::Display::raw;
        float def = 0.0f;
        bool isBool = false;
    };

    float currentNorm() const
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (auto* p = target.load())
            return range.range.convertTo0to1 (juce::jlimit (range.range.start, range.range.end, p->get()));
        if (auto* b = bypass.load())
            return b->load() ? 0.0f : 1.0f;
        return -1.0f;
    }

    void endGesture()
    {
        if (inGesture)
        {
            endChangeGesture();
            inGesture = false;
        }
    }

    const int bank, knob;
    mutable juce::SpinLock lock;      // guards range + title + binding (short, also on the audio thread)
    Range range;
    juce::String title;
    std::atomic<BlockParam*> target { nullptr };
    std::atomic<std::atomic<bool>*> bypass { nullptr };
    std::atomic<float> fallback { 0.0f };
    std::atomic<float> lastNorm { -1.0f };
    bool inGesture = false;
    juce::uint32 lastChangeMs = 0;
};

// ===========================================================================
namespace
{
juce::String blockTitle (const Block& b)
{
    juce::String n = b.modelName;
    if (n.isEmpty() && b.acceptsFiles())
        n = b.getStateFile().getFileNameWithoutExtension();
    if (n.isEmpty())
        n = b.name;
    return n.length() > 32 ? n.substring (0, 31).trimEnd() + "~" : n;
}
} // namespace

HostParams::HostParams (juce::AudioProcessor& p, Chain& c) : processor (p), chain (c)
{
    for (int b = 0; b < numBanks; ++b)
    {
        auto* on = new SlotParam (b, -1);
        processor.addParameter (on);
        banks[(size_t) b].on = on;
        for (int k = 0; k < knobsPerBank; ++k)
        {
            auto* kp = new SlotParam (b, k);
            processor.addParameter (kp);
            banks[(size_t) b].knobs[(size_t) k] = kp;
        }
    }
    sync();
    startTimerHz (30);
}

HostParams::~HostParams()
{
    stopTimer();
}

void HostParams::sync()
{
    const auto blocks = chain.getBlocks();

    // 1. banks for the blocks: a block keeps its bank; new ones (and duplicates of a bank) get the lowest free one
    std::array<Block*, numBanks> owner {};
    std::vector<Block*> needBank;
    for (auto& b : blocks)
    {
        if (juce::isPositiveAndBelow (b->hostBank, numBanks) && owner[(size_t) b->hostBank] == nullptr)
            owner[(size_t) b->hostBank] = b.get();
        else
            needBank.push_back (b.get());
    }
    for (auto* b : needBank)
    {
        b->hostBank = -1;
        for (int i = 0; i < numBanks; ++i)
            if (owner[(size_t) i] == nullptr)
            {
                owner[(size_t) i] = b;
                b->hostBank = i;
                break;
            }
    }

    // 2. bind each bank's parameters to its block (names follow the block / model)
    bool namesChanged = false;
    const auto now = juce::Time::getMillisecondCounter();
    for (int i = 0; i < numBanks; ++i)
    {
        auto& bank = banks[(size_t) i];
        BlockPtr blk;
        for (auto& b : blocks)
            if (b.get() == owner[(size_t) i]) { blk = b; break; }

        const auto title = blk != nullptr ? blockTitle (*blk) : juce::String();
        if (blk == bank.block && title == bank.title)
            continue; // same block, same name

        if (bank.block != nullptr && bank.block != blk)
            retired.emplace_back (bank.block, now); // the audio thread may still be writing to it
        bank.block = blk;
        bank.title = title;

        namesChanged |= bank.on->bind (blk.get(), nullptr, title);
        int k = 0;
        if (blk != nullptr)
            for (auto& prm : blk->params)
                if (! prm->hidden && k < knobsPerBank)
                    namesChanged |= bank.knobs[(size_t) k++]->bind (blk.get(), prm.get(), title);
        for (; k < knobsPerBank; ++k)
            namesChanged |= bank.knobs[(size_t) k]->bind (nullptr, nullptr, {});
    }

    retired.erase (std::remove_if (retired.begin(), retired.end(), [now] (auto& r) { return now - r.second > 2000; }), retired.end());

    if (namesChanged)
        processor.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withParameterInfoChanged (true));
}

void HostParams::timerCallback()
{
    sync();
    const auto now = juce::Time::getMillisecondCounter();
    for (auto& bank : banks)
    {
        if (bank.block == nullptr) continue;
        bank.on->poll (now);
        for (auto* k : bank.knobs)
            k->poll (now);
    }
}

} // namespace vfx
