#include "../Pedals/PedalBlock.h"
#include "UiSnapshots.h"
#include "../PluginEditor.h"
#include "../UI/PedalFace.h"

namespace
{
struct SnapshotRun : private juce::Timer
{
    SnapshotRun (VibeFXEditor& e, juce::File dir) : editor (&e), folder (std::move (dir))
    {
        folder.createDirectory();
        startTimer (700);
    }

    void timerCallback() override
    {
        if (editor == nullptr)
        {
            stopTimer();
            delete this;
            return;
        }

        auto shot = [this] (const juce::String& name)
        {
            const auto img = editor->createComponentSnapshot (editor->getLocalBounds());
            const auto file = folder.getChildFile (name + ".png");
            file.deleteFile();
            juce::FileOutputStream out (file);
            if (out.openedOk())
                juce::PNGImageFormat().writeImageToStream (img, out);
        };

        // capture the state the previous step produced (async rebuilds have settled by now)
        if (lastShot.isNotEmpty())
        {
            shot (lastShot);
            audit (lastShot);
        }
        lastShot = {};

        auto blocks = editor->proc.chain.getBlocks();
        auto pick = [&] (const char* type, const char* category, const char* model)
        {
            juce::ignoreUnused (type);
            for (auto& blk : blocks)
                if (const auto* info = vfx::findBlockType (blk->typeId); info != nullptr && info->category == category
                    && ! blk->acceptsFiles())
                {
                    editor->select (blk);
                    if (auto* m = vfx::findModel (category, model))
                        editor->applyEffectModel (*m);
                    return;
                }
        };

        if (baseCount < 0)
            baseCount = (int) blocks.size(); // fixed: later steps add blocks
        const int n = baseCount;
        if (step < n)
        {
            editor->select (blocks[(size_t) step]);
            lastShot = juce::String (step).paddedLeft ('0', 2) + "_" + blocks[(size_t) step]->typeId;
        }
        else if (step == n)     { pick ("delay", "Delay", "Tape");        lastShot = "90_delay_tape"; }
        else if (step == n + 1) { pick ("eq", "EQ", "Graphic Smile");     lastShot = "91_eq_graphic"; }
        else if (step == n + 2) { pick ("boost", "Drive", "Tight Boost"); lastShot = "92_boost_tight"; }
        else if (step == n + 3) { editor->proc.chain.addBlock ("phaser"); editor->proc.chain.addBlock ("tremolo"); }
        else if (step == n + 4) { pick ("phaser", "Modulation", "8-Stage Phaser"); lastShot = "93_phaser_8"; }
        else if (step == n + 5) { pick ("tremolo", "Modulation", "Harmonic Tremolo"); lastShot = "94_tremolo"; }
        else if (step == n + 6) { pick ("cab", "Cab", "Stock Cab Sim"); lastShot = "95_cab_sim"; }
        else if (step == n + 7)
        {
            // Lock to slot on + Cab selected + an Amp capture: must not load, shows a hint
            for (auto& blk : blocks)
                if (blk->typeId == "cab") { editor->select (blk); break; }
            editor->loadFileForSelected (testFile());
            lastShot = "96_locked_cab_gets_amp";
        }
        else if (step == n + 8)
        {
            // dropped file: goes to the Amp slot whatever is selected
            editor->loadFileSmart (testFile());
        }
        else if (step == n + 9) { lastShot = "97_drop_amp"; }
        else if (step == n + 10)
        {
            for (auto& blk : blocks)
                if (blk->typeId == "delay")
                {
                    if (auto* sp = blk->findParam ("sync")) sp->set (1.0f);
                    editor->select (nullptr);
                    editor->select (blk);
                    break;
                }
            lastShot = "98_delay_sync";
        }
        else if (step == n + 11)
        {
            // preset round trip: save, wipe the chain, load it back
            const auto preset = folder.getChildFile ("roundtrip.vfx");
            editor->proc.savePreset (preset);
            editor->proc.loadDefaultChain();
        }
        else if (step == n + 12) { lastShot = "99a_after_init"; }
        else if (step == n + 13) { editor->proc.loadPreset (folder.getChildFile ("roundtrip.vfx")); }
        else if (step == n + 15)
        {
            for (auto& blk : blocks)
                if (blk->typeId == "nam_amp") { editor->select (blk); break; }
            lastShot = "99b_preset_restored";
        }
        else if (step == n + 14 || step == n + 16) {}
        else if (step == n + 17) { editor->proc.chain.addBlock ("pitch"); }
        else if (step == n + 18) { pick ("pitch", "Pitch", "Octave Down"); lastShot = "9c_pitch"; }
        else if (step == n + 19)
        {
            for (auto& blk : blocks)
                if (blk->typeId == "nam_amp") { editor->select (blk); break; }
            lastShot = "9d_amp_picture";
        }
        else if (step == n + 20) { editor->showTuner (true); lastShot = "9e_tuner"; }
        else if (step == n + 21) { editor->showTuner (false); }
        // pedal faces: one shot per pedal, plus a generated face
        else if (step == n + 22) { editor->proc.chain.addBlock ("chorus"); }
        else if (step == n + 23) { pick ("reverb", "Reverb", "Hall"); lastShot = "a0_generic_face"; }
        else if (step - n - 24 < (int) vfx::pedals::getPedals().size())
        {
            const auto& pd = vfx::pedals::getPedals()[(size_t) (step - n - 24)];
            pick (pd.typeId.toRawUTF8(), pd.category.toRawUTF8(), pd.name.toRawUTF8());
            lastShot = "p_" + pd.typeId.fromFirstOccurrenceOf ("p_", false, false);
            if (pd.typeId == "p_dd20") // shows the synced look (screen + dimmed time)
                if (auto sel = editor->getSelected())
                    if (auto* sp = sel->findParam ("sync"))
                    {
                        sp->set (1.0f);
                        editor->select (nullptr);
                        editor->select (sel);
                    }
        }
        else if (const int extra = step - n - 24 - (int) vfx::pedals::getPedals().size(); extra >= 0 && extra < 20)
        {
            // model list: favorite floats to the top, Live / Temp position, bypass in step everywhere
            auto selectType = [&] (const char* type)
            {
                for (auto& blk : editor->proc.chain.getBlocks())
                    if (blk->typeId == type) { editor->select (blk); return blk; }
                return vfx::BlockPtr();
            };
            auto lastStock = [&]() -> std::optional<ModelEntry>
            {
                std::optional<ModelEntry> last;
                for (auto& e : editor->getModelEntries (editor->getSelected().get()))
                    if (e.model != nullptr) last = e;
                return last;
            };
            if (extra == 0)
            {
                selectType ("delay");
                if (auto e = lastStock(); e && ! e->favorite) { editor->toggleFavorite (*e); favToggled = *e; }
                lastShot = "b0_favorite_on_top";
            }
            else if (extra == 1)
            {
                if (favToggled) editor->toggleFavorite (*favToggled); // leave the user's favorites as they were
                favToggled.reset();
                if (auto b = selectType ("delay")) editor->toggleBypass (b);
                lastShot = "b1_bypassed";
            }
            else if (extra == 2)
            {
                if (auto b = selectType ("delay")) editor->toggleBypass (b);
                if (testFile().existsAsFile() && selectType ("nam_amp") != nullptr)
                    editor->loadFileIntoBlock (editor->getSelected(), testFile());
            }
            else if (extra == 3) { lastShot = "b2_live_temp"; }
            else if (extra == 4) {}
            else if (extra == 5) { editor->proc.chain.addBlock ("nam_pedal"); }
            else if (extra == 6) { selectType ("nam_pedal"); lastShot = "b3_nam_pedal"; }
            else if (extra == 7 || extra == 8)
            {
                // the type filter of the model list (Chorus, Phaser...): pick the 3rd kind, then back to all
                selectType (extra == 7 ? "chorus" : "delay");
                std::function<juce::ComboBox* (juce::Component&)> findType = [&] (juce::Component& c) -> juce::ComboBox*
                {
                    for (auto* ch : c.getChildren())
                    {
                        if (auto* cb = dynamic_cast<juce::ComboBox*> (ch); cb != nullptr && cb->getTooltip().contains ("kind of model"))
                            return cb;
                        if (auto* f = findType (*ch)) return f;
                    }
                    return nullptr;
                };
                if (auto* cb = findType (*editor.getComponent()))
                    cb->setSelectedId (extra == 7 ? 4 : 1, juce::sendNotificationSync);
                lastShot = extra == 7 ? "b4_type_filter" : "b5_type_all";
            }
            // Cab follows the amp: VIBEFX_TEST_CABAMP = amp+cab capture, VIBEFX_TEST_PLAINAMP = amp without cab
            else if (extra == 9 || extra == 12)
            {
                const juce::File f (juce::SystemStats::getEnvironmentVariable (extra == 9 ? "VIBEFX_TEST_CABAMP" : "VIBEFX_TEST_PLAINAMP", {}));
                if (extra == 12) // as if the user had switched the cab off: a plain amp must still bring it back
                    for (auto& blk : editor->proc.chain.getBlocks())
                        if (blk->typeId == "cab") { blk->bypassed = true; blk->autoBypassed = false; }
                if (selectType ("nam_amp") != nullptr && f.existsAsFile())
                    editor->loadFileForSlot (f, "Amp", false);
            }
            else if (extra == 10 || extra == 13) {} // load + measurement
            else if (extra == 11 || extra == 14)
            {
                juce::String line = extra == 11 ? "after amp+cab capture: " : "after plain amp: ";
                for (auto& blk : editor->proc.chain.getBlocks())
                    if (blk->typeId == "cab")
                        line << "cab " << (blk->bypassed.load() ? "OFF" : "ON") << (blk->autoBypassed ? " (auto)" : "") << "  ";
                folder.getChildFile ("checks.txt").appendText (line + juce::NewLine::getDefault());
                selectType ("nam_amp");
                lastShot = extra == 11 ? "b6_ampcab_cab_off" : "b7_plain_amp_cab_on";
            }
            else if (extra == 15 || extra == 16)
            {
                // preset box: "New preset" after New, " *" once something changes
                if (extra == 15) editor->proc.newPreset();
                else if (auto b = selectType ("eq")) if (auto* prm = b->params.front().get()) prm->set (prm->get() + 1.0f);
            }
            else if (extra == 17)
            {
                std::function<juce::ComboBox* (juce::Component&)> findPresets = [&] (juce::Component& c) -> juce::ComboBox*
                {
                    for (auto* ch : c.getChildren())
                    {
                        if (auto* cb = dynamic_cast<juce::ComboBox*> (ch); cb != nullptr && cb->getTooltip().startsWith ("Presets"))
                            return cb;
                        if (auto* f = findPresets (*ch)) return f;
                    }
                    return nullptr;
                };
                if (auto* cb = findPresets (*editor.getComponent()))
                    folder.getChildFile ("checks.txt").appendText ("preset box after New + edit: '" + cb->getText() + "'" + juce::NewLine::getDefault());
                lastShot = "b8_preset_modified";
            }
            else
            {
                stopTimer();
                delete this;
                return;
            }
        }
        else
        {
            stopTimer();
            delete this;
            return;
        }
        ++step;
    }

