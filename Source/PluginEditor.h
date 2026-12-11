#pragma once

#include "PluginProcessor.h"
#include "Blocks/EffectModels.h"
#include "UI/LookAndFeel.h"
#include "UI/LibraryIndex.h"
#include "UI/Tone3000Panel.h"
#include "UI/TunerPanel.h"
#include "UI/PedalFace.h"
#include "UI/SmoothScroll.h"
#include "UI/SearchField.h"

#include <set>

class VibeFXEditor;

// One choice in a model list: a built-in model or a capture / IR file from the library.
struct ModelEntry
{
    juce::String label, detail;
    const vfx::EffectModel* model = nullptr;
    juce::File file;
    juce::String fullName;   // untruncated name for tooltips (label may carry a disambiguating suffix)
    bool favorite = false;
    bool preview = false;    // the Live / Temp position: a TONE3000 preview or other file not in the library
    bool header = false;     // section heading row in grouped lists (not a model)

    bool isFile() const { return model == nullptr && ! header && file != juce::File(); }
    bool isLibraryFile() const { return isFile() && ! preview; }
    juce::String kindBadge() const
    {
        if (header) return {};
        if (model != nullptr) return "STOCK";
        return file.hasFileExtension ("nam") ? "NAM" : "IR";
    }
    // drag-and-drop description understood by the chain strip
    juce::String dragDescription() const
    {
        if (model != nullptr) return "model:" + model->category + "|" + model->name;
        if (isFile()) return "file:" + file.getFullPathName();
        return {};
    }
};

// A/B comparison of one block: A = what the slot had before you started trying models, B = the
// candidate. Switching restores the other side's full state (model / file / params), bypass kept.
struct AbCompare
{
    std::weak_ptr<vfx::Block> block;
    juce::ValueTree a, b;          // b is captured when switching to A
    juce::String nameA, nameB;
    bool onB = true;
    float levelA = 0.0f, levelB = 0.0f; // smoothed output level (dB) heard on each side
    int countA = 0, countB = 0;
};

// ---------------------------------------------------------------------------
class LedButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    float glow = 1.0f;   // 0 = off .. 1 = lit (animated by the tile)
    bool pressed = false;
    juce::Colour colour;
    std::function<void()> onClick;
};

// ---------------------------------------------------------------------------
// Filter chip of the model list: label on the left, an optional count in a green pill.
class ChipButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    int count = -1; // < 0: no pill
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// ---------------------------------------------------------------------------
// One block in the chain. Click: select it (inspector + model list). The LED switches the
// bypass; the footswitch with its animation lives on the pedal in the inspector, not here.
class BlockTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    BlockTile (VibeFXEditor& owner, vfx::BlockPtr block);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    void syncState();        // follow bypass changes made elsewhere (inspector, menu, preset)

    vfx::BlockPtr block;
    bool selected = false;

private:
    VibeFXEditor& editor;
    LedButton led;
    bool dragStarted = false;
    bool shownOn = true;
};

// ---------------------------------------------------------------------------
class ChainStrip : public juce::Component, public juce::DragAndDropTarget
{
public:
    explicit ChainStrip (VibeFXEditor& owner);

    void rebuild();      // tiles follow the chain; existing tiles are kept (mid-click / animation safe)
    void updateSize();   // width for the tiles, no rebuild
    BlockTile* tileFor (const vfx::Block* b) const;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    juce::OwnedArray<BlockTile> tiles;

private:
    int insertIndexForX (int x) const;
    int tileIndexAt (juce::Point<int> p) const; // -1 between tiles

    VibeFXEditor& editor;
    juce::TextButton addButton { "+" };
    juce::Path frameClip;              // rounded frame of the visible part (cached per size)
    juce::Rectangle<int> frameClipSize;
    juce::Rectangle<int> visibleArea() const;
    int dropIndicator = -1;
    int dropTile = -1;      // a model / file dragged over a tile: loads into that block
};

