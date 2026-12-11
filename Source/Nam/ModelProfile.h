#pragma once

#include <juce_core/juce_core.h>

#include <map>
#include <memory>
#include <optional>

namespace nam { class DSP; struct dspData; }

namespace vfx
{

// Three-way answer: unknown (= auto / not decided), no, yes.
enum class Tri { unknown = 0, no = 1, yes = 2 };

// What the .nam file says about itself ("metadata" block) plus the TONE3000 tone.json next to it.
struct ModelMetadata
{
    std::optional<double> loudness;       // dB, measured by the NAM trainer
    std::optional<double> inputLevelDbu;  // dBu RMS for 0 dBFS peak sine at the interface input
    std::optional<double> outputLevelDbu;
    juce::String gearType;  // amp, pedal, pedal_amp, amp_cab, amp_pedal_cab, preamp, studio
    juce::String toneType;  // clean, overdrive, crunch, hi_gain, fuzz
    juce::String name, gearMake, gearModel;
    juce::String t3kGear;   // TONE3000 gear: amp, amp-cab, full-rig, pedal, outboard
    juce::StringArray t3kTags;
    double sampleRate = -1.0;
};

// What the test signals measured (see analyseModel).
struct ModelAnalysis
{
    bool valid = false;
    float loudnessDb = 0.0f;   // output RMS for the plucked-string test signal (calibrated to the NAM scale)
    float hfRolloffDb = 0.0f;  // transfer 6-9 kHz relative to 1.2-3 kHz (pink noise): very negative = cab
    float tailMs = 0.0f;       // burst response length down to -45 dB / noise floor
    int echoes = 0;            // separate bumps in the burst response (delay repeats)
    float lateDb = -100.0f;    // burst energy after 30 ms relative to the first 30 ms
    float noiseDb = -200.0f;   // output with a silent input
    float analysisMs = 0.0f;   // how long the analysis took
};

// Manual corrections the user made for one model. Kept apart from the cache (never thrown away) and
// stamped so a later server sync can merge them (last writer wins).
struct ModelOverrides
{
    std::optional<float> trimDb;  // added on top of the automatic level
    Tri cab = Tri::unknown;       // unknown = trust the detection
    Tri effects = Tri::unknown;
    juce::int64 updatedMs = 0;
    bool isEmpty() const noexcept { return ! trimDb.has_value() && cab == Tri::unknown && effects == Tri::unknown; }
};

struct ModelProfile
{
    juce::String hash; // SHA-256 of the file
    ModelMetadata meta;
    ModelAnalysis analysis;
    ModelOverrides overrides;

    // automatic decisions (no overrides) and why
    Tri autoCab = Tri::unknown, autoEffects = Tri::unknown;
    juce::String cabReason, fxReason;

    bool isValid() const noexcept { return hash.isNotEmpty(); }
    bool hasCab() const noexcept { return overrides.cab != Tri::unknown ? overrides.cab == Tri::yes : autoCab == Tri::yes; }
    bool hasEffects() const noexcept { return overrides.effects != Tri::unknown ? overrides.effects == Tri::yes : autoEffects == Tri::yes; }
    bool cabDecided() const noexcept { return overrides.cab != Tri::unknown || autoCab != Tri::unknown; }

    // Loudness used for levelling (measured, else the file's own), and the gain that brings it to target.
    std::optional<float> loudnessDb() const;
    std::optional<float> normalisationDb (float targetDb) const;

    juce::String summary() const;         // technical: what was detected and why (tooltip)
    juce::String friendlySummary() const; // plain words for the inspector status line
    void decide();                // fills autoCab / autoEffects from meta + analysis
};

// Runs test signals through a freshly loaded model (not used by the audio thread yet). Leaves the model
// reset at analysisRate; the caller resets it to the session rate afterwards.
ModelAnalysis analyseModel (nam::DSP& model, double analysisRate);

// Reads the metadata block and tone.json (if the file came from TONE3000).
ModelMetadata readMetadata (const nam::dspData& conf, const juce::File& file);

// Cache of analyses (by file hash) + the user's manual overrides. Thread safe.
//   %APPDATA%/VibeFX/Cache/ModelProfiles.json  - analyses, can be deleted any time
//   %APPDATA%/VibeFX/ModelOverrides.json       - manual corrections, kept
class ModelProfileStore
{
public:
    static ModelProfileStore& instance();

    // Hash -> cached analysis, or runs it (on the calling thread) and caches it. Overrides are applied.
    ModelProfile resolve (const juce::File& file, nam::DSP& model, const nam::dspData& conf);

    ModelOverrides getOverrides (const juce::String& hash) const;
    void setOverrides (const juce::String& hash, ModelOverrides ov, const juce::String& fileName = {});
    void forgetAnalysis (const juce::String& hash); // next load measures again

    // ---- future server sync (not wired to a server yet) ----------------------------------------
    // Overrides changed after sinceMs, as { hash: { trimDb, cab, effects, updatedMs } }.
    juce::var exportOverrides (juce::int64 sinceMs = 0) const;
    // Merges overrides from elsewhere; a newer updatedMs wins. Returns how many changed.
    int mergeOverrides (const juce::var& remote);

    static juce::String hashFile (const juce::File& f);
    static constexpr int analyserVersion = 1; // bump when the measurement changes: old cache is ignored

    // where the files live (tests point this elsewhere)
    void setFolders (const juce::File& cacheFile, const juce::File& overridesFile);

private:
    ModelProfileStore();
    void loadLocked();
    void saveCacheLocked() const;
    void saveOverridesLocked() const;

    mutable juce::CriticalSection lock;
    bool loaded = false;
    juce::File cacheFile, overridesFile;
    juce::DynamicObject::Ptr cache;     // hash -> analysis + meta decisions
    juce::DynamicObject::Ptr overrides; // hash -> overrides
    std::map<juce::String, juce::String> hashMemo; // "path|size|mtime" -> hash
};

namespace namutil
{
// Registers every NAM architecture (the static library drops the self-registering objects).
void ensureArchitectures();
}

} // namespace vfx
