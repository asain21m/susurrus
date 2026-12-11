#pragma once

#include "Blocks/Block.h"

namespace vfx
{

// Where a block's sound comes from: built-in DSP, a NAM capture or an impulse response.
enum class BlockSource { stock, nam, ir };

struct BlockTypeInfo
{
    juce::String typeId, displayName, category;
    BlockSource source = BlockSource::stock;
    bool listed = true; // false: pedal models, reached through the model selector only
};

const std::vector<BlockTypeInfo>& getBlockTypes();
const BlockTypeInfo* findBlockType (const juce::String& typeId);

// Slot <-> file mapping. Every category can hold stock blocks and, where it makes sense,
// capture blocks: .nam (Amp, Drive, Modulation, Delay, EQ, Dynamics) and IR .wav (Cab, Delay, Reverb).
bool categoryAcceptsFile (const juce::String& category, const juce::File& f);
juce::String typeForFileInCategory (const juce::String& category, const juce::File& f); // "" if none
bool categoryHasStock (const juce::String& category);
bool categoryTakesFiles (const juce::String& category); // false for stock-only slots (Pitch)
// Categories in signal-chain order: Amp, Cab, Drive, Modulation, Delay, Reverb, EQ, Dynamics
const juce::StringArray& getCategories();
juce::String getCategoryLabel (const juce::String& category); // e.g. "Drive / Boost"
juce::String getCategoryShort (const juce::String& category); // e.g. "DRIVE"
BlockPtr createBlock (const juce::String& typeId); // new blocks get their category's default model

// Ordered list of blocks. Structure edits happen on the message thread and are
// published to the audio thread by swapping the list under a spin lock.
class Chain
{
public:
    using BlockList = std::vector<BlockPtr>;

    Chain();
    ~Chain();

    // non-realtime
    void prepare (const juce::dsp::ProcessSpec& spec);
    // realtime
    void process (juce::AudioBuffer<float>& buffer);
    void setTransport (const Transport& t) noexcept { transport = t; } // audio thread, before process()

    // message thread
    BlockPtr addBlock (const juce::String& typeId, int index = -1);
    BlockPtr insertBlock (BlockPtr block, int index = -1);
    BlockPtr replaceBlock (int index, const juce::String& typeId); // new block of another type, same slot
    BlockPtr duplicateBlock (int index);                           // copy (params, model, file) after it
    void removeBlock (int index);
    void moveBlock (int from, int to);
    void clear();
    BlockList getBlocks() const;
    int indexOf (const Block* b) const;

    // Loads a file into a block on a background thread; onDone is called on the message thread.
    // The block remembers the file at once (see Block::setRequestedFile). If the load fails it goes
    // back to what it had, unless keepOnFailure (state restore: keep the path so it is not lost).
    void loadFileAsync (BlockPtr block, const juce::File& file, std::function<void (bool, juce::String)> onDone = {},
                        bool keepOnFailure = false);

    // Library folder: files inside it are also stored relative to it, so projects and presets still
    // find their models after the library moves (other PC, OneDrive path, new drive letter).
    void setLibraryRoot (const juce::File& root) { libraryRoot = root; }

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree& tree);

    std::function<void()> onStructureChanged; // message thread

private:
    void commit (BlockList newList);

    mutable juce::CriticalSection uiLock;
    BlockList uiList;

    juce::SpinLock audioLock;
    BlockList audioList;

    juce::dsp::ProcessSpec spec { 48000.0, 512, 2 };
    Transport transport;
    juce::File libraryRoot;
    bool prepared = false;
    std::shared_ptr<int> aliveToken = std::make_shared<int> (0);

    juce::ThreadPool loader { juce::ThreadPoolOptions{}.withThreadName ("Susurrus loader").withNumberOfThreads (1) };
};

} // namespace vfx