// ---------------------------------------------------------------------------
// Inspector's left column - "my library" for the selected block, in sections:
//   LIVE / TEMP  the TONE3000 model being auditioned (one position, replaced by the next one,
//                never saved unless you press Save)
//   FAVORITES    starred models of any kind, always on top
//   MY LIBRARY   saved captures / IRs for this slot
//   STOCK        built-in models
// Each card has a star (favorite) and, for library files, a delete button on hover.
class ModelSelector : public juce::Component, private juce::ListBoxModel
{
public:
    explicit ModelSelector (VibeFXEditor& owner);

    void refresh();   // rebuild entries for the selected block
    void step (int delta);
    void pickRandom(); // stress test
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;   // from the list (hover actions)
    void mouseExit (const juce::MouseEvent&) override;

private:
    // A ListBox has one row height, so the list is laid out in units of 23 px: a section heading
    // takes one row, a model card two (top / bottom half, painted as one card).
    static constexpr int unitH = 23;
    enum class Filter { all, inChain, favorites };
    bool passesFilter (const ModelEntry& e, bool withType = true) const;
    void rebuildTypes (const std::vector<ModelEntry>& all);
    void setFilter (Filter f);
    struct RowRef { int entry = -1; int half = 0; }; // half: 0 top, 1 bottom (headings: 0)
    enum class Action { none, star, remove, save };

    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void paintCard (int entry, juce::Graphics&, int w, int h, bool selected);
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override { chooseEntry (entryAt (row)); }
    void selectedRowsChanged (int lastRowSelected) override;
    juce::String getTooltipForRow (int row) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
    void showRowMenu (int entry);
    void chooseEntry (int entry, bool resetToDefaults = false);
    int entryAt (int row) const;
    int firstRowOf (int entry) const;
    int currentIndex() const; // entry index of what the block plays, -1 if none
    static juce::Rectangle<float> actionRect (Action a, int w, int h);
    Action actionAt (const ModelEntry& e, juce::Point<int> cardPos, int w, int h) const;
    void runAction (Action a, const ModelEntry& e);

    VibeFXEditor& editor;
    std::vector<ModelEntry> entries;
    std::vector<RowRef> rows;
    int hoverEntry = -1, lastSelectedRow = -1;
    bool fixingSelection = false;
    Action hoverAction = Action::none;
    juce::ListBox list { "models", this };
    vfx::ui::SmoothScroller smooth { list };
    juce::ComboBox dropdown;
    juce::TextButton prevButton { "<" }, nextButton { ">" };
    juce::TextButton keepButton { "Keep levels" };
    vfx::ui::SearchField search;
    ChipButton chipAll { "All" }, chipChain { "In Chain" }, chipFav { "Fav" };
    juce::ComboBox typeBox;          // filter by kind: Chorus, Phaser, Tape, Fuzz...
    juce::StringArray typeList;      // kinds present in this slot's models
    juce::String typeFilter;         // empty: every kind
    Filter filter = Filter::all;
};

// ---------------------------------------------------------------------------
// Small warning triangle: shown next to the status line when something needs attention,
// the explanation is its tooltip (instead of a WARNING text in the line).
struct WarnBadge : public juce::Component, public juce::SettableTooltipClient
{
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const float s = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (s, s * 0.9f);
        juce::Path t;
        t.addTriangle (r.getCentreX(), r.getY(), r.getRight(), r.getBottom(), r.getX(), r.getBottom());
        g.setColour (juce::Colour (0xffe8b85e));
        g.fillPath (t, {});
        g.setColour (juce::Colour (0xff251b16));
        const float cx = r.getCentreX();
        g.fillRoundedRectangle (cx - s * 0.06f, r.getY() + s * 0.3f, s * 0.12f, s * 0.32f, s * 0.05f);
        g.fillEllipse (cx - s * 0.07f, r.getY() + s * 0.68f, s * 0.14f, s * 0.14f);
    }
};

// ---------------------------------------------------------------------------
class BlockPanel : public juce::Component
{
public:
    explicit BlockPanel (VibeFXEditor& owner);

