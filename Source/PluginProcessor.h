#pragma once

#include "Chain.h"
#include "Tone3000/Tone3000Client.h"
#include "HostParams.h"
#include "Blocks/EffectBlocks.h"

class VibeFXProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    VibeFXProcessor();
    ~VibeFXProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Susurrus"; }
    bool acceptsMidi() const override { return true; } // presets, scenes and bypass from a MIDI controller
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // presets (same format as plugin state)
    juce::ValueTree createStateTree();
    void restoreStateTree (const juce::ValueTree& tree);
    bool savePreset (const juce::File& file);   // also makes it the current preset
    bool loadPreset (const juce::File& file);   // also makes it the current preset
    static juce::File getPresetFolder();

    void loadDefaultChain();
    void newPreset();                           // default chain, no current preset
    void syncHostParams();                      // automation banks follow the chain now (message thread)

    // Current preset (message thread). Kept in the plugin state, so a DAW project reopens with its name.
    juce::File getCurrentPreset() const;
    // true when the sound differs from the last load / save of the current preset (or from New)
    bool isPresetModified();

    // ---- scenes: up to 8 states of the knobs and on/off switches inside one preset (message thread)
    static constexpr int numScenes = 8;
    void selectScene (int index);              // remembers the current scene, then applies `index`
    int getCurrentScene() const { return currentScene; }
    bool sceneUsed (int index) const;
    // knobs / bypass / globals from a state tree without reloading models when the chain has the
    // same blocks and files; otherwise a full restore. For undo. Returns true on the fast path.
    bool applyState (const juce::ValueTree& root);
    std::atomic<int> stateVersion { 0 };       // bumped when knobs change behind the editor's back (scene, MIDI)

    // ---- MIDI (settings are global, in appProperties) -----------------------------------------
    struct MidiLearn { enum Target { none, sceneCC, prevCC, nextCC, bypassCC }; };
    void startMidiLearn (int target, int blockIndex = -1) { learnBlock = blockIndex; learnTarget.store (target); }
    void clearBlockMidi();
    int getMidiCC (const char* key, int fallback);
    std::atomic<int> midiActivity { 0 };       // counts incoming messages (the editor's MIDI light)
    std::atomic<int> learnTarget { MidiLearn::none };
    juce::String lastMidiText;                  // "CC 69 = 2" (message thread)
    std::function<void (int dir)> onPresetStep; // set by the editor; without one the processor steps itself
    void stepPreset (int dir);
    void setTransposeClean (bool clean)
    {
        transposer.setCleanChords (clean);
        appProperties.getUserSettings()->setValue ("transposeClean", clean);
    }
    void loadPresetIndex (int index);

    vfx::Chain chain;
    juce::AudioProcessorValueTreeState apvts;
    juce::ApplicationProperties appProperties;
    std::unique_ptr<vfx::t3k::Client> tone3000; // after appProperties: destroyed before it
    std::unique_ptr<vfx::HostParams> hostParams; // DAW automation of the blocks' knobs

    // Folder with the user's captures/IRs (TONE3000 downloads go to <folder>/TONE3000).
    // Defaults to Documents/VibeFX/Library.
    juce::File getLibraryFolder();

private:
    juce::String stateFingerprint();            // chain + global params, without the preset bookkeeping
    void markPresetClean() { presetSnapshot = stateFingerprint(); }
    mutable juce::CriticalSection presetLock;
    juce::File currentPreset;                   // guarded by presetLock
    juce::String presetSnapshot;                // fingerprint at the last load / save ("" = always modified)

public:
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };
    // Tempo the blocks use right now (host BPM, or the "bpm" parameter when the host gives none)
    std::atomic<double> currentBpm { 120.0 };
    std::atomic<bool> tempoFromHost { false }, hostPlaying { false };

    // ---- tuner: the input (after the input gain) decimated to ~12 kHz in a ring buffer the editor reads
    static constexpr int tunerRingSize = 8192; // power of two
    std::atomic<bool> tunerActive { false }, tunerMute { false };
    std::array<float, tunerRingSize> tunerRing {};
    std::atomic<int> tunerWritePos { 0 };
    std::atomic<double> tunerRate { 12000.0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;              // MIDI events -> presets / scenes / bypass
    juce::ValueTree chainValues() const;        // the chain as a tree (for scenes)
    bool applyChainValues (const juce::ValueTree& chainTree, bool exactOnly);
    void resetScenes();
    bool anySceneUsedLocked() const;

    mutable juce::CriticalSection sceneLock;
    std::array<juce::ValueTree, numScenes> scenes;
    int currentScene = 0;
    int learnBlock = -1;

    struct MidiEvent { int type = 0, number = 0, value = 0; }; // type 0 = CC, 1 = program change
    std::array<MidiEvent, 128> midiQueue {};
    juce::AbstractFifo midiFifo { 128 };

    juce::AudioBuffer<float> work;
    juce::SmoothedValue<float> inGain, outGain;
    std::atomic<float>* inGainParam = nullptr;
    std::atomic<float>* outGainParam = nullptr;
    std::atomic<float>* inputModeParam = nullptr;
    std::atomic<float>* bpmParam = nullptr;
    std::atomic<float>* transposeParam = nullptr;
    vfx::PitchBlock transposer;                 // global TRANSPOSE, runs before the chain
    std::atomic<float>* gateOnParam = nullptr;
    std::atomic<float>* gateThresholdParam = nullptr;
    vfx::GateBlock inputGate;                   // global GATE, before the transpose
    int tunerDecim = 4, tunerDecimCount = 0;
    float tunerAcc = 0.0f;
    juce::SmoothedValue<float> muteGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VibeFXProcessor)
};
