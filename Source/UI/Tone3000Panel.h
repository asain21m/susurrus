#pragma once

#include "SmoothScroll.h"
#include "SearchField.h"
#include "../Tone3000/Tone3000Client.h"
#include "../Chain.h"
#include "LookAndFeel.h"

// Browse TONE3000 from inside the plugin: sign in, search / trending / favourites,
// download captures and IRs into the local library and load them into the chain.
class Tone3000Panel : public juce::Component
{
public:
    Tone3000Panel (vfx::t3k::Client& client, std::function<juce::File()> getLibraryRoot);
    ~Tone3000Panel() override;

    // called with the downloaded file the user wants loaded (double-click on a model)
    // load a saved file into the chain: (file, TONE3000 slot) -> message for the status line
    std::function<juce::String (const juce::File&, const juce::String&)> onLoadFile;
    // called after anything new was saved to the library
    std::function<void()> onLibraryChanged;
    // a previewed model was saved: (cache copy, library copy) - switch blocks to the library copy
    std::function<void (const juce::File&, const juce::File&)> onModelSaved;

    // Filter by the selected slot's category ("" = all gear).
    void setSlot (const juce::String& category);

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

private:
    class ToneList;
    class ModelList;

    void updateMode();
    void startLogin();
    void runQuery (bool append);
    void selectTone (int row);
    void downloadAndLoad (int modelRow);
    void downloadAll();
    void logLine (const juce::String& line);
    void runSearchTest();
    void activateTone (int row);           // click on a tone: load its model into the block
    void switchSlotView (const juce::String& previousSlot);
    struct SlotView { juce::String query; int source = 0; juce::Array<vfx::t3k::Tone> tones; int page = 1, totalPages = 1; };
    std::map<juce::String, SlotView> slotViews;
    juce::String lastSlotKey;
    juce::int64 autoLoadTone = -1, modelsForTone = -1;
    void setStatus (const juce::String& s, bool isError = false);
    vfx::t3k::Source currentSource() const;
    juce::String currentSlot() const;
    void saveModel (int modelRow, bool loadAfter);

    vfx::t3k::Client& client;
    std::function<juce::File()> libraryRoot;

    // login view
    juce::Label keyLabel, codeLabel, loginInfo;
    juce::TextEditor keyEditor;
    juce::TextButton signInButton { "Sign in to TONE3000" }, openActivateButton { "Open activation page" },
                     cancelLoginButton { "Cancel" }, getKeyButton { "Get a key..." };
    juce::String activateUrl;
    bool loggingIn = false;

    // browser view
    juce::TextButton accountButton;
    juce::ComboBox sourceBox, gearBox, sortBox;
    juce::String currentSort() const;
    int autoFillLeft = 0;                  // extra pages fetched to fill a short page
    vfx::ui::SearchField searchBox, modelFilter; // modelFilter: pick one IR / capture out of a big pack
    juce::TextButton retryButton { "Retry" };
    juce::String lastError;                // last failed query (offline, rate limit...), "" after a good one
    juce::Array<int> visibleModels;        // model rows after modelFilter
    void refilterModels();
    int modelIndex (int row) const { return juce::isPositiveAndBelow (row, visibleModels.size()) ? visibleModels[row] : -1; }
    int keyboardRow = -1;                  // tone picked with the arrow keys, opened after a short pause
    juce::String emptyText() const;
    juce::String lastQueryText;            // search text of the results on screen
    juce::TextButton goButton { "Go" }, moreButton { "More results" };
    std::unique_ptr<ToneList> toneList;
    std::unique_ptr<ModelList> modelList;
    std::unique_ptr<vfx::ui::SmoothScroller> toneScroll, modelScroll;
    juce::Label toneTitle, toneInfo;
    juce::Label modelsCaption; // "N captures in this pack" over the model list
    juce::TextButton openPageButton { "Page" }, favButton { "Fav" }, downloadAllButton { "Save all" }, saveButton { "Save" };
    juce::HyperlinkButton poweredBy { "Powered by TONE3000", juce::URL ("https://www.tone3000.com") };
    juce::Label status;

    juce::Array<vfx::t3k::Tone> tones;
    juce::Array<vfx::t3k::Model> models;
    int selectedTone = -1;
    int page = 1, totalPages = 1;
    int queryId = 0, modelsQueryId = 0;
    bool busy = false, pendingQuery = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Tone3000Panel)
};