    void setBlock (vfx::BlockPtr b);
    void refreshStatus();
    void syncControls(); // controls follow param changes made elsewhere (pedal face, automation)
    void refreshModels() { selector.refresh(); }
    void pickRandomModel() { selector.pickRandom(); }
    void showNote (const juce::String& text); // temporary message in the status line
    void updateSyncControls();
    void refreshAb();  // A/B bar follows the editor's comparison state
    void tick (float inPeak, float outPeak); // 20 Hz from the editor: level card, LFO and scope
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void paintLfoCard (juce::Graphics&, juce::Rectangle<float>);
    void paintCompareCard (juce::Graphics&, juce::Rectangle<float>);
    void paintScope (juce::Graphics&, juce::Rectangle<float>);
    vfx::BlockParam* lfoRateParam() const;
    vfx::BlockParam* lfoWaveParam() const;

    VibeFXEditor& editor;
    vfx::BlockPtr block;
    // cards around the stage and the knob panel under it
    juce::Rectangle<int> lfoCard, compareCard, knobPanel, scopeArea;
    float inLevel = 0.0f, outLevel = 0.0f, lfoPhase = 0.0f;
    static constexpr int scopeSize = 96;
    std::array<float, scopeSize> scope {};   // output peak history (ring)
    int scopePos = 0;
    juce::Path wavePath, scopePath;          // reused, no allocation once grown
    juce::Image branchImage;                 // flowering branch in the knob panel's free space (cached)
    juce::Rectangle<int> branchFor;
    float branchDpi = 0.0f;
    int waveShapeCached = -2;
    juce::Rectangle<int> waveCachedFor;
    ModelSelector selector;
    juce::TextButton abA { "A" }, abB { "B" }, abMatch { "=" }, abDone { "x" }; // in the Compare card
    juce::Label abLevel;
    bool abVisible = false;
    vfx::ui::PedalFaceView face;  // stock blocks: the pedal itself is the control surface
    bool usingFace = false;       // sliders below then hold only the params not on the pedal
    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::Label> labels;
    std::map<juce::String, std::pair<juce::String, juce::StringArray>> modeLabels; // param -> (selector, label per choice)
    void updateModeLabels();
    juce::OwnedArray<juce::ToggleButton> toggles;
    juce::OwnedArray<juce::TextButton> quickButtons; // pitch intervals
    juce::TextButton loadButton { "Load..." }, clearButton { "Clear" }, resetButton { "Defaults" };
    juce::TextButton bypassButton { "On" }; // block on / bypassed, kept in step with the chain tile
public:
    void refreshBypass();
private:
    // TONE3000 pack of the loaded capture: the pack's other captures (channels, gain settings, mics),
    // switchable right here under the model name
    struct PackEntry { juce::String name; vfx::t3k::Model model; juce::File local; };
    std::vector<PackEntry> pack;
    juce::var packTone;            // tone.json "tone" of the loaded file
    juce::String packSlot;
    juce::File packFor;            // file the list was built for
    int packTotal = 0;             // captures in the pack (from TONE3000), >= pack.size()
    juce::Label packCaption;
    juce::ComboBox packBox;
    juce::TextButton packPrev { "<" }, packNext { ">" };
    int currentPackIndex() const;
    void choosePackEntry (int index);
public:
    void updatePack (bool force = false); // rebuild when the loaded file changed (or force)
private:
    juce::Label status;
    WarnBadge warnBadge;
    juce::uint32 noteUntil = 0;
    juce::File pictureFile;
    juce::Image picture;
    std::unique_ptr<juce::FileChooser> chooser;
};

// ---------------------------------------------------------------------------
// Local library: everything in the library folder (TONE3000 downloads included).
class LibraryPanel : public juce::Component, private juce::ListBoxModel, private juce::KeyListener
{
public:
    explicit LibraryPanel (VibeFXEditor& owner);

    void setSlot (const juce::String& category); // "" = all slots
    void refresh();
    void reveal (const juce::File& f);           // clear filters that hide f, select and scroll to it
    void focusSearch();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // list rows: library items, with group headings when sorted by pack / creator
    struct Row { int item = -1; juce::String header; };

    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { loadRow (row); }
    void returnKeyPressed (int row) override { loadRow (row); }
    juce::String getTooltipForRow (int row) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rowsToDescribe) override;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    const LibraryItem* itemAt (int row) const;
    int firstItemRow() const;
    void loadRow (int row);
    void showItemMenu (int row);
    static juce::String packOf (const LibraryItem& it);
