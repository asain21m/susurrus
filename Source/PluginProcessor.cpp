#include "PluginProcessor.h"
#include "PluginEditor.h"

VibeFXProcessor::VibeFXProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Global", createLayout())
{
    juce::PropertiesFile::Options opts;
    opts.applicationName = "VibeFX";
    opts.filenameSuffix = ".settings";
    opts.folderName = "VibeFX";
    opts.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (opts);
    tone3000 = std::make_unique<vfx::t3k::Client> (appProperties);

    inGainParam = apvts.getRawParameterValue ("input");
    outGainParam = apvts.getRawParameterValue ("output");
    inputModeParam = apvts.getRawParameterValue ("inputMode");
    bpmParam = apvts.getRawParameterValue ("bpm");
    transposeParam = apvts.getRawParameterValue ("transpose");
    gateOnParam = apvts.getRawParameterValue ("gateOn");
    gateThresholdParam = apvts.getRawParameterValue ("gateThreshold");
    chain.setLibraryRoot (getLibraryFolder());

    newPreset();
    hostParams = std::make_unique<vfx::HostParams> (*this, chain); // after the chain: binds to its blocks
    startTimerHz (30); // MIDI events from the audio thread
    transposer.setCleanChords (appProperties.getUserSettings()->getBoolValue ("transposeClean", true));
}

juce::AudioProcessorValueTreeState::ParameterLayout VibeFXProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "input", 1 }, "Input",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
                                                       NormalisableRange<float> (-36.0f, 12.0f, 0.1f), 0.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "inputMode", 1 }, "Input Channel",
                                                        StringArray { "Left (In 1)", "Right (In 2)", "Sum L+R" }, 0));
    // Used when the host does not send a tempo (standalone, some hosts while stopped).
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "bpm", 1 }, "Tempo (no host)",
                                                       NormalisableRange<float> (40.0f, 240.0f, 0.1f), 120.0f,
                                                       AudioParameterFloatAttributes().withLabel ("BPM")));
    // Whole-rig pitch shift (down-tuning without retuning the guitar), before the chain, after the tuner tap
    // One noise gate for the whole rig, at the input (before transpose and the chain)
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "gateOn", 1 }, "Gate", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "gateThreshold", 1 }, "Gate Threshold",
                                                       NormalisableRange<float> (-96.0f, -20.0f, 0.1f), -60.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "transpose", 1 }, "Transpose", -12, 12, 0,
                                                     AudioParameterIntAttributes().withLabel ("st")));
    return layout;
}

juce::File VibeFXProcessor::getLibraryFolder()
{
    auto* settings = appProperties.getUserSettings();
    juce::File dir (settings->getValue ("libraryFolder"));
    if (settings->getValue ("libraryFolder").isEmpty() || ! dir.isDirectory())
    {
        if (settings->getValue ("libraryFolder").isEmpty())
        {
            dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("VibeFX").getChildFile ("Library");
            settings->setValue ("libraryFolder", dir.getFullPathName());
            appProperties.saveIfNeeded();
        }
        dir.createDirectory();
    }
    return dir;
}

void VibeFXProcessor::loadDefaultChain()
{
    chain.clear();
    chain.addBlock ("boost")->bypassed = true;
    chain.addBlock ("nam_amp");
    chain.addBlock ("cab");
    chain.addBlock ("eq");
    chain.addBlock ("delay")->bypassed = true;
    chain.addBlock ("reverb");
    syncHostParams();
}

void VibeFXProcessor::syncHostParams()
{
    // blocks get their automation banks now, so a preset fingerprint taken right after is final
    if (hostParams != nullptr && juce::MessageManager::existsAndIsCurrentThread())
        hostParams->sync();
}

void VibeFXProcessor::newPreset()
{
    loadDefaultChain();
    resetScenes();
    {
        const juce::ScopedLock sl (presetLock);
        currentPreset = juce::File();
    }
    markPresetClean();
}

