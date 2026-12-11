#pragma once

#include "Chain.h"

#include <array>

namespace vfx
{

// Host automation for the blocks (pedals, amp, cab...).
//
// A host needs a fixed parameter list, while the chain changes all the time. So the plugin publishes a
// fixed set of "banks": bank N = "On" + up to knobsPerBank knobs. Every block in the chain owns one bank
// (Block::hostBank, saved with the state), keeps it when it is moved, and passes it on when its model
// changes. The parameters take the block's names ("03 Tube Screamer: Drive"), so the DAW's automation
// lanes say what they drive.
//
// Host -> block: SlotParam::setValue writes the block's atomic param (any thread).
// Block -> host: knobs turned in the plugin's own UI are polled on the message thread and reported with
// a gesture, so touch / latch / write automation records them.
class HostParams : private juce::Timer
{
public:
    static constexpr int numBanks = 16;
    static constexpr int knobsPerBank = 12;

    HostParams (juce::AudioProcessor& processor, Chain& chain);
    ~HostParams() override;

    // message thread: give banks to new blocks, follow the chain (also called by the timer)
    void sync();

    class SlotParam;

private:
    void timerCallback() override;

    struct Bank
    {
        BlockPtr block;                      // message thread
        juce::String title;                  // block name the parameters carry
        SlotParam* on = nullptr;
        std::array<SlotParam*, knobsPerBank> knobs {};
    };

    juce::AudioProcessor& processor;
    Chain& chain;
    std::array<Bank, numBanks> banks;
    std::vector<std::pair<BlockPtr, juce::uint32>> retired; // unbound blocks kept alive a moment (audio thread)
};

} // namespace vfx
