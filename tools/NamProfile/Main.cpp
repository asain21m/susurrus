// Runs the NAM model analyser over .nam files and prints one CSV line per model.
//   VibeFXNamProfile <folder-or-file> [...]
#include <juce_core/juce_core.h>

#include "Nam/ModelProfile.h"

#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"

#include <filesystem>
#include <iostream>

namespace
{
juce::String opt (const std::optional<double>& v) { return v ? juce::String (*v, 2) : juce::String(); }
const char* tri (vfx::Tri t) { return t == vfx::Tri::yes ? "yes" : t == vfx::Tri::no ? "no" : "?"; }
juce::String q (juce::String s) { return "\"" + s.replace ("\"", "'") + "\""; }
}

int main (int argc, char* argv[])
{
    juce::Array<juce::File> files;
    for (int i = 1; i < argc; ++i)
    {
        const juce::File f (juce::String::fromUTF8 (argv[i]));
        if (f.isDirectory()) files.addArray (f.findChildFiles (juce::File::findFiles, true, "*.nam"));
        else if (f.existsAsFile()) files.add (f);
    }
    if (files.isEmpty())
    {
        std::cerr << "usage: VibeFXNamProfile <folder-or-.nam> [...]\n";
        return 1;
    }

    vfx::namutil::ensureArchitectures();
    std::cout << "file,folder,gear_type,tone_type,t3k_gear,sr,meta_loud,meas_loud,diff,hf_rolloff,tail_ms,late_db,echoes,noise_db,ms,cab,cab_reason,fx,fx_reason\n";
    for (auto& f : files)
    {
        try
        {
            nam::dspData conf;
            auto model = nam::get_dsp (std::filesystem::path (f.getFullPathName().toWideCharPointer()), conf);
            if (model == nullptr) continue;
            if (auto* slim = dynamic_cast<nam::SlimmableModel*> (model.get())) slim->SetSlimmableSize (1.0);

            vfx::ModelProfile p;
            p.hash = "x";
            p.meta = vfx::readMetadata (conf, f);
            p.analysis = vfx::analyseModel (*model, p.meta.sampleRate > 0 ? p.meta.sampleRate : 48000.0);
            p.decide();
            const auto& a = p.analysis;
            juce::String line;
            line << q (f.getFileNameWithoutExtension()) << "," << q (f.getParentDirectory().getFileName()) << ","
                 << p.meta.gearType << "," << p.meta.toneType << "," << p.meta.t3kGear << "," << p.meta.sampleRate << ","
                 << opt (p.meta.loudness) << "," << juce::String (a.loudnessDb, 2) << ","
                 << (p.meta.loudness ? juce::String (a.loudnessDb - *p.meta.loudness, 2) : juce::String()) << ","
                 << juce::String (a.hfRolloffDb, 1) << "," << juce::String (a.tailMs, 0) << "," << juce::String (a.lateDb, 1) << "," << a.echoes << ","
                 << juce::String (a.noiseDb, 1) << "," << juce::String (a.analysisMs, 0) << ","
                 << tri (p.autoCab) << "," << q (p.cabReason) << "," << tri (p.autoEffects) << "," << q (p.fxReason);
            std::cout << line.toStdString() << std::endl;
        }
        catch (const std::exception& e)
        {
            std::cerr << f.getFullPathName().toStdString() << ": " << e.what() << "\n";
        }
    }
    return 0;
}