juce::File VibeFXProcessor::getCurrentPreset() const
{
    const juce::ScopedLock sl (presetLock);
    return currentPreset;
}

juce::String VibeFXProcessor::stateFingerprint()
{
    auto t = createStateTree();
    t.removeProperty ("preset", nullptr);
    t.removeProperty ("presetModified", nullptr);
    return t.toXmlString();
}

bool VibeFXProcessor::isPresetModified()
{
    return presetSnapshot.isEmpty() || stateFingerprint() != presetSnapshot;
}

bool VibeFXProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void VibeFXProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    samplesPerBlock = juce::jmax (32, samplesPerBlock);
    work.setSize (2, samplesPerBlock, false, true, false);
    inGain.reset (sampleRate, 0.02);
    outGain.reset (sampleRate, 0.02);
    inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inGainParam->load()));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outGainParam->load()));
    chain.prepare ({ sampleRate, (juce::uint32) samplesPerBlock, 2 });
    transposer.param (0).set (transposeParam->load());
    transposer.prepareBlock ({ sampleRate, (juce::uint32) samplesPerBlock, 2 });
    inputGate.prepareBlock ({ sampleRate, (juce::uint32) samplesPerBlock, 2 });
    tunerDecim = juce::jmax (1, juce::roundToInt (sampleRate / 12000.0));
    tunerRate.store (sampleRate / tunerDecim);
    muteGain.reset (sampleRate, 0.02);
    muteGain.setCurrentAndTargetValue (1.0f);
}

void VibeFXProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // MIDI: queue CC / program changes for the message thread, pass nothing on
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        MidiEvent ev;
        if (m.isController()) ev = { 0, m.getControllerNumber(), m.getControllerValue() };
        else if (m.isProgramChange()) ev = { 1, m.getProgramChangeNumber(), 0 };
        else continue;
        const auto w = midiFifo.write (1);
        if (w.blockSize1 > 0) midiQueue[(size_t) w.startIndex1] = ev;
        midiActivity.fetch_add (1, std::memory_order_relaxed);
    }
    midi.clear();

    const int numSamples = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();

    inGain.setTargetValue (juce::Decibels::decibelsToGain (inGainParam->load()));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (outGainParam->load()));
    const int mode = (int) inputModeParam->load();

    const int maxChunk = work.getNumSamples();
    float inPk = 0.0f, outPk = 0.0f;

    // ---- tempo / transport from the host (JUCE AudioPlayHead: VST3 ProcessContext, AU, etc.) ----
    vfx::Transport transport;
    transport.bpm = bpmParam->load();
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
        {
            if (const auto bpm = pos->getBpm(); bpm.hasValue() && *bpm >= 20.0 && *bpm <= 999.0)
            {
                transport.bpm = *bpm;
                transport.fromHost = true;
            }
            transport.playing = pos->getIsPlaying();
            if (const auto ppq = pos->getPpqPosition())
                transport.ppq = *ppq;
            else
                transport.playing = false; // no position: free-running LFOs
            if (const auto sig = pos->getTimeSignature())
            {
                transport.numerator = sig->numerator;
                transport.denominator = sig->denominator;
            }
        }
    currentBpm.store (transport.bpm);
    tempoFromHost.store (transport.fromHost);
    hostPlaying.store (transport.playing);
    const double ppqPerSample = transport.bpm / (60.0 * getSampleRate());

    for (int start = 0; start < numSamples; start += maxChunk)
    {
        const int n = juce::jmin (maxChunk, numSamples - start);

        // Guitar is mono: pick the input channel, then feed it to both sides of the chain.
        auto* m = work.getWritePointer (0);
        const float* inL = numIn > 0 ? buffer.getReadPointer (0, start) : nullptr;
        const float* inR = numIn > 1 ? buffer.getReadPointer (1, start) : inL;
        for (int i = 0; i < n; ++i)
        {
            float x = 0.0f;
            if (inL != nullptr)
                x = mode == 0 ? inL[i] : mode == 1 ? inR[i] : 0.5f * (inL[i] + inR[i]);
            x *= inGain.getNextValue();
            inPk = juce::jmax (inPk, std::abs (x));
            m[i] = x;
        }

        if (tunerActive.load (std::memory_order_relaxed))
        {
            // box-filter decimation: plenty for fundamentals up to ~1.5 kHz
            int wp = tunerWritePos.load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i)
            {
                tunerAcc += m[i];
                if (++tunerDecimCount >= tunerDecim)
                {
                    tunerRing[(size_t) wp] = tunerAcc / (float) tunerDecim;
                    wp = (wp + 1) & (tunerRingSize - 1);
                    tunerAcc = 0.0f;
                    tunerDecimCount = 0;
                }
            }
            tunerWritePos.store (wp, std::memory_order_release);
        }
        work.copyFrom (1, 0, work, 0, 0, n);

        float* chans[] = { work.getWritePointer (0), work.getWritePointer (1) };
        juce::AudioBuffer<float> chunk (chans, 2, n);
        if (gateOnParam->load() > 0.5f)
        {
            inputGate.param (0).set (gateThresholdParam->load());
            inputGate.processBlock (chunk, n);
        }
        // at 0 st the shifter fades itself out to the clean dry signal
        transposer.param (0).set (std::round (transposeParam->load()));
        transposer.processBlock (chunk, n);
        chain.setTransport (transport);
        chain.process (chunk);
        transport.ppq += n * ppqPerSample;

        auto* l = work.getWritePointer (0);
        auto* r = work.getWritePointer (1);
        muteGain.setTargetValue (tunerMute.load (std::memory_order_relaxed) ? 0.0f : 1.0f); // set only while the tuner is open
        for (int i = 0; i < n; ++i)
        {
            const float g = outGain.getNextValue() * muteGain.getNextValue();
            l[i] *= g;
            r[i] *= g;
            outPk = juce::jmax (outPk, std::abs (l[i]), std::abs (r[i]));
        }

        if (numOut >= 2)
        {
            buffer.copyFrom (0, start, work, 0, 0, n);
            buffer.copyFrom (1, start, work, 1, 0, n);
        }
        else if (numOut == 1)
        {
            buffer.copyFrom (0, start, work.getReadPointer (0), n, 0.5f);
            buffer.addFrom (0, start, work, 1, 0, n, 0.5f);
        }
    }

    for (int ch = numOut; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    inputPeak.store (juce::jmax (inPk, inputPeak.load() * 0.9f));
    outputPeak.store (juce::jmax (outPk, outputPeak.load() * 0.9f));
}

