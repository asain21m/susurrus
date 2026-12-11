#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <atomic>
#include <memory>
#include <vector>

namespace vfx
{

// Host transport as seen by the blocks. Written by the audio thread before each buffer.
struct Transport
{
    double bpm = 120.0;          // host tempo, or the plugin's own tempo when the host gives none
    bool fromHost = false;       // true when the DAW supplied the tempo
    bool playing = false;
    double ppq = 0.0;            // position in quarter notes (valid when playing)
    int numerator = 4, denominator = 4;
};

// Note divisions for tempo-synced knobs (value = index).
inline const juce::StringArray& noteDivisionNames()
{
    static const juce::StringArray names { "1/1", "1/2", "1/2.", "1/2T", "1/4", "1/4.", "1/4T",
                                           "1/8", "1/8.", "1/8T", "1/16", "1/16.", "1/16T", "1/32" };
    return names;
}

// Length of a division in quarter notes.
inline double noteDivisionBeats (int index)
{
    static const double beats[] { 4.0, 2.0, 3.0, 4.0 / 3.0, 1.0, 1.5, 2.0 / 3.0,
                                  0.5, 0.75, 1.0 / 3.0, 0.25, 0.375, 1.0 / 6.0, 0.125 };
    return beats[juce::jlimit (0, (int) std::size (beats) - 1, index)];
}

// Params that tempo sync overrides (shown dimmed while Sync is on).
inline bool isSyncedTimeParam (const juce::String& id)
{
    return id == "time" || id == "rate" || id == "timeA" || id == "timeB";
}

// Knob position (0..1, with the param's skew) <-> value; shared by the UI and host text.
inline float paramToNorm (float minV, float maxV, float centre, float v)
{
    juce::NormalisableRange<float> r (minV, maxV);
    if (centre > minV && centre < maxV)
        r.setSkewForCentre (centre);
    return r.convertTo0to1 (juce::jlimit (minV, maxV, v));
}
inline float normToParamValue (float minV, float maxV, float centre, float norm)
{
    juce::NormalisableRange<float> r (minV, maxV);
    if (centre > minV && centre < maxV)
        r.setSkewForCentre (centre);
    return r.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, norm));
}

// One knob/switch of a block. Written by the UI thread, read by the audio thread.
struct BlockParam
{
    BlockParam (juce::String paramId, juce::String paramName, float minV, float maxV, float defV,
                juce::String unitSuffix = {}, float centre = -1.0f, bool toggle = false)
        : id (std::move (paramId)), name (std::move (paramName)), suffix (std::move (unitSuffix)),
          minValue (minV), maxValue (maxV), defaultValue (defV), skewCentre (centre),
          isToggle (toggle), value (defV)
    {
    }

    juce::String id, name, suffix;
    float minValue, maxValue, defaultValue, skewCentre;
    bool isToggle;
    bool hidden = false; // internal mode switch, set by models, not shown as a knob
    float step = 0.0f;   // > 0: knob snaps to multiples (e.g. phaser stages)
    juce::StringArray choices; // non-empty: knob picks one of these (value = index)
    // how the value is shown (not stored): raw = value + suffix, dial10 = knob position 0..10
    // like an amp panel, percent = knob position 0..100 %
    enum class Display { raw, dial10, percent };
    Display display = Display::raw;
    std::atomic<float> value;

    float get() const noexcept { return value.load (std::memory_order_relaxed); }
    void set (float v) noexcept { value.store (juce::jlimit (minValue, maxValue, v), std::memory_order_relaxed); }
};

// Text of a dial10 / percent knob from its 0..1 position, and back (typed text -> position).
inline juce::String scaledDisplayText (BlockParam::Display d, float norm)
{
    norm = juce::jlimit (0.0f, 1.0f, norm);
    if (d == BlockParam::Display::percent)
        return juce::String (juce::roundToInt (norm * 100.0f)) + " %";
    return juce::String (norm * 10.0f, 1);
}
inline float scaledDisplayToNorm (BlockParam::Display d, const juce::String& text)
{
    const float v = text.retainCharacters ("-0123456789.").getFloatValue();
    return juce::jlimit (0.0f, 1.0f, d == BlockParam::Display::percent ? v / 100.0f : v / 10.0f);
}

// Base class of every effect in the chain. The chain is processed as stereo;
// mono blocks (amp, cab) sum to mono internally and write both channels.
class Block
{
public:
    Block (juce::String type, juce::String displayName, juce::Colour c)
        : typeId (std::move (type)), name (std::move (displayName)), colour (c)
    {
    }

    virtual ~Block() = default;