public:
    void showMenuFor (const LibraryItem& item); // also used by the model list's right click
private:

    VibeFXEditor& editor;
    juce::TextButton folderButton { "Folder..." }, rescanButton { "Rescan" }, openButton { "Open folder" };
    std::map<int, juce::String> searchBySlot;
    juce::ComboBox typeFilter, packFilter, sortBox;
    vfx::ui::SearchField search;
    juce::ListBox list { "library", this };
    vfx::ui::SmoothScroller smooth { list };
    juce::Label folderLabel;
    juce::Array<LibraryItem> filtered;
    std::vector<Row> rows;
    std::unique_ptr<juce::FileChooser> chooser;
};

// ---------------------------------------------------------------------------
// Right-hand browser. Follows the selected block: shows the right tabs and filters
// (amps / pedals / IRs / built-in models) and says what it is browsing for.
class BrowserPanel : public juce::Component, private juce::ChangeListener
{
public:
    explicit BrowserPanel (VibeFXEditor& owner);
    ~BrowserPanel() override;

    void setBlock (const vfx::Block* b);
    bool isLockedToSlot() const { return followButton.getToggleState(); }
    void showTab (const juce::String& name);
    void revealInLibrary (const juce::File& f); // Local tab, item selected
    bool wanted = true; // false for slots without captures to browse (mod, delay, reverb, pitch)
    void paint (juce::Graphics&) override;
    void resized() override;

    LibraryPanel library;
    Tone3000Panel tone3000;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void rebuildTabs (const juce::StringArray& names);

    VibeFXEditor& editor;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    juce::ToggleButton followButton { "Lock to slot" };
    juce::String headerTitle, headerSub, targetText;
    juce::Colour headerColour;
    juce::StringArray currentTabs;
    juce::String lastChosenTab;
    const vfx::Block* lastBlock = nullptr;
    bool rebuilding = false;
};