juce::ValueTree VibeFXProcessor::createStateTree()
{
    juce::ValueTree root ("VibeFX");
    root.setProperty ("version", 1, nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    chain.setLibraryRoot (getLibraryFolder());
    root.appendChild (chain.toValueTree(), nullptr);
    {
        const juce::ScopedLock sl (sceneLock);
        juce::ValueTree st ("Scenes");
        st.setProperty ("current", currentScene, nullptr);
        for (int i = 0; i < numScenes; ++i)
        {
            // the current scene is whatever plays now
            auto values = i == currentScene ? (scenes[(size_t) i].isValid() || anySceneUsedLocked() ? chainValues() : juce::ValueTree())
                                            : scenes[(size_t) i];
            if (! values.isValid()) continue;
            juce::ValueTree sc ("Scene");
            sc.setProperty ("index", i, nullptr);
            sc.appendChild (values.createCopy(), nullptr);
            st.appendChild (sc, nullptr);
        }
        if (st.getNumChildren() > 0)
            root.appendChild (st, nullptr);
    }
    return root;
}

void VibeFXProcessor::restoreStateTree (const juce::ValueTree& root)
{
    if (! root.hasType ("VibeFX"))
        return;
    auto global = root.getChildWithName (apvts.state.getType());
    if (global.isValid())
    {
        apvts.replaceState (global);
        // global params an older preset does not have go back to their defaults
        // (replaceState would keep whatever was set before, e.g. a transpose)
        for (auto* p : getParameters())
            if (auto* wp = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                if (! global.getChildWithProperty ("id", wp->paramID).isValid())
                    wp->setValueNotifyingHost (wp->getDefaultValue());
    }
    const bool hadGlobalGate = global.isValid() && global.getChildWithProperty ("id", "gateOn").isValid();
    auto chainTree = root.getChildWithName ("Chain");
    chain.setLibraryRoot (getLibraryFolder());
    if (chainTree.isValid())
        chain.fromValueTree (chainTree);

    // older presets: the NAM blocks' own input gate becomes the global gate
    for (auto& b : chain.getBlocks())
        if (b->typeId.startsWith ("nam_"))
            if (auto* g = b->findParam ("gate"); g != nullptr && g->get() > -95.5f)
            {
                if (! hadGlobalGate)
                {
                    if (auto* on = apvts.getParameter ("gateOn")) on->setValueNotifyingHost (1.0f);
                    if (auto* th = apvts.getParameter ("gateThreshold")) th->setValueNotifyingHost (th->convertTo0to1 (g->get()));
                }
                g->set (-96.0f);
            }

    {
        const juce::ScopedLock sl (sceneLock);
        for (auto& sc : scenes) sc = {};
        currentScene = 0;
        const auto st = root.getChildWithName ("Scenes");
        if (st.isValid())
        {
            currentScene = juce::jlimit (0, numScenes - 1, (int) st.getProperty ("current", 0));
            for (auto sc : st)
                if (const int i = (int) sc.getProperty ("index", -1); juce::isPositiveAndBelow (i, numScenes) && sc.getNumChildren() > 0)
                    scenes[(size_t) i] = sc.getChild (0).createCopy();
        }
    }
    syncHostParams();
}

void VibeFXProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = createStateTree();
    if (const auto p = getCurrentPreset(); p != juce::File())
        tree.setProperty ("preset", p.getFullPathName(), nullptr);
    tree.setProperty ("presetModified", isPresetModified(), nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void VibeFXProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        const auto tree = juce::ValueTree::fromXml (*xml);
        restoreStateTree (tree);
        {
            const juce::ScopedLock sl (presetLock);
            currentPreset = tree.hasProperty ("preset") ? juce::File (tree.getProperty ("preset").toString()) : juce::File();
        }
        if ((bool) tree.getProperty ("presetModified", true))
            presetSnapshot = {};
        else
            markPresetClean();
    }
}

juce::File VibeFXProcessor::getPresetFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("VibeFX").getChildFile ("Presets");
    dir.createDirectory();
    return dir;
}

bool VibeFXProcessor::savePreset (const juce::File& file)
{
    auto xml = createStateTree().createXml();
    if (xml == nullptr || ! xml->writeTo (file))
        return false;
    {
        const juce::ScopedLock sl (presetLock);
        currentPreset = file;
    }
    markPresetClean();
    return true;
}

bool VibeFXProcessor::loadPreset (const juce::File& file)
{
    if (auto xml = juce::XmlDocument::parse (file))
    {
        restoreStateTree (juce::ValueTree::fromXml (*xml));
        {
            const juce::ScopedLock sl (presetLock);
            currentPreset = file;
        }
        markPresetClean();
        return true;
    }
    return false;
}

juce::AudioProcessorEditor* VibeFXProcessor::createEditor()
{
    return new VibeFXEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VibeFXProcessor();
}

// ===========================================================================
// Scenes
// ===========================================================================
juce::ValueTree VibeFXProcessor::chainValues() const
{
    return chain.toValueTree();
}

