#include "Chain.h"

#include "Blocks/EffectBlocks.h"
#include "Blocks/NamBlock.h"
#include "Blocks/EffectModels.h"
#include "Pedals/PedalBlock.h"

namespace vfx
{

const std::vector<BlockTypeInfo>& getBlockTypes()
{
    using S = BlockSource;
    static const std::vector<BlockTypeInfo> types = []
    {
    std::vector<BlockTypeInfo> types {
        { "nam_amp", "Amp (NAM)", "Amp", S::nam },
        { "cab", "Cab (IR)", "Cab", S::ir },
        { "drive", "Drive", "Drive", S::stock },
        { "boost", "Boost", "Drive", S::stock },
        { "nam_pedal", "Pedal (NAM)", "Drive", S::nam },
        { "distortion", "Distortion", "Distortion", S::stock },
        { "nam_dist", "Dist Pedal (NAM)", "Distortion", S::nam },
        { "chorus", "Chorus / Vibrato", "Modulation", S::stock },
        { "flanger", "Flanger", "Modulation", S::stock },
        { "phaser", "Phaser", "Modulation", S::stock },
        { "tremolo", "Tremolo", "Modulation", S::stock },
        { "rotary", "Rotary", "Modulation", S::stock },
        { "nam_mod", "Mod Pedal (NAM)", "Modulation", S::nam },
        { "pitch", "Pitch", "Pitch", S::stock },
        { "delay", "Delay", "Delay", S::stock },
        { "ir_delay", "Delay (IR)", "Delay", S::ir },
        { "nam_delay", "Delay Pedal (NAM)", "Delay", S::nam },
        { "reverb", "Reverb", "Reverb", S::stock },
        { "ir_reverb", "Reverb (IR)", "Reverb", S::ir },
        { "eq", "Parametric EQ", "EQ", S::stock },
        { "geq", "Graphic EQ", "EQ", S::stock },
        { "nam_eq", "EQ (NAM)", "EQ", S::nam },
        { "gate", "Noise Gate", "Dynamics", S::stock, false }, // older presets only: the rig has one global GATE
        { "comp", "Compressor", "Dynamics", S::stock },
        { "nam_dyn", "Comp (NAM)", "Dynamics", S::nam },
    };
    // pedal models: own block types, reached through the model selector
    for (auto& p : pedals::getPedals())
        types.push_back ({ p.typeId, p.name, p.category, S::stock, false });
    return types;
    }();
    return types;
}

static bool sourceAccepts (BlockSource s, const juce::File& f)
{
    if (s == BlockSource::nam) return f.hasFileExtension ("nam");
    if (s == BlockSource::ir)  return f.hasFileExtension ("wav;aif;aiff");
    return false;
}

juce::String typeForFileInCategory (const juce::String& category, const juce::File& f)
{
    for (auto& t : getBlockTypes())
        if (t.category == category && sourceAccepts (t.source, f))
            return t.typeId;
    return {};
}

bool categoryAcceptsFile (const juce::String& category, const juce::File& f)
{
    return typeForFileInCategory (category, f).isNotEmpty();
}

bool categoryTakesFiles (const juce::String& category)
{
    for (auto& t : getBlockTypes())
        if (t.category == category && t.source != BlockSource::stock)
            return true;
    return false;
}

bool categoryHasStock (const juce::String& category)
{
    for (auto& t : getBlockTypes())
        if (t.category == category && t.source == BlockSource::stock)
            return true;
    return category == "Cab"; // stock cab sim lives in the IR cab block
}

const BlockTypeInfo* findBlockType (const juce::String& typeId)
{
    for (auto& t : getBlockTypes())
        if (t.typeId == typeId)
            return &t;
    return nullptr;
}

const juce::StringArray& getCategories()
{
    static const juce::StringArray cats { "Amp", "Cab", "Drive", "Distortion", "Modulation", "Delay", "Reverb", "EQ", "Dynamics", "Pitch" };
    return cats;
}

juce::String getCategoryLabel (const juce::String& c)
{
    if (c == "Amp") return "Amp (NAM)";
    if (c == "Cab") return "Cab (IR)";
    if (c == "Drive") return "Drive / Boost";
    return c;
}

juce::String getCategoryShort (const juce::String& c)
{
    if (c == "Modulation") return "MOD";
    if (c == "Distortion") return "DIST";
    return c.toUpperCase();
}

static BlockPtr createRawBlock (const juce::String& typeId)
{
    if (typeId == "gate") return std::make_shared<GateBlock>();
    if (typeId == "comp") return std::make_shared<CompressorBlock>();
    if (typeId == "boost") return std::make_shared<BoostBlock>();
    if (typeId == "drive") return std::make_shared<DriveBlock>();
    if (typeId == "nam_pedal") return std::make_shared<NamBlock> (NamBlock::Pedal);
    if (typeId == "nam_dist") return std::make_shared<NamBlock> (NamBlock::Dist);
    if (typeId == "distortion") return std::make_shared<DriveBlock> ("distortion", "Distortion", juce::Colour (0xffb5532f));
    if (typeId == "nam_amp") return std::make_shared<NamBlock> (NamBlock::Amp);
    if (typeId == "nam_mod") return std::make_shared<NamBlock> (NamBlock::Mod);
    if (typeId == "nam_delay") return std::make_shared<NamBlock> (NamBlock::Delay);
    if (typeId == "nam_eq") return std::make_shared<NamBlock> (NamBlock::Eq);
    if (typeId == "nam_dyn") return std::make_shared<NamBlock> (NamBlock::Dyn);
    if (typeId == "flanger") return std::make_shared<FlangerBlock>();
    if (typeId == "phaser") return std::make_shared<PhaserBlock>();
    if (typeId == "tremolo") return std::make_shared<TremoloBlock>();
    if (typeId == "rotary") return std::make_shared<RotaryBlock>();
    if (typeId == "pitch") return std::make_shared<PitchBlock>();
    if (typeId == "ir_reverb") return std::make_shared<IrFxBlock> ("ir_reverb", "Reverb (IR)", juce::Colour (0xff7a56b0));
    if (typeId == "ir_delay") return std::make_shared<IrFxBlock> ("ir_delay", "Delay (IR)", juce::Colour (0xff369494));
    if (typeId == "cab") return std::make_shared<CabBlock>();
    if (typeId == "eq") return std::make_shared<EqBlock>();
    if (typeId == "geq") return std::make_shared<GraphicEqBlock>();
    if (typeId == "chorus") return std::make_shared<ChorusBlock>();
    if (typeId == "delay") return std::make_shared<DelayBlock>();
    if (typeId == "reverb") return std::make_shared<ReverbBlock>();
    return pedals::createPedal (typeId);
}

BlockPtr createBlock (const juce::String& typeId)
{
    auto b = createRawBlock (typeId);
    if (b != nullptr)
        if (auto* m = getDefaultModel (typeId))
            applyModelParams (*b, *m);
    return b;
}

Chain::Chain() = default;

Chain::~Chain()
{
    loader.removeAllJobs (true, 10000);
}

void Chain::prepare (const juce::dsp::ProcessSpec& newSpec)
{
    const juce::ScopedLock sl (uiLock);
    spec = newSpec;
    prepared = true;
    for (auto& b : uiList)
        b->prepareBlock (spec);
}

void Chain::process (juce::AudioBuffer<float>& buffer)
{
    const juce::SpinLock::ScopedTryLockType tl (audioLock);
    if (! tl.isLocked())
        return; // list is being swapped right now: pass through for one buffer

    const int total = buffer.getNumSamples();
    const int maxChunk = (int) spec.maximumBlockSize;

    for (int start = 0; start < total; start += maxChunk)
    {
        const int n = juce::jmin (maxChunk, total - start);
        float* chans[] = { buffer.getWritePointer (0, start), buffer.getWritePointer (1, start) };
        juce::AudioBuffer<float> chunk (chans, 2, n);
        for (auto& b : audioList)
        {
            b->setTransport (transport);
            b->processBlock (chunk, n);
        }
    }
}

void Chain::commit (BlockList newList)
{
    // Called with uiLock held.
    uiList = newList;
    {
        const juce::SpinLock::ScopedLockType sl (audioLock);
        std::swap (audioList, newList);
    }
    // newList now holds the old list and is released here, off the audio thread.
}

BlockPtr Chain::addBlock (const juce::String& typeId, int index)
{
    return insertBlock (createBlock (typeId), index);
}

BlockPtr Chain::replaceBlock (int index, const juce::String& typeId)
{
    auto block = createBlock (typeId);
    if (block == nullptr)
        return nullptr;
    {
        const juce::ScopedLock sl (uiLock);
        if (! juce::isPositiveAndBelow (index, (int) uiList.size()))
            return nullptr;
        if (prepared)
            block->prepareBlock (spec);
        auto list = uiList;
        block->hostBank = list[(size_t) index]->hostBank; // same slot: DAW automation keeps driving it
        list[(size_t) index] = block;
        commit (std::move (list));
    }
    if (onStructureChanged) onStructureChanged();
    return block;
}

BlockPtr Chain::duplicateBlock (int index)
{
    BlockPtr src;
    {
        const juce::ScopedLock sl (uiLock);
        if (! juce::isPositiveAndBelow (index, (int) uiList.size()))
            return nullptr;
        src = uiList[(size_t) index];
    }
    auto copy = createBlock (src->typeId);
    if (copy == nullptr)
        return nullptr;
    const auto file = copy->restoreFromValueTree (src->toValueTree());
    insertBlock (copy, index + 1);
    if (file.isNotEmpty() && juce::File (file).existsAsFile())
        loadFileAsync (copy, juce::File (file), [this, alive = std::weak_ptr<int> (aliveToken)] (bool, juce::String)
        {
            if (! alive.expired() && onStructureChanged)
                onStructureChanged();
        });
    return copy;
}

BlockPtr Chain::insertBlock (BlockPtr block, int index)
{
    if (block == nullptr)
        return nullptr;

    {
        const juce::ScopedLock sl (uiLock);
        if (prepared)
            block->prepareBlock (spec);

        auto list = uiList;
        if (index < 0 || index > (int) list.size())
            index = (int) list.size();
        list.insert (list.begin() + index, block);
        commit (std::move (list));
    }

    if (onStructureChanged) onStructureChanged();
    return block;
}

void Chain::removeBlock (int index)
{
    {
        const juce::ScopedLock sl (uiLock);
        if (! juce::isPositiveAndBelow (index, (int) uiList.size()))
            return;
        auto list = uiList;
        list.erase (list.begin() + index);
        commit (std::move (list));
    }
    if (onStructureChanged) onStructureChanged();
}

void Chain::moveBlock (int from, int to)
{
    {
        const juce::ScopedLock sl (uiLock);
        const int size = (int) uiList.size();
        if (! juce::isPositiveAndBelow (from, size))
            return;
        to = juce::jlimit (0, size - 1, to);
        if (from == to)
            return;
        auto list = uiList;
        auto b = list[(size_t) from];
        list.erase (list.begin() + from);
        list.insert (list.begin() + to, b);
        commit (std::move (list));
    }
    if (onStructureChanged) onStructureChanged();
}

void Chain::clear()
{
    {
        const juce::ScopedLock sl (uiLock);
        commit ({});
    }
    if (onStructureChanged) onStructureChanged();
}

Chain::BlockList Chain::getBlocks() const
{
    const juce::ScopedLock sl (uiLock);
    return uiList;
}

int Chain::indexOf (const Block* b) const
{
    const juce::ScopedLock sl (uiLock);
    for (size_t i = 0; i < uiList.size(); ++i)
        if (uiList[i].get() == b)
            return (int) i;
    return -1;
}

void Chain::loadFileAsync (BlockPtr block, const juce::File& file, std::function<void (bool, juce::String)> onDone,
                           bool keepOnFailure)
{
    if (block == nullptr)
        return;

    const auto previous = block->getLoadedFile();
    block->setRequestedFile (file);
    loader.addJob ([block, file, onDone, previous, keepOnFailure]
    {
        juce::String error;
        const bool ok = block->loadFile (file, error);
        juce::MessageManager::callAsync ([block, ok, error, onDone, previous, keepOnFailure]
        {
            block->loadError = ok ? juce::String() : (error.isNotEmpty() ? error : juce::String ("Could not load the file"));
            if (! ok && ! keepOnFailure)
                block->setRequestedFile (previous);
            if (onDone) onDone (ok, error);
        });
    });
}

juce::ValueTree Chain::toValueTree() const
{
    juce::ValueTree tree ("Chain");
    for (auto& b : getBlocks())
    {
        auto v = b->toValueTree();
        const juce::File f (v.getProperty ("file").toString());
        if (v.hasProperty ("file") && libraryRoot != juce::File() && f.isAChildOf (libraryRoot))
            v.setProperty ("libraryPath", f.getRelativePathFrom (libraryRoot).replaceCharacter ('\\', '/'), nullptr);
        tree.appendChild (v, nullptr);
    }
    return tree;
}

void Chain::fromValueTree (const juce::ValueTree& tree)
{
    BlockList list;
    std::vector<std::pair<BlockPtr, juce::File>> files;

    for (auto child : tree)
    {
        if (! child.hasType ("Block"))
            continue;
        auto block = createBlock (child.getProperty ("type").toString());
        if (block == nullptr)
            continue;
        const auto path = block->restoreFromValueTree (child);
        if (path.isNotEmpty())
        {
            juce::File f (path);
            // moved library: try the path relative to the current library folder
            const auto rel = child.getProperty ("libraryPath").toString();
            if (! f.existsAsFile() && rel.isNotEmpty() && libraryRoot != juce::File()
                && libraryRoot.getChildFile (rel).existsAsFile())
                f = libraryRoot.getChildFile (rel);
            block->setRequestedFile (f); // kept even if missing, so re-saving doesn't drop it
            files.emplace_back (block, f);
        }
        list.push_back (block);
    }

    {
        const juce::ScopedLock sl (uiLock);
        if (prepared)
            for (auto& b : list)
                b->prepareBlock (spec);
        commit (std::move (list));
    }

    for (auto& [block, file] : files)
        if (file.existsAsFile())
            loadFileAsync (block, file, [this, alive = std::weak_ptr<int> (aliveToken)] (bool, juce::String)
            {
                if (! alive.expired() && onStructureChanged)
                    onStructureChanged();
            }, true);

    if (onStructureChanged) onStructureChanged();
}

} // namespace vfx