// ---------------------------------------------------------------------------
class VibeFXEditor : public juce::AudioProcessorEditor,
                     public juce::DragAndDropContainer,
                     public juce::FileDragAndDropTarget,
                     private juce::Timer
{
public:
    explicit VibeFXEditor (VibeFXProcessor&);
    ~VibeFXEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override; // shortcuts: Del, Ctrl+S, Ctrl+Z, 1-8 scenes...
    void mouseDown (const juce::MouseEvent&) override; // any click in the window: shortcuts get the keys

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    // used by child components
    void select (vfx::BlockPtr b);
    vfx::BlockPtr getSelected() const { return selected; }
    void requestRebuild();
    // Every load the user asks for goes through here. Once a NAM capture is in, the Cab blocks follow it
    // (applyCabForCapture). afterLoad (message thread) gets the result and that note; without afterLoad
    // the note is shown in the status line.
    void loadFileIntoBlock (vfx::BlockPtr b, const juce::File& f, std::function<void (bool, juce::String)> afterLoad = {});
    // NAM capture loaded: bypass the Cab blocks when it has a cab, switch the ones bypassed that way back
    // on when it has none. Returns a note ("" = nothing changed).
    juce::String applyCabForCapture (const vfx::BlockPtr& b);
    // Manual corrections for the model loaded in a NAM block (right-click menu in the model list).
    void addModelProfileMenu (juce::PopupMenu& menu, const vfx::BlockPtr& b, int idBase);
    void handleModelProfileMenu (const vfx::BlockPtr& b, int item);
    void loadFileForSelected (juce::File f); // into the selected slot if it fits, else a matching block
    void loadFileSmart (juce::File f);       // file dropped on the window (ignores Lock to slot)
    // Loads f into the block of its slot (see the .cpp); returns a message for the user.
    juce::String loadFileForSlot (juce::File f, juce::String slot, bool respectLock); // by value: callers pass refs into lists this rebuilds
    juce::String slotHintFor (const juce::File& f) const;
    void applyEffectModel (const vfx::EffectModel& m); // to the selected block (replaces it if the type differs)
    std::vector<ModelEntry> getModelEntries (const vfx::Block* b) const;
    static bool isCurrentEntry (const ModelEntry& e, const vfx::Block* b);
    juce::String displayNameFor (const vfx::Block& b) const; // model / file name shown on tiles
    static juce::String sourceBadge (const vfx::Block& b);   // STOCK / NAM / IR / ""
    void applyEntry (ModelEntry e, bool resetToDefaults = false); // by value: the model list is rebuilt while it runs

    // favorites: library files (library.json) and stock models (settings "favoriteModels")
    bool isFavorite (const ModelEntry& e) const;
    void toggleFavorite (const ModelEntry& e);
    void libraryChanged();                       // library edited in place (favorite, rename...): refresh lists, no rescan

    // Live / Temp position of the model list: the file not in the library (TONE3000 preview,
    // "Load file...") last loaded into a slot. One per slot, replaced by the next one.
    juce::File liveTempFor (const juce::String& category) const;
    void discardLiveTemp (const juce::String& category);
    juce::String saveToLibrary (const juce::File& f);       // copies a temp file into the library; message for the user
    void onModelSaved (const juce::File& tempCopy, const juce::File& libCopy); // blocks / temp follow the saved copy
    // Deletes a library file (Recycle Bin) after asking; blocks and A/B that use it are cleared.
    void confirmDeleteFromLibrary (const juce::File& f);
    bool usedElsewhereInChain (const ModelEntry& e, const vfx::Block* except) const;
    static bool isEdited (const vfx::Block& b); // stock model whose params differ from the model's
    void duplicateWithEntry (ModelEntry e);      // copy of the selected block with e loaded, original bypassed
    void revealInBrowser (const juce::File& f);
    void toggleBypass (const vfx::BlockPtr& b);
    void bypassChanged (const vfx::Block* b); // tile, inspector, model list and A/B follow a bypass change
    void removeBlock (const vfx::BlockPtr& b);
    void clearBlockFile (const vfx::BlockPtr& b);

    // keep Level / Low Cut / High Cut ... when the model changes (else the model's defaults)
    bool keepsSettingsOnModelChange() const;
    void setKeepsSettingsOnModelChange (bool keep);

    // drag-and-drop of "model:" / "file:" descriptions onto the chain
    juce::String dropOnBlock (vfx::BlockPtr target, const juce::String& description);
    juce::String dropAtIndex (int index, const juce::String& description);

    // A/B
    bool hasAbFor (const vfx::Block* b) const;
    const AbCompare& getAb() const { return ab; }
    void abSelect (bool b);
    void abClear();
    void abMatchLevel();

    void showAddMenu (int insertIndex);
    void showTileMenu (BlockTile& tile);
    void rescanLibrary();
    void showTuner (bool open) { tunerButton.setToggleState (open, juce::sendNotification); }
    void refreshTiles();

    VibeFXProcessor& proc;
    LibraryIndex libraryIndex;

private:
    void timerCallback() override;
    void buildLogo();
    void rebuild();
    void refreshPresetList();
    // Full model list of a TONE3000 pack (fetched once per pack, then the inspector's pack bar updates)
    std::map<juce::int64, juce::Array<vfx::t3k::Model>> packModels;
    std::set<juce::int64> packRequested;
    void requestPackModels (const vfx::t3k::Tone& tone);
    void updatePresetDisplay();  // preset box shows the current preset, " *" when changed since saved
    void saveCurrentPreset();    // Save: overwrite the current preset (Save as when there is none)
    void savePresetAs();         // Save as: ask for a name, write a new preset into the preset folder
    void startNewPreset();       // New: default chain (asks first when there are unsaved changes)
    void stepPresetUI (int dir); // previous / next preset in the folder (arrows, Ctrl+Left / Right, MIDI)

    // ---- undo / redo: snapshots of the whole state, taken when a change settles ----------------
    void undo();
    void redo();
    void trackUndo();
    void resetUndo();
    std::vector<juce::ValueTree> undoStack, redoStack;
    juce::ValueTree undoCurrent;
    juce::String undoXml;
    juce::File undoPresetFile;
    int seenStateVersion = 0;
    bool resyncUndo = false; // after an undo / redo: re-read the state without recording a step

    // ---- bottom bar: live tuner, scenes, MIDI light ---------------------------------------------
    void chooseScene (int index);
    void updateSceneButtons();
    void showShortcuts();
    juce::OwnedArray<juce::TextButton> sceneButtons;
    juce::Label sceneLabel { {}, "SCENE" };
    juce::Label midiLight;
    int seenMidiActivity = 0;
    juce::uint32 midiFlashUntil = 0;
    struct ArrowButton : juce::Button
    {
        explicit ArrowButton (bool pointsLeft) : juce::Button ({}), left (pointsLeft) {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
        bool left;
    };
    ArrowButton prevPresetButton { true }, nextPresetButton { false };
    void drawMeter (juce::Graphics&, juce::Rectangle<float>, float level, const juce::String& label);
    juce::PopupMenu buildTypeMenu (int idOffset, const juce::String& header = {}) const;
    void beginModelChange (const vfx::BlockPtr& target);    // A/B: remember the slot's state before a change
    void endModelChange (const vfx::BlockPtr& replacement); // the block may have been swapped for another type
    vfx::BlockPtr restoreBlockState (vfx::BlockPtr b, const juce::ValueTree& state);

    AbCompare ab;
    bool abSwitching = false, resetNextModelChange = false;
    std::map<juce::String, juce::File> liveTemp; // category -> temp file

    // one shared look-and-feel (it is also the default one, which serves the embedded fonts)
    juce::SharedResourcePointer<vfx::ui::VibeLookAndFeel> lnf;
    juce::Path logoLeaf, logoVein, logoWaves[3];            // header logo, built once
    float logoTextX = 0.0f;
    juce::Image background;                                 // ground + header, rendered per size
    float backgroundDpi = 0.0f;

    juce::Slider inputKnob, outputKnob;
    juce::Label inputLabel { {}, "INPUT" }, outputLabel { {}, "OUTPUT" };
    // small pill switch (header GATE)
    struct PillSwitch : juce::Button
    {
        PillSwitch() : juce::Button ({}) { setClickingTogglesState (true); }
        void paintButton (juce::Graphics&, bool over, bool down) override;
    };
    PillSwitch gateSwitch;
    juce::Slider gateSlider;
    juce::Label gateLabel { {}, "GATE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> gateOnAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gateThrAtt;
    // settings menu (input channel, MIDI, undo...)
    struct MenuButton : juce::Button
    {
        MenuButton() : juce::Button ("settings") {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
    };
    MenuButton menuButton;
    void showSettingsMenu();
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inAtt, outAtt;

    juce::ComboBox presetBox;
    juce::TextButton saveButton { "Save" }, saveAsButton { "Save as" }, newButton { "New" };
    juce::Array<juce::File> presetFiles;
    std::unique_ptr<juce::FileChooser> chooser;

    ChainStrip strip { *this };
    juce::Viewport stripViewport;
    BlockPanel panel { *this };
    friend class ModelSelector;
    friend class BlockPanel;
    std::unique_ptr<juce::TimedCallback> stressTimer;
    BrowserPanel browser { *this };
    juce::TooltipWindow tooltips { this, 700 };

    vfx::BlockPtr selected;
    vfx::ui::TunerPanel tuner { proc };
    vfx::ui::LiveTunerBar liveTuner { proc };
    juce::TextButton tunerButton { "TUNER" };
    juce::Slider bpmSlider;
    juce::Label bpmLabel { {}, "TEMPO" }, hostBpmLabel;
    juce::Slider transposeSlider;
    juce::Label transposeLabel { {}, "TRANSPOSE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> transposeAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> bpmAtt;
    float inMeter = 0.0f, outMeter = 0.0f;
    juce::Rectangle<float> inMeterArea, outMeterArea;
    int statusTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VibeFXEditor)
};