bool VibeFXProcessor::anySceneUsedLocked() const
{
    for (auto& sc : scenes)
        if (sc.isValid()) return true;
    return false;
}

bool VibeFXProcessor::sceneUsed (int index) const
{
    const juce::ScopedLock sl (sceneLock);
    if (! juce::isPositiveAndBelow (index, numScenes)) return false;
    return index == currentScene || scenes[(size_t) index].isValid();
}

void VibeFXProcessor::resetScenes()
{
    const juce::ScopedLock sl (sceneLock);
    for (auto& sc : scenes) sc = {};
    currentScene = 0;
}

// Same blocks in the same order (and the same files when exactOnly): copy knobs, switches and
// model names over. Otherwise, without exactOnly, blocks that still match by position and type.
bool VibeFXProcessor::applyChainValues (const juce::ValueTree& chainTree, bool exactOnly)
{
    const auto blocks = chain.getBlocks();
    std::vector<juce::ValueTree> kids;
    for (auto c : chainTree)
        if (c.hasType ("Block")) kids.push_back (c);
    bool exact = kids.size() == blocks.size();
    for (size_t i = 0; exact && i < kids.size(); ++i)
    {
        const auto f = blocks[i]->getStateFile();
        const auto kidFile = kids[i].getProperty ("file").toString();
        exact = kids[i].getProperty ("type").toString() == blocks[i]->typeId
             && (f == juce::File() ? kidFile.isEmpty() : kidFile == f.getFullPathName());
    }
    if (exactOnly && ! exact)
        return false;
    for (size_t i = 0; i < juce::jmin (kids.size(), blocks.size()); ++i)
        if (kids[i].getProperty ("type").toString() == blocks[i]->typeId)
            blocks[i]->restoreFromValueTree (kids[i]); // the file part is ignored here
    stateVersion.fetch_add (1);
    return true;
}

void VibeFXProcessor::selectScene (int index)
{
    if (! juce::isPositiveAndBelow (index, numScenes))
        return;
    juce::ValueTree target;
    {
        const juce::ScopedLock sl (sceneLock);
        if (index == currentScene)
            return;
        scenes[(size_t) currentScene] = chainValues(); // keep what you changed in the scene you leave
        currentScene = index;
        target = scenes[(size_t) index];
        if (! target.isValid())
            scenes[(size_t) index] = chainValues(); // a new scene starts as a copy of the last one
    }
    if (target.isValid())
        applyChainValues (target, false);
    stateVersion.fetch_add (1);
}

bool VibeFXProcessor::applyState (const juce::ValueTree& root)
{
    const auto chainTree = root.getChildWithName ("Chain");
    if (chainTree.isValid() && applyChainValues (chainTree, true))
    {
        if (auto global = root.getChildWithName (apvts.state.getType()); global.isValid())
            apvts.replaceState (global.createCopy());
        const juce::ScopedLock sl (sceneLock);
        for (auto& sc : scenes) sc = {};
        currentScene = 0;
        if (const auto st = root.getChildWithName ("Scenes"); st.isValid())
        {
            currentScene = juce::jlimit (0, numScenes - 1, (int) st.getProperty ("current", 0));
            for (auto sc : st)
                if (const int i = (int) sc.getProperty ("index", -1); juce::isPositiveAndBelow (i, numScenes) && sc.getNumChildren() > 0)
                    scenes[(size_t) i] = sc.getChild (0).createCopy();
        }
        return true;
    }
    restoreStateTree (root);
    return false;
}

// ===========================================================================
// MIDI
// ===========================================================================
int VibeFXProcessor::getMidiCC (const char* key, int fallback)
{
    return appProperties.getUserSettings()->getIntValue (key, fallback);
}

void VibeFXProcessor::clearBlockMidi()
{
    appProperties.getUserSettings()->removeValue ("midiBypass");
    appProperties.saveIfNeeded();
}