    // ---- called on a non-audio thread while audio is stopped -----------------
    void prepareBlock (const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate;
        maxBlockSize = (int) spec.maximumBlockSize;
        dryBuffer.setSize (2, maxBlockSize, false, true, false);
        lastBypassed = bypassed.load();
        prepare (spec);
    }

    // ---- audio thread ---------------------------------------------------------
    void processBlock (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        const bool shouldBypass = bypassed.load (std::memory_order_relaxed);

        if (shouldBypass && keepsTails())
        {
            // trails: the dry passes untouched while the effect's tail rings out
            processTails (buffer, numSamples);
            lastBypassed = true;
            return;
        }

        if (shouldBypass && lastBypassed)
            return;

        if (! shouldBypass && ! lastBypassed)
        {
            process (buffer, numSamples);
            return;
        }

        // Bypass state changed: crossfade over this buffer to avoid a click.
        const int n = juce::jmin (numSamples, dryBuffer.getNumSamples());
        for (int ch = 0; ch < 2; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, 0, n);

        process (buffer, numSamples);

        for (int ch = 0; ch < 2; ++ch)
        {
            auto* wet = buffer.getWritePointer (ch);
            auto* dry = dryBuffer.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const float t = (float) i / (float) juce::jmax (1, n - 1);
                const float wetGain = shouldBypass ? 1.0f - t : t;
                wet[i] = wet[i] * wetGain + dry[i] * (1.0f - wetGain);
            }
        }

        if (! shouldBypass && lastBypassed)
            reset();

        lastBypassed = shouldBypass;
    }

    // ---- trails: blocks that keep ringing while bypassed (delay / reverb pedals with a trails switch)
    virtual bool keepsTails() const { return false; }
    virtual void processTails (juce::AudioBuffer<float>&, int) {}

    // ---- file based blocks (NAM models, IRs) ----------------------------------
    virtual bool acceptsFiles() const { return false; }
    virtual juce::String getFileWildcard() const { return {}; }
    // Called on a background thread. Must be safe against concurrent process().
    virtual bool loadFile (const juce::File&, juce::String& error) { error = "Not supported"; return false; }
    virtual juce::File getLoadedFile() const { return {}; }
    virtual void clearFile() {}
    virtual juce::String getStatusText() const { return {}; }   // short, plain words for the inspector
    virtual juce::String getDetailsText() const { return {}; }  // technical details (tooltip)
    virtual juce::String getWarningText() const { return {}; }  // a problem worth a warning icon (tooltip text)

    // The file the block should hold: set as soon as a load is requested, kept while it loads and when
    // the file is missing, so saving the state (DAW project, preset) never drops the model.
    void setRequestedFile (const juce::File& f)
    {
        const juce::SpinLock::ScopedLockType sl (requestedLock);
        requestedFile = f;
    }
    juce::File getRequestedFile() const
    {
        const juce::SpinLock::ScopedLockType sl (requestedLock);
        return requestedFile;
    }
    // Loaded file, or the requested one while it loads / when it is missing.
    juce::File getStateFile() const
    {
        const auto f = getLoadedFile();
        return f != juce::File() ? f : getRequestedFile();
    }
    bool isFileMissing() const
    {
        const auto r = getRequestedFile();
        return getLoadedFile() == juce::File() && r != juce::File() && ! r.existsAsFile();
    }

    // ---- tempo ---------------------------------------------------------------
    void setTransport (const Transport& t) noexcept { transport = t; } // audio thread

    // ---- params / state -------------------------------------------------------
    BlockParam& param (int index) const { return *params[(size_t) index]; }
    float p (int index) const noexcept { return params[(size_t) index]->get(); }

    BlockParam* findParam (const juce::String& paramId) const
    {
        for (auto& prm : params)
            if (prm->id == paramId)
                return prm.get();
        return nullptr;
    }

    juce::ValueTree toValueTree() const
    {
        juce::ValueTree v ("Block");
        v.setProperty ("type", typeId, nullptr);
        v.setProperty ("bypassed", bypassed.load(), nullptr);
        if (autoBypassed)
            v.setProperty ("autoBypassed", true, nullptr);
        if (hostBank >= 0)
            v.setProperty ("bank", hostBank, nullptr);
        if (modelName.isNotEmpty())
            v.setProperty ("model", modelName, nullptr);
        const auto f = getStateFile();
        if (f != juce::File())
            v.setProperty ("file", f.getFullPathName(), nullptr);
        for (auto& prm : params)
        {
            juce::ValueTree pv ("Param");
            pv.setProperty ("id", prm->id, nullptr);
            pv.setProperty ("value", prm->get(), nullptr);
            v.appendChild (pv, nullptr);
        }
        return v;
    }

    // Restores params and bypass. The file (if any) is returned so the caller can load it async.
    juce::String restoreFromValueTree (const juce::ValueTree& v)
    {
        bypassed.store ((bool) v.getProperty ("bypassed", false));
        autoBypassed = (bool) v.getProperty ("autoBypassed", false);
        hostBank = (int) v.getProperty ("bank", -1);
        if (v.hasProperty ("model")) // older presets: keep the default model name
            modelName = v.getProperty ("model").toString();
        for (auto pv : v)
            if (pv.hasType ("Param"))
                if (auto* prm = findParam (pv.getProperty ("id").toString()))
                    prm->set ((float) pv.getProperty ("value", prm->defaultValue));
        return v.getProperty ("file").toString();
    }

    const juce::String typeId;
    juce::String name;
    juce::Colour colour;
    juce::String modelName; // built-in model / voicing currently applied (message thread only)
    juce::String loadError; // why the last file load failed, "" if it worked (message thread only)
    std::atomic<bool> bypassed { false };
    // Cab blocks: bypassed by the plugin because the amp capture has its own cab (message thread).
    // Only for the status text now: a plain amp switches every Cab block back on.
    bool autoBypassed = false;
    // Automation bank the host sees this block's knobs in (see HostParams). Kept when the block is
    // moved or its model changes; -1 = none yet (message thread).
    int hostBank = -1;
    std::vector<std::unique_ptr<BlockParam>> params;

