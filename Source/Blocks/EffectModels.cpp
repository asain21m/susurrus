#include "EffectModels.h"
#include "../Pedals/PedalBlock.h"

namespace vfx
{

const std::vector<EffectModel>& getEffectModels()
{
    // The first model of each block type is its default (applied to newly added blocks).
    static const std::vector<EffectModel> models = []
    {
    std::vector<EffectModel> models {
        // ---- Cab: stock sim (lives in the IR cab block, used while no IR is loaded) ----
        { "Stock Cab Sim", "cab", "Cab", "Simple 4x12-style cab voicing - load an IR for the real thing",
          { { "sim", 1.0f } } },

        // ---- Drive (stock; NAM pedals come from your library / TONE3000) ----
        { "Tube Drive", "drive", "Drive", "Mid-hump tube-screamer style overdrive",
          { { "mode", 0.0f }, { "drive", 0.45f }, { "tone", 0.55f }, { "level", 0.0f }, { "mix", 1.0f } } },
        { "Transparent OD", "drive", "Drive", "Klon-style: clean blend, keeps the amp's character",
          { { "mode", 1.0f }, { "drive", 0.35f }, { "tone", 0.6f }, { "level", 2.0f }, { "mix", 1.0f } } },
        { "Distortion", "distortion", "Distortion", "Hard-clipping distortion pedal",
          { { "mode", 3.0f }, { "drive", 0.6f }, { "tone", 0.5f }, { "level", -6.0f }, { "mix", 1.0f } } },
        { "Fuzz", "distortion", "Distortion", "Thick, biased vintage fuzz",
          { { "mode", 2.0f }, { "drive", 0.7f }, { "tone", 0.45f }, { "level", -6.0f }, { "mix", 1.0f } } },
        { "High Gain Dist", "distortion", "Distortion", "Saturated, tight metal distortion",
          { { "mode", 3.0f }, { "drive", 0.92f }, { "tone", 0.62f }, { "level", -9.0f }, { "mix", 1.0f } } },
        { "Clean Boost", "boost", "Drive", "Transparent level boost",
          { { "gain", 6.0f }, { "tight", 20.0f } } },
        { "Tight Boost", "boost", "Drive", "Cuts lows before the amp - tighter high gain",
          { { "gain", 8.0f }, { "tight", 650.0f } } },
        { "Hot Boost", "boost", "Drive", "Big push into a crunch amp",
          { { "gain", 14.0f }, { "tight", 180.0f } } },

        // ---- Modulation ----
        { "Analog Chorus", "chorus", "Modulation", "Warm single-voice chorus",
          { { "mode", 0.0f }, { "rate", 0.8f }, { "depth", 0.4f }, { "delay", 7.0f }, { "mix", 0.5f }, { "width", 1.0f } } },
        { "Tri-Chorus", "chorus", "Modulation", "Three voices 120 degrees apart, lush and wide",
          { { "mode", 1.0f }, { "rate", 0.55f }, { "depth", 0.5f }, { "delay", 12.0f }, { "mix", 0.55f }, { "width", 1.0f } } },
        { "Jet Flanger", "flanger", "Modulation", "Classic swooshing flanger, high feedback",
          { { "mode", 0.0f }, { "rate", 0.2f }, { "depth", 0.8f }, { "manual", 2.5f }, { "feedback", 70.0f }, { "mix", 0.5f } } },
        { "Tape Flanger", "flanger", "Modulation", "Thru-zero tape flanging, deep notch",
          { { "mode", 1.0f }, { "rate", 0.12f }, { "depth", 0.9f }, { "manual", 3.0f }, { "feedback", 0.0f }, { "mix", 1.0f } } },
        { "4-Stage Phaser", "phaser", "Modulation", "Script-style vintage phaser",
          { { "rate", 0.45f }, { "depth", 0.6f }, { "feedback", 15.0f }, { "stages", 4.0f }, { "mix", 1.0f } } },
        { "8-Stage Phaser", "phaser", "Modulation", "Deeper, more vocal sweep",
          { { "rate", 0.35f }, { "depth", 0.75f }, { "feedback", 45.0f }, { "stages", 8.0f }, { "mix", 1.0f } } },
        { "Optical Tremolo", "tremolo", "Modulation", "Smooth photocell tremolo",
          { { "mode", 0.0f }, { "rate", 4.5f }, { "depth", 0.6f }, { "shape", 0.2f }, { "mix", 1.0f } } },
        { "Bias Tremolo", "tremolo", "Modulation", "Choppier, amp-style power tube tremolo",
          { { "mode", 1.0f }, { "rate", 5.5f }, { "depth", 0.7f }, { "shape", 0.6f }, { "mix", 1.0f } } },
        { "Harmonic Tremolo", "tremolo", "Modulation", "Lows and highs pulse against each other",
          { { "mode", 2.0f }, { "rate", 3.5f }, { "depth", 0.8f }, { "shape", 0.3f }, { "mix", 1.0f } } },
        { "Pitch Vibrato", "chorus", "Modulation", "100 % wet pitch wobble",
          { { "mode", 2.0f }, { "rate", 5.0f }, { "depth", 0.25f }, { "delay", 4.0f }, { "mix", 1.0f }, { "width", 0.0f } } },
        { "Rotary Slow", "rotary", "Modulation", "Rotating speaker, chorale speed",
          { { "fast", 0.0f }, { "balance", 0.5f }, { "drive", 0.2f }, { "width", 0.8f }, { "mix", 1.0f } } },
        { "Rotary Fast", "rotary", "Modulation", "Rotating speaker, tremolo speed",
          { { "fast", 1.0f }, { "balance", 0.55f }, { "drive", 0.3f }, { "width", 0.9f }, { "mix", 1.0f } } },

        // ---- Pitch (Archetype-style transpose / harmony) ----
        { "Transpose", "pitch", "Pitch", "Shift the guitar from here in the chain (for the whole rig use TRANSPOSE at the top)",
          { { "semis", 0.0f }, { "mix", 1.0f } } },
        { "Octave Down", "pitch", "Pitch", "Bass-like octave below",
          { { "semis", -12.0f }, { "mix", 1.0f } } },
        { "Octave Up", "pitch", "Pitch", "Octave above",
          { { "semis", 12.0f }, { "mix", 1.0f } } },
        { "Octave Doubler", "pitch", "Pitch", "Dry + octave below",
          { { "semis", -12.0f }, { "mix", 0.5f } } },
        { "Fifth Up", "pitch", "Pitch", "Dry + fifth above (power harmony)",
          { { "semis", 7.0f }, { "mix", 0.5f } } },
        { "Fourth Down", "pitch", "Pitch", "Dry + fourth below",
          { { "semis", -5.0f }, { "mix", 0.5f } } },
        { "Detune Doubler", "pitch", "Pitch", "Slightly detuned copy for width",
          { { "semis", 0.0f }, { "fine", -12.0f }, { "mix", 0.45f } } },

        // ---- Delay ----
        { "Digital", "delay", "Delay", "Clean, full-range repeats",
          { { "time", 380.0f }, { "feedback", 35.0f }, { "mix", 0.3f }, { "tone", 14000.0f }, { "lowcut", 60.0f },
            { "mod", 0.0f }, { "pingpong", 0.0f }, { "analog", 0.0f } } },
        { "Analog", "delay", "Delay", "Dark, saturated bucket-brigade style",
          { { "time", 350.0f }, { "feedback", 42.0f }, { "mix", 0.3f }, { "tone", 2800.0f }, { "lowcut", 120.0f },
            { "mod", 0.12f }, { "pingpong", 0.0f }, { "analog", 1.0f } } },
        { "Tape", "delay", "Delay", "Wow and flutter, worn top end",
          { { "time", 420.0f }, { "feedback", 40.0f }, { "mix", 0.3f }, { "tone", 4200.0f }, { "lowcut", 220.0f },
            { "mod", 0.5f }, { "pingpong", 0.0f }, { "analog", 1.0f } } },
        { "Ping-Pong", "delay", "Delay", "Repeats bounce left and right",
          { { "time", 400.0f }, { "feedback", 45.0f }, { "mix", 0.3f }, { "tone", 9000.0f }, { "lowcut", 100.0f },
            { "mod", 0.05f }, { "pingpong", 1.0f }, { "analog", 0.0f } } },
        { "Slapback", "delay", "Delay", "Single short echo - rockabilly / country",
          { { "time", 110.0f }, { "feedback", 8.0f }, { "mix", 0.35f }, { "tone", 5000.0f }, { "lowcut", 120.0f },
            { "mod", 0.05f }, { "pingpong", 0.0f }, { "analog", 1.0f } } },
        { "Ambient", "delay", "Delay", "Long, modulated, stereo wash",
          { { "time", 650.0f }, { "feedback", 58.0f }, { "mix", 0.25f }, { "tone", 3500.0f }, { "lowcut", 200.0f },
            { "mod", 0.3f }, { "pingpong", 1.0f }, { "analog", 1.0f } } },

        // ---- Reverb ----
        { "Hall", "reverb", "Reverb", "Big concert hall",
          { { "mix", 0.28f }, { "decay", 3.2f }, { "size", 0.85f }, { "predelay", 24.0f }, { "damping", 6000.0f },
            { "lowcut", 150.0f }, { "mod", 0.3f }, { "diffusion", 0.75f }, { "shimmer", 0.0f } } },
        { "Room", "reverb", "Reverb", "Small live room",
          { { "mix", 0.22f }, { "decay", 0.9f }, { "size", 0.3f }, { "predelay", 4.0f }, { "damping", 7000.0f },
            { "lowcut", 120.0f }, { "mod", 0.15f }, { "diffusion", 0.85f }, { "shimmer", 0.0f } } },
        { "Plate", "reverb", "Reverb", "Bright, dense studio plate",
          { { "mix", 0.25f }, { "decay", 2.0f }, { "size", 0.5f }, { "predelay", 0.0f }, { "damping", 10000.0f },
            { "lowcut", 180.0f }, { "mod", 0.2f }, { "diffusion", 1.0f }, { "shimmer", 0.0f } } },
        { "Spring", "reverb", "Reverb", "Boingy amp-style spring tank",
          { { "mix", 0.3f }, { "decay", 1.8f }, { "size", 0.18f }, { "predelay", 0.0f }, { "damping", 3800.0f },
            { "lowcut", 450.0f }, { "mod", 0.7f }, { "diffusion", 0.3f }, { "shimmer", 0.0f } } },
        { "Shimmer", "reverb", "Reverb", "Octave-up cascading ambience",
          { { "mix", 0.35f }, { "decay", 5.5f }, { "size", 0.9f }, { "predelay", 40.0f }, { "damping", 8000.0f },
            { "lowcut", 250.0f }, { "mod", 0.5f }, { "diffusion", 0.8f }, { "shimmer", 0.55f } } },
        { "Ambient", "reverb", "Reverb", "Huge, dark, endless pad",
          { { "mix", 0.4f }, { "decay", 9.0f }, { "size", 1.0f }, { "predelay", 60.0f }, { "damping", 5000.0f },
            { "lowcut", 200.0f }, { "mod", 0.6f }, { "diffusion", 0.9f }, { "shimmer", 0.0f } } },

        // ---- EQ ----
        { "Parametric", "eq", "EQ", "Flat 6-band parametric",
          {} },
        { "Mid Boost", "eq", "EQ", "Push the mids to cut through the mix",
          { { "lowcut", 90.0f }, { "lmfreq", 800.0f }, { "lowmid", 5.0f }, { "highcut", 12000.0f } } },
        { "Scoop", "eq", "EQ", "Scooped mids, big lows and highs",
          { { "low", 3.0f }, { "lmfreq", 500.0f }, { "lowmid", -5.0f }, { "high", 3.0f } } },
        { "Tight & Bright", "eq", "EQ", "Cleans up the low end, adds air",
          { { "lowcut", 120.0f }, { "high", 3.0f }, { "highcut", 9000.0f } } },
        { "Graphic", "geq", "EQ", "Flat 7-band graphic",
          {} },
        { "Graphic Smile", "geq", "EQ", "Classic V-shaped graphic curve",
          { { "b100", 4.0f }, { "b200", 2.0f }, { "b800", -3.0f }, { "b1600", -2.0f }, { "b6400", 4.0f } } },

        // ---- Dynamics ----
        { "VCA Compressor", "comp", "Dynamics", "Fast, punchy VCA compression",
          { { "mode", 0.0f } } },
        { "Optical Compressor", "comp", "Dynamics", "Smooth, program-dependent opto leveling",
          { { "mode", 1.0f }, { "threshold", -28.0f }, { "ratio", 4.0f }, { "attack", 15.0f }, { "release", 180.0f }, { "makeup", 7.0f } } },
        { "Studio Comp", "comp", "Dynamics", "Transparent leveling",
          { { "threshold", -18.0f }, { "ratio", 3.0f }, { "attack", 20.0f }, { "release", 200.0f }, { "makeup", 3.0f }, { "mix", 1.0f } } },
        { "Squash", "comp", "Dynamics", "Country-style squeeze, parallel blend",
          { { "threshold", -36.0f }, { "ratio", 10.0f }, { "attack", 2.0f }, { "release", 120.0f }, { "makeup", 12.0f }, { "mix", 0.8f } } },
    };
    // pedal models (Source/Pedals): one block type each
    for (auto& p : pedals::getPedals())
        models.push_back ({ p.name, p.typeId, p.category, p.info, p.preset });
    return models;
    }();
    return models;
}

std::vector<const EffectModel*> getModelsForCategory (const juce::String& category)
{
    std::vector<const EffectModel*> out;
    for (auto& m : getEffectModels())
        if (m.category == category)
            out.push_back (&m);
    return out;
}

const EffectModel* getDefaultModel (const juce::String& typeId)
{
    for (auto& m : getEffectModels())
        if (m.typeId == typeId)
            return &m;
    return nullptr;
}

const EffectModel* findModel (const juce::String& category, const juce::String& name)
{
    for (auto& m : getEffectModels())
        if (m.category == category && m.name == name)
            return &m;
    return nullptr;
}

void applyModelParams (Block& block, const EffectModel& model)
{
    for (auto& prm : block.params)
        if (prm->id != "sync" && prm->id != "note") // tempo sync is the player's choice, not the model's
            prm->set (prm->defaultValue);
    for (auto& [id, value] : model.values)
        if (auto* prm = block.findParam (id))
            prm->set (value);
    block.modelName = model.name;
}

} // namespace vfx