void VibeFXProcessor::loadPresetIndex (int index)
{
    juce::Array<juce::File> files;
    for (const auto& e : juce::RangedDirectoryIterator (getPresetFolder(), false, "*.vfx"))
        files.add (e.getFile());
    files.sort();
    if (juce::isPositiveAndBelow (index, files.size()))
        loadPreset (files[index]);
}

void VibeFXProcessor::stepPreset (int dir)
{
    juce::Array<juce::File> files;
    for (const auto& e : juce::RangedDirectoryIterator (getPresetFolder(), false, "*.vfx"))
        files.add (e.getFile());
    files.sort();
    if (files.isEmpty()) return;
    const int cur = files.indexOf (getCurrentPreset());
    const int next = cur < 0 ? (dir > 0 ? 0 : files.size() - 1) : (cur + dir + files.size()) % files.size();
    loadPreset (files[next]);
}

void VibeFXProcessor::timerCallback()
{
    auto* settings = appProperties.getUserSettings();
    const int n = midiFifo.getNumReady();
    if (n == 0) return;
    const auto r = midiFifo.read (n);
    std::vector<MidiEvent> events;
    for (int i = 0; i < r.blockSize1; ++i) events.push_back (midiQueue[(size_t) (r.startIndex1 + i)]);
    for (int i = 0; i < r.blockSize2; ++i) events.push_back (midiQueue[(size_t) (r.startIndex2 + i)]);

    for (auto& ev : events)
    {
        if (ev.type == 1)
        {
            lastMidiText = "PC " + juce::String (ev.number);
            if (settings->getBoolValue ("midiProgramChange", true))
                loadPresetIndex (ev.number);
            continue;
        }
        lastMidiText = "CC " + juce::String (ev.number) + " = " + juce::String (ev.value);

        // MIDI learn: the next CC becomes the control
        if (const int learn = learnTarget.exchange (MidiLearn::none); learn != MidiLearn::none)
        {
            if (learn == MidiLearn::sceneCC) settings->setValue ("midiSceneCC", ev.number);
            if (learn == MidiLearn::prevCC)  settings->setValue ("midiPrevCC", ev.number);
            if (learn == MidiLearn::nextCC)  settings->setValue ("midiNextCC", ev.number);
            if (learn == MidiLearn::bypassCC && learnBlock >= 0)
            {
                auto map = juce::StringArray::fromTokens (settings->getValue ("midiBypass"), ",", {});
                for (int i = map.size(); --i >= 0;) // one CC -> one block
                    if (map[i].upToFirstOccurrenceOf (":", false, false).getIntValue() == ev.number) map.remove (i);
                map.add (juce::String (ev.number) + ":" + juce::String (learnBlock));
                settings->setValue ("midiBypass", map.joinIntoString (","));
            }
            appProperties.saveIfNeeded();
            continue;
        }

        if (ev.number == getMidiCC ("midiSceneCC", 69))
            selectScene (juce::jlimit (0, numScenes - 1, ev.value));
        else if (ev.number == getMidiCC ("midiPrevCC", 80) && ev.value >= 64)
            onPresetStep ? onPresetStep (-1) : stepPreset (-1);
        else if (ev.number == getMidiCC ("midiNextCC", 81) && ev.value >= 64)
            onPresetStep ? onPresetStep (1) : stepPreset (1);
        else
            for (auto& item : juce::StringArray::fromTokens (settings->getValue ("midiBypass"), ",", {}))
                if (item.upToFirstOccurrenceOf (":", false, false).getIntValue() == ev.number)
                {
                    const auto blocks = chain.getBlocks();
                    const int bi = item.fromFirstOccurrenceOf (":", false, false).getIntValue();
                    if (juce::isPositiveAndBelow (bi, (int) blocks.size()))
                    {
                        blocks[(size_t) bi]->bypassed.store (ev.value < 64); // pedal-style: on >= 64
                        stateVersion.fetch_add (1);
                    }
                }
    }
}