    // every visible, enabled control must be reachable by the mouse at its centre: not clipped
    // away by a parent, not covered by a sibling. Problems go to hits.txt.
    void audit (const juce::String& name)
    {
        juce::String report;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
        {
            for (auto* ch : c.getChildren())
            {
                if (! ch->isShowing() || ch->getWidth() <= 0 || ch->getHeight() <= 0)
                    continue;
                const bool control = dynamic_cast<juce::Slider*> (ch) != nullptr || dynamic_cast<juce::Button*> (ch) != nullptr
                                  || dynamic_cast<juce::ComboBox*> (ch) != nullptr;
                if (control && ch->isEnabled())
                {
                    auto* top = editor.getComponent();
                    // a slider's centre may be its text box; probe the knob area for rotaries
                    auto local = ch->getLocalBounds().getCentre();
                    if (auto* sl = dynamic_cast<juce::Slider*> (ch); sl != nullptr && sl->isRotary())
                        local = { ch->getWidth() / 2, juce::jmax (1, (ch->getHeight() - sl->getTextBoxHeight()) / 2) };
                    const auto pt = top->getLocalPoint (ch, local);
                    auto* hit = top->getComponentAt (pt);
                    if (hit != ch && (hit == nullptr || ! ch->isParentOf (hit)))
                        report << name << ": " << ch->getComponentID() << " [" << typeid (*ch).name() << " '"
                               << (dynamic_cast<juce::Button*> (ch) ? dynamic_cast<juce::Button*> (ch)->getButtonText() : ch->getName())
                               << "'] at " << pt.toString() << " covered by " << (hit ? juce::String (typeid (*hit).name()) + " '" + hit->getName() + "'" : juce::String ("nothing"))
                               << juce::newLine;
                }
                walk (*ch);
            }
        };
        walk (*editor.getComponent());

        // drag every visible rotary up by 40 px: its value must move (then put it back)
        std::function<void (juce::Component&)> drag = [&] (juce::Component& c)
        {
            for (auto* ch : c.getChildren())
            {
                if (! ch->isShowing())
                    continue;
                if (auto* sl = dynamic_cast<juce::Slider*> (ch); sl != nullptr && sl->isEnabled() && sl->getWidth() > 0)
                {
                    const double before = sl->getValue();
                    auto src = juce::Desktop::getInstance().getMainMouseSource();
                    const juce::Point<float> p0 ((float) sl->getWidth() / 2, (float) juce::jmax (1, (sl->getHeight() - sl->getTextBoxHeight()) / 2));
                    const auto now = juce::Time::getCurrentTime();
                    auto ev = [&] (juce::Point<float> p, bool dragged)
                    {
                        return juce::MouseEvent (src, p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                 sl, sl, now, p0, now, 1, dragged);
                    };
                    const bool up = before < (sl->getMinimum() + sl->getMaximum()) / 2;
                    sl->mouseDown (ev (p0, false));
                    for (int k = 1; k <= 8; ++k)
                    {
                        const auto pk = p0.translated (0, (up ? -5.0f : 5.0f) * (float) k);
                        sl->mouseDrag (ev (pk, true));
                    }
                    sl->mouseUp (ev (p0.translated (0, up ? -40.0f : 40.0f), true));
                    const double after = sl->getValue();
                    if (std::abs (after - before) < 1.0e-9)
                        report << name << ": DRAG DEAD slider '" << sl->getProperties()["paramId"].toString() << "' "
                               << sl->getName() << " value " << before << juce::NewLine::getDefault();
                    sl->setValue (before, juce::sendNotificationSync);
                }
                drag (*ch);
            }
        };
        drag (*editor.getComponent());

        // the same for the knobs drawn on the pedal / amp on the stage
        std::function<void (juce::Component&)> faces = [&] (juce::Component& c)
        {
            for (auto* ch : c.getChildren())
            {
                if (! ch->isShowing())
                    continue;
                if (auto* fv = dynamic_cast<vfx::ui::PedalFaceView*> (ch))
                {
                    auto sel = editor->getSelected();
                    for (auto& dc : fv->devControls())
                    {
                        if (dc.param.isEmpty() && sel != nullptr) // footswitch: a click flips bypass
                        {
                            const bool was = sel->bypassed.load();
                            auto src = juce::Desktop::getInstance().getMainMouseSource();
                            const auto now = juce::Time::getCurrentTime();
                            const juce::MouseEvent e (src, dc.pos, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                      fv, fv, now, dc.pos, now, 1, false);
                            fv->mouseDown (e);
                            fv->mouseUp (e);
                            if (sel->bypassed.load() == was)
                                report << name << ": FOOTSWITCH DEAD at " << dc.pos.toString() << juce::NewLine::getDefault();
                            else
                                ++stompsOk;
                            sel->bypassed = was;
                            continue;
                        }
                        auto* prm = sel != nullptr ? sel->findParam (dc.param) : nullptr;
                        if (prm == nullptr)
                            continue;
                        const float before = prm->get();
                        const bool up = before < (prm->minValue + prm->maxValue) / 2;
                        auto src = juce::Desktop::getInstance().getMainMouseSource();
                        const auto now = juce::Time::getCurrentTime();
                        auto ev = [&] (juce::Point<float> p, bool dragged)
                        {
                            return juce::MouseEvent (src, p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                     fv, fv, now, dc.pos, now, 1, dragged);
                        };
                        fv->mouseDown (ev (dc.pos, false));
                        for (int k = 1; k <= 8; ++k)
                            fv->mouseDrag (ev (dc.pos.translated (0, (up ? -5.0f : 5.0f) * (float) k), true));
                        fv->mouseUp (ev (dc.pos.translated (0, up ? -40.0f : 40.0f), true));
                        if (std::abs (prm->get() - before) < 1.0e-9f)
                            report << name << ": FACE DEAD knob '" << dc.param << "' at " << dc.pos.toString() << " value " << before << juce::NewLine::getDefault();
                        prm->set (before);
                    }
                }
                faces (*ch);
            }
        };
        faces (*editor.getComponent());
        folder.getChildFile ("hits.txt").appendText (report.isEmpty() ? name + ": ok (footswitches " + juce::String (stompsOk) + ")" + juce::String (juce::NewLine::getDefault()) : report);
    }

    static juce::File testFile() { return juce::File (juce::SystemStats::getEnvironmentVariable ("VIBEFX_TEST_LOAD", {})); }

    juce::Component::SafePointer<VibeFXEditor> editor;
    juce::File folder;
    juce::String lastShot;
    std::optional<ModelEntry> favToggled;
    int step = 0, baseCount = -1, stompsOk = 0;
};
} // namespace

void runUiSnapshotsIfRequested (VibeFXEditor& editor)
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("VIBEFX_UI_SNAPSHOTS", {});
    if (dir.isNotEmpty() && juce::File::isAbsolutePath (dir))
        new SnapshotRun (editor, juce::File (dir)); // deletes itself when done
}