protected:
    virtual void prepare (const juce::dsp::ProcessSpec& spec) = 0;
    virtual void reset() {}
    virtual void process (juce::AudioBuffer<float>& buffer, int numSamples) = 0;

    BlockParam& addParam (juce::String paramId, juce::String paramName, float minV, float maxV, float defV,
                          juce::String unitSuffix = {}, float centre = -1.0f)
    {
        params.push_back (std::make_unique<BlockParam> (std::move (paramId), std::move (paramName),
                                                        minV, maxV, defV, std::move (unitSuffix), centre));
        return *params.back();
    }

    BlockParam& addToggle (juce::String paramId, juce::String paramName, bool defV)
    {
        params.push_back (std::make_unique<BlockParam> (std::move (paramId), std::move (paramName),
                                                        0.0f, 1.0f, defV ? 1.0f : 0.0f, juce::String(), -1.0f, true));
        return *params.back();
    }

    BlockParam& addHidden (juce::String paramId, float minV, float maxV, float defV)
    {
        auto& prm = addParam (paramId, paramId, minV, maxV, defV);
        prm.hidden = true;
        return prm;
    }

    static void sumToMono (juce::AudioBuffer<float>& buffer, int numSamples, float* dest)
    {
        auto* l = buffer.getReadPointer (0);
        auto* r = buffer.getReadPointer (1);
        for (int i = 0; i < numSamples; ++i)
            dest[i] = 0.5f * (l[i] + r[i]);
    }

    // ---- tempo sync ------------------------------------------------------------
    // Adds a "Sync" switch and a "Note" knob (1/1 ... 1/32). Blocks then ask isSynced() / syncedBeats().
    void addTempoSync (int defaultNote)
    {
        syncParam = (int) params.size();
        addToggle ("sync", "Sync", false);
        noteParam = (int) params.size();
        auto& n = addParam ("note", "Note", 0.0f, (float) (noteDivisionNames().size() - 1), (float) defaultNote);
        n.step = 1.0f;
        n.choices = noteDivisionNames();
    }
    bool isSynced() const noexcept { return syncParam >= 0 && p (syncParam) > 0.5f; }
    double syncedBeats() const noexcept { return noteDivisionBeats (juce::roundToInt (p (noteParam))); }
    double beatsToSeconds (double beats) const noexcept { return beats * 60.0 / juce::jmax (20.0, transport.bpm); }
    // LFO speed: the free knob, or one cycle per note division when synced
    float lfoRateHz (float freeHz) const noexcept { return isSynced() ? (float) (1.0 / beatsToSeconds (syncedBeats())) : freeHz; }
    // While the host plays, lock a synced LFO (phase 0..1) to the bar grid.
    void lockLfoPhase (float& phase) const noexcept
    {
        if (isSynced() && transport.playing)
        {
            const double cycles = transport.ppq / syncedBeats();
            phase = (float) (cycles - std::floor (cycles));
        }
    }

    double sampleRate = 48000.0;
    int maxBlockSize = 512;
    Transport transport;
    int syncParam = -1, noteParam = -1;

private:
    juce::AudioBuffer<float> dryBuffer;
    bool lastBypassed = false;
    mutable juce::SpinLock requestedLock;
    juce::File requestedFile;

    JUCE_DECLARE_NON_COPYABLE (Block)
};

using BlockPtr = std::shared_ptr<Block>;

} // namespace vfx
