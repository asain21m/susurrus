#include "Tone3000Panel.h"

using namespace vfx::ui;
using vfx::t3k::Source;

namespace
{
juce::String compactCount (int n)
{
    if (n >= 1000000) return juce::String (n / 1000000.0, 1) + "M";
    if (n >= 1000) return juce::String (n / 1000.0, 1) + "k";
    return juce::String (n);
}

juce::String licenseLabel (const juce::String& l)
{
    if (l.isEmpty()) return "-";
    if (l == "t3k") return "T3K";
    if (l == "cco") return "CC0";
    return l.toUpperCase();
}
} // namespace

// ===========================================================================
class Tone3000Panel::ToneList : public juce::ListBox, private juce::ListBoxModel
{
public:
    explicit ToneList (Tone3000Panel& p) : owner (p)
    {
        setModel (this);
        setRowHeight (54);
    }

    int getNumRows() override { return owner.tones.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, owner.tones.size()))
            return;
        const auto& t = owner.tones.getReference (row);

        if (selected)
            g.fillAll (Colours::accent.withAlpha (0.25f));
        g.setColour (Colours::outline.withAlpha (0.5f));
        g.fillRect (0, h - 1, w, 1);

        // thumbnail (tone image, else creator avatar)
        juce::Rectangle<float> thumb (6.0f, 5.0f, (float) h - 10.0f, (float) h - 10.0f);
        const auto url = t.imageUrl.isNotEmpty() ? t.imageUrl : t.avatarUrl;
        auto img = owner.client.getCachedImage (url);
        if (img.isValid())
        {
            g.saveState();
            juce::Path clip;
            clip.addRoundedRectangle (thumb, 6.0f);
            g.reduceClipRegion (clip);
            g.drawImage (img, thumb, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
            g.restoreState();
        }
        else
        {
            g.setColour (t.isIr() ? juce::Colour (0xff8a6a4a) : juce::Colour (0xffd9822b));
            g.fillRoundedRectangle (thumb, 6.0f);
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.setFont (uiFont (12.0f, Weight::semiBold));
            g.drawText (t.isIr() ? "IR" : "NAM", thumb, juce::Justification::centred);
            if (url.isNotEmpty())
                owner.client.requestImage (url, [safe = juce::Component::SafePointer<ToneList> (this)]
                {
                    if (safe != nullptr) safe->repaint();
                });
        }

        const int x = (int) thumb.getRight() + 8;
        const bool saved = Client::folderForTone (owner.libraryRoot(), t).isDirectory();
        const int rightW = 54;

        g.setColour (Colours::text);
        g.setFont (uiFont (13.5f, Weight::semiBold));
        g.drawText (t.title, x, 5, w - x - rightW, 18, juce::Justification::centredLeft, true);

        g.setColour (Colours::textDim);
        g.setFont (uiFont (12.0f));
        g.drawText ("by " + t.creatorName, x, 22, w - x - rightW, 15, juce::Justification::centredLeft, true);
        juce::String meta = t.gearLabel() + "  |  " + juce::String (t.modelsCount) + (t.isIr() ? " IRs" : " models");
        if (t.makes.size() > 0)
            meta << "  |  " << t.makes[0];
        g.drawText (meta, x, 36, w - x - rightW, 14, juce::Justification::centredLeft, true);

        g.setFont (uiFont (11.0f));
        g.drawText (compactCount (t.downloads) + " dl", w - rightW, 6, rightW - 6, 14, juce::Justification::centredRight);
        if (saved)
        {
            g.setColour (Colours::good);
            g.drawText ("saved", w - rightW, 22, rightW - 6, 14, juce::Justification::centredRight);
        }
        if (t.isFavorite)
        {
            g.setColour (Colours::accent);
            g.drawText ("fav", w - rightW, 36, rightW - 6, 14, juce::Justification::centredRight);
        }
    }

    // arrow keys: open the tone after a short pause, so holding a key doesn't fire a request per row
    void selectedRowsChanged (int row) override
    {
        if (row < 0 || row == owner.selectedTone)
            return;
        owner.keyboardRow = row;
        juce::Timer::callAfterDelay (280, [safe = juce::Component::SafePointer<ToneList> (this), row]
        {
            if (safe != nullptr && safe->owner.keyboardRow == row && safe->getSelectedRow() == row)
                safe->owner.selectTone (row);
        });
    }
    void returnKeyPressed (int row) override { owner.activateTone (row); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey || (key == juce::KeyPress::upKey && getSelectedRow() <= 0))
        {
            owner.searchBox.grabKeyboardFocus();
            return true;
        }
        return juce::ListBox::keyPressed (key);
    }

    juce::String getTooltipForRow (int row) override
    {
        if (! juce::isPositiveAndBelow (row, owner.tones.size()))
            return {};
        const auto& t = owner.tones.getReference (row);
        juce::String tip = t.title + "\nby " + t.creatorName + "  |  " + t.gearLabel();
        if (t.makes.size() > 0) tip << "\n" << t.makes.joinIntoString (", ");
        tip << "\n\nClick / Enter: try it (preview, not saved)  -  Up / Down: browse";
        return tip;
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! owner.tones.isEmpty())
            return;
        const auto txt = owner.emptyText();
        if (txt.isEmpty())
            return;
        g.setColour (owner.lastError.isNotEmpty() ? Colours::warn : Colours::textDim);
        g.setFont (uiFont (12.5f));
        g.drawFittedText (txt, getLocalBounds().reduced (16).withHeight (90), juce::Justification::centred, 5);
    }
    // a click on a tone puts its (first) model straight into the block
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
        {
            owner.keyboardRow = -1;
            owner.activateTone (row);
            return;
        }
        if (! juce::isPositiveAndBelow (row, owner.tones.size()))
            return;
        // right click: remove the saved copy of this tone from the library
        const auto folder = Client::folderForTone (owner.libraryRoot(), owner.tones.getReference (row));
        juce::PopupMenu menu;
        menu.addSectionHeader (owner.tones.getReference (row).title);
        menu.addItem (1, "Delete saved copy (Recycle Bin)...", folder.isDirectory());
        menu.addItem (2, "Show saved files", folder.isDirectory());
        menu.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<ToneList> (this), folder] (int r)
        {
            if (safe == nullptr) return;
            if (r == 2) folder.revealToUser();
            if (r != 1) return;
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Delete saved copy",
                                                "Move the saved files of this tone to the Recycle Bin? " + folder.getFullPathName(),
                                                "Move", "Cancel", nullptr,
                                                juce::ModalCallbackFunction::create ([safe, folder] (int res)
            {
                if (res != 1 || safe == nullptr) return;
                folder.moveToTrash();
                safe->repaint();
                if (safe->owner.onLibraryChanged) safe->owner.onLibraryChanged();
            }));
        });
    }

private:
    using Client = vfx::t3k::Client;
    Tone3000Panel& owner;
};

// ===========================================================================
class Tone3000Panel::ModelList : public juce::ListBox, private juce::ListBoxModel
{
public:
    explicit ModelList (Tone3000Panel& p) : owner (p)
    {
        setModel (this);
        setRowHeight (24);
        setMultipleSelectionEnabled (false);
    }

    int getNumRows() override { return owner.visibleModels.size(); }

    void paintListBoxItem (int visibleRow, juce::Graphics& g, int w, int h, bool selected) override
    {
        const int row = owner.modelIndex (visibleRow);
        if (! juce::isPositiveAndBelow (row, owner.models.size()) || ! juce::isPositiveAndBelow (owner.selectedTone, owner.tones.size()))
            return;
        const auto& m = owner.models.getReference (row);
        const auto& t = owner.tones.getReference (owner.selectedTone);
        if (selected)
            g.fillAll (Colours::accent.withAlpha (0.25f));

        const bool saved = vfx::t3k::Client::fileForModel (owner.libraryRoot(), t, m).existsAsFile();
        g.setColour (saved ? Colours::good : Colours::outline);
        g.fillEllipse (8.0f, (float) h * 0.5f - 4.0f, 8.0f, 8.0f);

        g.setColour (Colours::text);
        g.setFont (uiFont (13.0f));
        g.drawText (m.name, 24, 0, w - 124, h, juce::Justification::centredLeft, true);
        g.setColour (Colours::textDim);
        g.setFont (uiFont (11.0f));
        juce::String right = m.size;
        if (m.architecture.isNotEmpty())
            right << "  A" << m.architecture;
        g.drawText (right, w - 104, 0, 72, h, juce::Justification::centredRight);

        // star: filled = saved in My library, click to save
        drawStar (g, juce::Rectangle<float> ((float) w - 24.0f, (float) h * 0.5f - 8.0f, 16.0f, 16.0f), saved);
    }

    static void drawStar (juce::Graphics& g, juce::Rectangle<float> r, bool filled)
    {
        juce::Path star;
        star.addStar (r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.5f, 0.0f);
        if (filled)
        {
            g.setColour (Colours::warn);
            g.fillPath (star);
        }
        else
        {
            g.setColour (Colours::textDim);
            g.strokePath (star, juce::PathStrokeType (1.2f));
        }
    }

    // x inside the list, whatever component the event came from
    bool onStar (const juce::MouseEvent& e) { return e.getEventRelativeTo (this).x >= getVisibleRowWidth() - 34; }

    void listBoxItemClicked (int visibleRow, const juce::MouseEvent& e) override
    {
        const int row = owner.modelIndex (visibleRow);
        if (row < 0)
            return;
        owner.updateMode(); // enables "Save" for the selected row
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, "Save to library");
            m.addItem (2, "Save and load");
            m.showMenuAsync (juce::PopupMenu::Options(), [this, row] (int r)
            {
                if (r > 0) owner.saveModel (row, r == 2);
            });
            return;
        }
        if (onStar (e)) // the star: save to library without loading
            owner.saveModel (row, false);
        else            // anywhere else: save and load into the block, one click
            owner.saveModel (row, true);
    }
    void returnKeyPressed (int visibleRow) override
    {
        if (const int row = owner.modelIndex (visibleRow); row >= 0)
            owner.downloadAndLoad (row);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey || (key == juce::KeyPress::upKey && getSelectedRow() <= 0))
        {
            if (owner.modelFilter.isVisible()) owner.modelFilter.grabKeyboardFocus();
            else                               owner.toneList->grabKeyboardFocus();
            return true;
        }
        return juce::ListBox::keyPressed (key);
    }

    juce::String getTooltipForRow (int visibleRow) override
    {
        const int row = owner.modelIndex (visibleRow);
        const auto name = juce::isPositiveAndBelow (row, owner.models.size()) ? owner.models.getReference (row).name + "\n" : juce::String();
        return name + "Click / Enter: try it in the block (not saved). Star: save to your library for offline use. "
                      "Saved or tried models can be dragged onto a block in the chain.";
    }

    // a model that is on disk (saved, or previewed into the cache) can be dropped on a chain block
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override
    {
        if (rows.isEmpty() || ! juce::isPositiveAndBelow (owner.selectedTone, owner.tones.size()))
            return {};
        const int row = owner.modelIndex (rows[0]);
        if (! juce::isPositiveAndBelow (row, owner.models.size()))
            return {};
        const auto& t = owner.tones.getReference (owner.selectedTone);
        const auto& m = owner.models.getReference (row);
        auto f = vfx::t3k::Client::fileForModel (owner.libraryRoot(), t, m);
        if (! f.existsAsFile())
            f = vfx::t3k::Client::fileForModel (vfx::t3k::Client::getPreviewCacheRoot(), t, m);
        return f.existsAsFile() ? juce::var ("file:" + f.getFullPathName()) : juce::var();
    }

private:
    Tone3000Panel& owner;
};

// ===========================================================================
Tone3000Panel::Tone3000Panel (vfx::t3k::Client& c, std::function<juce::File()> root)
    : client (c), libraryRoot (std::move (root))
{
    if (juce::SystemStats::getEnvironmentVariable ("VIBEFX_T3K_SEARCHTEST", {}).isNotEmpty())
        juce::Timer::callAfterDelay (4000, [safe = juce::Component::SafePointer<Tone3000Panel> (this)]
                                     { if (safe != nullptr) safe->runSearchTest(); });

    toneList = std::make_unique<ToneList> (*this);
    modelList = std::make_unique<ModelList> (*this);
    toneScroll = std::make_unique<SmoothScroller> (*toneList);
    modelScroll = std::make_unique<SmoothScroller> (*modelList);

    // ---- login view ----
    keyLabel.setText ("TONE3000 publishable key (tone3000.com > Settings > API):", juce::dontSendNotification);
    keyLabel.setColour (juce::Label::textColourId, Colours::textDim);
    keyLabel.setFont (uiFont (12.0f));
    keyEditor.setTextToShowWhenEmpty ("paste the publishable key here", Colours::textDim);
    keyEditor.setText (client.getClientId(), false);
    getKeyButton.onClick = [] { juce::URL ("https://www.tone3000.com/settings").launchInDefaultBrowser(); };
    signInButton.onClick = [this] { startLogin(); };
    signInButton.setColour (juce::TextButton::buttonColourId, Colours::accent.withAlpha (0.8f));

    codeLabel.setJustificationType (juce::Justification::centred);
    codeLabel.setFont (uiFont (34.0f, Weight::semiBold));
    codeLabel.setColour (juce::Label::textColourId, Colours::accent);
    loginInfo.setJustificationType (juce::Justification::centredTop);
    loginInfo.setColour (juce::Label::textColourId, Colours::textDim);
    loginInfo.setFont (uiFont (13.0f));
    openActivateButton.onClick = [this] { juce::URL (activateUrl).launchInDefaultBrowser(); };
    cancelLoginButton.onClick = [this]
    {
        client.cancelLogin();
        loggingIn = false;
        updateMode();
    };

    // ---- browser view ----
    accountButton.onClick = [this]
    {
        juce::PopupMenu m;
        m.addSectionHeader ("TONE3000: " + client.getUsername());
        m.addItem (1, "Open tone3000.com");
        m.addItem (2, "Open my library folder");
        m.addSeparator();
        m.addItem (3, "Sign out");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&accountButton), [this] (int r)
        {
            if (r == 1) juce::URL ("https://www.tone3000.com").launchInDefaultBrowser();
            if (r == 2)
            {
                const auto dir = libraryRoot().getChildFile ("TONE3000");
                dir.createDirectory();
                dir.startAsProcess();
            }
            if (r == 3)
            {
                client.signOut();
                tones.clear();
                models.clear(); visibleModels.clear();
                selectedTone = -1;
                resized();
                updateMode();
            }
        });
    };

    sourceBox.addItemList ({ "Search", "Trending", "Latest", "My favorites", "My downloads", "My tones" }, 1);
    sourceBox.setSelectedId (1, juce::dontSendNotification);
    sourceBox.onChange = [this]
    {
        const auto s = currentSource();
        searchBox.setEnabled (s != Source::trending && s != Source::latest);
        sortBox.setEnabled (s == Source::search);
        runQuery (false);
    };
    sortBox.addItemList ({ "Best match", "Trending", "Most downloaded", "Newest" }, 1);
    sortBox.setSelectedId (1, juce::dontSendNotification);
    sortBox.setTooltip ("Order of search results (Best match = trending when the search box is empty)");
    sortBox.onChange = [this] { runQuery (false); };
    gearBox.addItem ("All types", 1);
    gearBox.setTooltip ("Slot filter - All types searches the whole catalog (NAM + IR)");
    for (int i = 0; i < vfx::getCategories().size(); ++i)
        gearBox.addItem (vfx::getCategoryLabel (vfx::getCategories()[i]), i + 2);
    gearBox.setSelectedId (1, juce::dontSendNotification);
    gearBox.onChange = [this] { switchSlotView (lastSlotKey); };

    searchBox.setTextToShowWhenEmpty ("Search TONE3000 (amp, pedal, creator...)", Colours::textDim);
    searchBox.onReturnKey = [this] { runQuery (false); };
    searchBox.onEscapeKey = [this] // Esc: the search box was cleared - back to the slot's default list
    {
        if (lastQueryText.isNotEmpty())
            runQuery (false);
    };
    searchBox.onDownKey = [this]
    {
        if (tones.isEmpty()) return;
        if (toneList->getSelectedRow() < 0) toneList->selectRow (0);
        toneList->grabKeyboardFocus();
    };
    modelFilter.setTextToShowWhenEmpty ("Filter this pack (mic, position, channel...)", Colours::textDim);
    modelFilter.onTextChange = [this] { refilterModels(); };
    modelFilter.onReturnKey = [this]
    {
        if (const int row = modelIndex (juce::jmax (0, modelList->getSelectedRow())); row >= 0)
            saveModel (row, true);
    };
    modelFilter.onDownKey = [this]
    {
        if (visibleModels.isEmpty()) return;
        if (modelList->getSelectedRow() < 0) modelList->selectRow (0);
        modelList->grabKeyboardFocus();
    };
    modelFilter.onUpKey = [this] { toneList->grabKeyboardFocus(); };
    retryButton.setTooltip ("Try the request again");
    retryButton.onClick = [this] { runQuery (false); };
    goButton.onClick = [this] { runQuery (false); };
    moreButton.onClick = [this] { runQuery (true); };

    toneTitle.setFont (uiFont (15.0f, Weight::semiBold));
    toneInfo.setFont (uiFont (12.0f));
    toneInfo.setColour (juce::Label::textColourId, Colours::textDim);
    toneInfo.setJustificationType (juce::Justification::topLeft);
    toneInfo.setMinimumHorizontalScale (1.0f);
    modelsCaption.setFont (capsFont (10.5f));
    modelsCaption.setColour (juce::Label::textColourId, Colours::caption);
    modelsCaption.setMinimumHorizontalScale (0.8f);

    openPageButton.setTooltip ("Open this tone on tone3000.com");
    openPageButton.onClick = [this]
    {
        if (juce::isPositiveAndBelow (selectedTone, tones.size()))
            juce::URL (tones[selectedTone].url).launchInDefaultBrowser();
    };
    favButton.setTooltip ("Add / remove from your TONE3000 favorites");
    favButton.onClick = [this]
    {
        if (! juce::isPositiveAndBelow (selectedTone, tones.size()))
            return;
        const auto id = tones[selectedTone].id;
        const bool fav = ! tones[selectedTone].isFavorite;
        client.setFavorite (id, fav, [safe = juce::Component::SafePointer<Tone3000Panel> (this), id, fav] (vfx::t3k::Result r)
        {
            if (safe == nullptr) return;
            if (! r.ok) { safe->setStatus (r.error, true); return; }
            for (auto& t : safe->tones)
                if (t.id == id) t.isFavorite = fav;
            safe->selectTone (safe->selectedTone);
            safe->toneList->repaint();
        });
    };
    downloadAllButton.setTooltip ("Save every model of this tone into your library");
    downloadAllButton.onClick = [this] { downloadAll(); };
    saveButton.setTooltip ("Save the selected model (or the first one) to your library, for offline use");
    saveButton.onClick = [this]
    {
        const int row = modelIndex (modelList->getSelectedRow());
        saveModel (row >= 0 ? row : 0, false);
    };

    status.setFont (uiFont (12.0f));
    status.setColour (juce::Label::textColourId, Colours::textDim);
    poweredBy.setFont (uiFont (11.0f), false, juce::Justification::centredRight);
    poweredBy.setColour (juce::HyperlinkButton::textColourId, Colours::textDim);

    for (auto* comp : std::initializer_list<juce::Component*> {
             &keyLabel, &keyEditor, &getKeyButton, &signInButton, &codeLabel, &loginInfo, &openActivateButton, &cancelLoginButton,
             &accountButton, &sourceBox, &gearBox, &sortBox, &searchBox, &goButton, toneList.get(), &moreButton,
             &toneTitle, &toneInfo, &openPageButton, &favButton, &downloadAllButton, &saveButton, modelList.get(), &status, &poweredBy,
             &modelFilter, &retryButton, &modelsCaption })
        addChildComponent (comp);
    status.setVisible (true);
    poweredBy.setVisible (true);

    updateMode();
}

Tone3000Panel::~Tone3000Panel()
{
    if (loggingIn)
        client.cancelLogin();
}

// ---------------------------------------------------------------------------
void Tone3000Panel::updateMode()
{
    const bool signedIn = client.isSignedIn() && ! loggingIn;
    const bool showCode = loggingIn && codeLabel.getText().isNotEmpty();

    for (auto* c : std::initializer_list<juce::Component*> { &keyLabel, &keyEditor, &getKeyButton, &signInButton })
        c->setVisible (! signedIn && ! loggingIn);
    for (auto* c : std::initializer_list<juce::Component*> { &codeLabel, &openActivateButton })
        c->setVisible (showCode);
    loginInfo.setVisible (loggingIn);
    cancelLoginButton.setVisible (loggingIn);

    for (auto* c : std::initializer_list<juce::Component*> { &accountButton, &sourceBox, &gearBox, &sortBox, &searchBox, &goButton,
                                                             toneList.get(), &toneTitle, &toneInfo, modelList.get() })
        c->setVisible (signedIn);

    const bool hasTone = signedIn && juce::isPositiveAndBelow (selectedTone, tones.size());
    modelFilter.setVisible (hasTone && models.size() > 6);
    retryButton.setVisible (signedIn && lastError.isNotEmpty() && tones.isEmpty() && ! busy);
    openPageButton.setVisible (hasTone);
    favButton.setVisible (hasTone);
    downloadAllButton.setVisible (hasTone);
    saveButton.setVisible (hasTone);
    modelsCaption.setVisible (hasTone && ! models.isEmpty());
    moreButton.setVisible (signedIn && page < totalPages && ! tones.isEmpty());

    if (signedIn)
    {
        const auto name = client.getUsername();
        accountButton.setButtonText (name.isNotEmpty() ? name : juce::String ("Account"));
    }
    resized();
    repaint();
}

void Tone3000Panel::visibilityChanged()
{
    if (isVisible() && client.isSignedIn() && ! loggingIn && (tones.isEmpty() || pendingQuery) && ! busy)
        runQuery (false);
}

void Tone3000Panel::setSlot (const juce::String& category)
{
    const int idx = vfx::getCategories().indexOf (category);
    const int id = idx >= 0 ? idx + 2 : 1;
    if (gearBox.getSelectedId() == id)
        return;
    const auto previous = currentSlot();
    gearBox.setSelectedId (id, juce::dontSendNotification);
    switchSlotView (previous);
}

// Each slot has its own search: query, source and results are kept per slot, so amp searches never
// show up while browsing cabs (and coming back to a slot shows its results without a new request).
void Tone3000Panel::switchSlotView (const juce::String& previousSlot)
{
    auto& old = slotViews[previousSlot];
    old.query = searchBox.getText();
    old.source = sourceBox.getSelectedId();
    old.tones = tones;
    old.page = page;
    old.totalPages = totalPages;

    const auto slot = currentSlot();
    lastSlotKey = slot;
    searchBox.setTextToShowWhenEmpty ("Search " + (slot.isEmpty() ? juce::String ("all of TONE3000")
                                                                  : vfx::getCategoryLabel (slot) + " on TONE3000") + "...",
                                      Colours::textDim);
    ++queryId; // drop answers for the previous slot still on their way
    busy = false;
    models.clear(); visibleModels.clear();
    modelsForTone = -1;
    selectedTone = -1;
    resized();
    toneList->deselectAllRows();

    const auto it = slotViews.find (slot);
    if (it != slotViews.end() && ! it->second.tones.isEmpty())
    {
        searchBox.setText (it->second.query, false);
        if (it->second.source > 0) sourceBox.setSelectedId (it->second.source, juce::dontSendNotification);
        tones = it->second.tones;
        page = it->second.page;
        totalPages = it->second.totalPages;
        toneList->updateContent();
        modelList->updateContent();
        toneList->repaint();
        setStatus (juce::String (tones.size()) + " tones");
        toneTitle.setText ({}, juce::dontSendNotification);
        toneInfo.setText ("Select a tone to try it.", juce::dontSendNotification);
        updateMode();
        return;
    }

    searchBox.setText (it != slotViews.end() ? it->second.query : juce::String(), false);
    tones.clear();
    toneList->updateContent();
    modelList->updateContent();
    // Query now if the user is looking, otherwise when the tab is shown (saves rate limit).
    if (isShowing())
        runQuery (false);
    else
        pendingQuery = true;
}

namespace
{
// Dev self-test: VIBEFX_T3K_SELFTEST=1 opens the first search result and saves its first model,
// like clicking the star, so the download path can be checked without the mouse.
bool selfTestWanted() { return juce::SystemStats::getEnvironmentVariable ("VIBEFX_T3K_SELFTEST", {}).isNotEmpty(); }
int selfTestStage = 0;
}

void Tone3000Panel::logLine (const juce::String& line)
{
    const auto f = libraryRoot().getChildFile (".vibefx").getChildFile ("tone3000.log");
    f.getParentDirectory().createDirectory();
    if (f.getSize() > 512 * 1024)
        f.deleteFile();
    f.appendText (juce::Time::getCurrentTime().toString (true, true, true, true) + "  " + line + juce::newLine, false, false, nullptr);
}

// Dev search test: VIBEFX_T3K_SEARCHTEST=1 runs a fixed set of slot searches through the client and
// logs what comes back (count, total, skipped formats, first titles) to tone3000.log.
void Tone3000Panel::runSearchTest()
{
    struct Case { const char* slot; const char* query; const char* sort; };
    static const Case cases[] = {
        { "Drive", "", "" }, { "Drive", "tube screamer", "" }, { "Drive", "klon", "" }, { "Drive", "vibe", "" },
        { "Drive", "", "downloads-all-time" }, { "Modulation", "", "" }, { "Modulation", "flanger", "" },
        { "Amp", "5150", "" }, { "Cab", "v30", "" }, { "Reverb", "", "" }, { "Delay", "", "" }, { "", "fuzz", "" }, { "Distortion", "", "" }, { "Distortion", "rat", "" },
    };
    auto step = std::make_shared<std::function<void (int)>>();
    *step = [safe = juce::Component::SafePointer<Tone3000Panel> (this), step] (int i)
    {
        if (safe == nullptr || i >= (int) std::size (cases))
        {
            if (safe != nullptr) safe->logLine ("searchtest: done");
            return;
        }
        const auto c = cases[i];
        safe->client.fetchTones (vfx::t3k::Source::search, c.query, c.slot, 1, c.sort,
            [safe, step, i, c] (vfx::t3k::Result r, vfx::t3k::Page p)
            {
                if (safe == nullptr) return;
                juce::StringArray titles;
                for (int k = 0; k < juce::jmin (6, p.tones.size()); ++k)
                    titles.add (p.tones[k].title + " {" + p.tones[k].gear + "}");
                safe->logLine (juce::String ("searchtest: slot=") + c.slot + " q='" + c.query + "' sort=" + c.sort
                               + (r.ok ? "" : " ERROR " + r.error)
                               + " -> shown " + juce::String (p.tones.size()) + " / received " + juce::String (p.received)
                               + " (unsupported " + juce::String (p.unsupported) + "), total " + juce::String (p.total)
                               + ", pages " + juce::String (p.totalPages) + " | " + titles.joinIntoString ("; "));
                juce::Timer::callAfterDelay (1500, [step, i] { (*step) (i + 1); });
            });
    };
    (*step) (0);
}

void Tone3000Panel::setStatus (const juce::String& s, bool isError)
{
    if (isError || selfTestWanted())
        logLine ((isError ? "ERROR " : "") + s);
    status.setText (s, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, isError ? Colours::warn : Colours::textDim);
    status.setTooltip (s);
}

void Tone3000Panel::startLogin()
{
    const auto key = keyEditor.getText().trim();
    if (key.isEmpty())
    {
        setStatus ("Paste your publishable key first (Get a key...).", true);
        return;
    }
    if (key.startsWith ("t3k_cs_"))
    {
        setStatus ("That is a SECRET key - use the publishable key instead.", true);
        return;
    }
    client.setClientId (key);
    loggingIn = true;
    codeLabel.setText ({}, juce::dontSendNotification);
    loginInfo.setText ("Asking TONE3000 for a sign-in code...", juce::dontSendNotification);
    setStatus ({});
    updateMode();

    auto safe = juce::Component::SafePointer<Tone3000Panel> (this);
    client.startDeviceLogin (
        [safe] (vfx::t3k::Result r, vfx::t3k::DeviceCode code)
        {
            if (safe == nullptr) return;
            if (! r.ok)
            {
                safe->loggingIn = false;
                safe->setStatus (r.error, true);
                safe->updateMode();
                return;
            }
            safe->activateUrl = code.verifyUriComplete.isNotEmpty() ? code.verifyUriComplete : code.verifyUri;
            safe->codeLabel.setText (code.userCode, juce::dontSendNotification);
            safe->loginInfo.setText ("Open " + code.verifyUri + ",\nsign in and confirm this code.\nWaiting for confirmation...",
                                     juce::dontSendNotification);
            juce::URL (safe->activateUrl).launchInDefaultBrowser();
            safe->updateMode();
        },
        [safe] (vfx::t3k::Result r)
        {
            if (safe == nullptr) return;
            safe->loggingIn = false;
            safe->codeLabel.setText ({}, juce::dontSendNotification);
            if (r.ok)
            {
                safe->setStatus ("Signed in.");
                safe->updateMode();
                safe->runQuery (false);
            }
            else
            {
                safe->setStatus (r.error, true);
                safe->updateMode();
            }
        });
}

Source Tone3000Panel::currentSource() const
{
    switch (sourceBox.getSelectedId())
    {
        case 2: return Source::trending;
        case 3: return Source::latest;
        case 4: return Source::favorited;
        case 5: return Source::downloaded;
        case 6: return Source::created;
        default: return Source::search;
    }
}

juce::String Tone3000Panel::currentSort() const
{
    switch (sortBox.getSelectedId())
    {
        case 2: return "trending";
        case 3: return "downloads-all-time";
        case 4: return "newest";
        default: return "best-match";
    }
}

juce::String Tone3000Panel::currentSlot() const
{
    const int idx = gearBox.getSelectedId() - 2;
    return juce::isPositiveAndBelow (idx, vfx::getCategories().size()) ? vfx::getCategories()[idx] : juce::String();
}

void Tone3000Panel::runQuery (bool append)
{
    if (! client.isSignedIn())
        return;
    const int wantPage = append ? page + 1 : 1;
    if (! append)
        autoFillLeft = 3;
    const int id = ++queryId;
    busy = true;
    pendingQuery = false;
    lastError = {};
    lastQueryText = searchBox.getText().trim();
    setStatus ("Loading...");
    if (! append)
    {
        // don't leave the previous slot's results on screen while the new ones load
        tones.clear();
        models.clear(); visibleModels.clear();
        selectedTone = -1;
        resized();
        toneList->deselectAllRows();
        toneList->updateContent();
        modelList->updateContent();
        toneList->repaint();
    }

    client.fetchTones (currentSource(), searchBox.getText().trim(), currentSlot(), wantPage, currentSort(),
                       [safe = juce::Component::SafePointer<Tone3000Panel> (this), id, append] (vfx::t3k::Result r, vfx::t3k::Page p)
    {
        if (safe == nullptr || id != safe->queryId)
            return; // a newer query replaced this one
        safe->busy = false;
        if (! r.ok)
        {
            safe->lastError = r.error.isNotEmpty() ? r.error : juce::String ("Request failed");
            safe->setStatus (safe->lastError, true);
            safe->updateMode(); // shows Retry when nothing is on screen
            safe->toneList->repaint();
            return;
        }
        safe->lastError = {};
        if (! append)
        {
            safe->tones.clear();
            safe->models.clear(); safe->visibleModels.clear();
            safe->selectedTone = -1;
            safe->resized();
            safe->toneList->deselectAllRows();
        }
        safe->tones.addArray (p.tones);
        safe->page = p.page;
        safe->totalPages = p.totalPages;
        safe->toneList->updateContent();
        safe->modelList->updateContent();
        safe->toneList->repaint();
        // A page the slot filter thinned out: fetch the next one right away (up to 3 extra pages)
        // so the list is not left with a handful of results while more exist.
        if (p.page < p.totalPages && p.tones.size() < 12 && safe->autoFillLeft > 0 && ! p.fixedList)
        {
            --safe->autoFillLeft;
            safe->toneList->updateContent();
            safe->runQuery (true);
            return;
        }
        juce::String msg;
        if (safe->tones.isEmpty())
            msg = p.unsupported > 0 ? "Nothing playable found (" + juce::String (p.unsupported) + " AIDA-X / Proteus tones skipped)."
                                    : juce::String ("Nothing found - try other words or All types.");
        else if (p.fixedList)
            msg = "Top 10 from TONE3000 (" + juce::String (safe->tones.size()) + " fit this slot) - use Search for the full catalog";
        else
            msg = juce::String (safe->tones.size()) + " tones"
                  + (p.total > safe->tones.size() ? " of " + juce::String (p.total) + " found" : juce::String())
                  + (p.page < p.totalPages ? " - More results below" : juce::String());
        safe->setStatus (msg);
        safe->toneTitle.setText ({}, juce::dontSendNotification);
        safe->toneInfo.setText (safe->tones.isEmpty() ? juce::String() : juce::String ("Select a tone to see its models."),
                                juce::dontSendNotification);
        safe->updateMode();
        if (selfTestWanted() && selfTestStage == 0 && ! safe->tones.isEmpty())
        {
            selfTestStage = 1;
            // VIBEFX_T3K_SELFTEST=<n>: click tone n (preview), then press Save 6 s later
            const int n = juce::jlimit (0, safe->tones.size() - 1,
                                        juce::SystemStats::getEnvironmentVariable ("VIBEFX_T3K_SELFTEST", "0").getIntValue());
            safe->selectTone (n);
            safe->activateTone (n);
            juce::Timer::callAfterDelay (6000, [safe]
            {
                if (safe == nullptr) return;
                safe->logLine ("selftest: pressing Save");
                safe->saveButton.triggerClick();
            });
        }
    });
}

void Tone3000Panel::selectTone (int row)
{
    if (! juce::isPositiveAndBelow (row, tones.size()))
        return;
    const bool changed = row != selectedTone;
    const bool opening = selectedTone < 0;
    selectedTone = row;
    if (opening)
    {
        resized();
        toneList->scrollToEnsureRowIsOnscreen (row);
    }
    const auto& t = tones.getReference (row);

    toneTitle.setText (t.title, juce::dontSendNotification);
    juce::String info = "by " + t.creatorName + "  |  " + t.gearLabel() + "  |  License: " + licenseLabel (t.license);
    if (t.makes.size() > 0)
        info << "\n" << t.makes.joinIntoString (", ");
    if (! t.isIr() && (t.slot == "Modulation" || t.slot == "Delay"))
        info = "by " + t.creatorName + "  |  License: " + licenseLabel (t.license)
             + "\nNAM captures the pedal's tone, not its " + (t.slot == "Delay" ? "echoes." : "movement.");
    toneInfo.setText (info, juce::dontSendNotification);
    favButton.setButtonText (t.isFavorite ? "Unfav" : "Fav");
    updateMode();

    if (! changed)
        return;
    models.clear(); visibleModels.clear();
    modelsForTone = -1;
    modelList->updateContent();
    const int id = ++modelsQueryId;
    setStatus ("Loading models...");
    client.fetchModels (t.id, [safe = juce::Component::SafePointer<Tone3000Panel> (this), id] (vfx::t3k::Result r, juce::Array<vfx::t3k::Model> ms)
    {
        if (safe == nullptr || id != safe->modelsQueryId)
            return;
        if (! r.ok)
        {
            safe->setStatus (r.error, true);
            return;
        }
        safe->models = ms;
        safe->modelsCaption.setText (ms.size() == 1 ? juce::String ("1 capture in this pack")
                                                    : juce::String (ms.size()) + " captures in this pack - channels / settings / mics. Click one to play it",
                                     juce::dontSendNotification);
        safe->modelFilter.setText ({}, false);
        safe->refilterModels();
        safe->modelList->updateContent();
        safe->modelList->repaint();
        safe->modelsForTone = safe->tones[safe->selectedTone].id;
        safe->setStatus (juce::String (ms.size()) + (ms.size() == 1 ? " model" : " models") + " - click one to load it"
                         + (ms.size() > 6 ? ", or filter the pack" : ""));
        safe->updateMode();
        if (safe->autoLoadTone == safe->modelsForTone && ! ms.isEmpty())
        {
            safe->autoLoadTone = -1;
            safe->modelList->selectRow (0, false, true);
            safe->saveModel (juce::jmax (0, safe->modelIndex (0)), true);
        }

    });
}

void Tone3000Panel::downloadAndLoad (int modelRow) { saveModel (modelRow, true); }

void Tone3000Panel::refilterModels()
{
    visibleModels.clearQuick();
    const auto words = juce::StringArray::fromTokens (modelFilter.getText().toLowerCase(), " ", {});
    for (int i = 0; i < models.size(); ++i)
    {
        const auto name = models.getReference (i).name.toLowerCase();
        bool match = true;
        for (auto& w : words)
            if (w.isNotEmpty() && ! name.contains (w)) { match = false; break; }
        if (match)
            visibleModels.add (i);
    }
    modelList->deselectAllRows();
    modelList->updateContent();
    modelList->repaint();
    if (models.size() > 0 && visibleModels.isEmpty())
        setStatus ("No model in this pack matches \"" + modelFilter.getText() + "\" - Esc clears the filter.");
}

juce::String Tone3000Panel::emptyText() const
{
    if (busy)
        return "Loading...";
    if (lastError.isNotEmpty())
        return "Couldn't get results from TONE3000:\n" + lastError
             + "\n\nCheck your connection - your saved models still work offline (Local tab).";
    if (lastQueryText.isNotEmpty())
        return "Nothing found for \"" + lastQueryText + "\".\nTry other words, or Esc to clear the search.";
    return {};
}

void Tone3000Panel::activateTone (int row)
{
    if (! juce::isPositiveAndBelow (row, tones.size()))
        return;
    if (row != selectedTone)
        selectTone (row);
    const auto id = tones.getReference (row).id;
    if (modelsForTone == id && ! models.isEmpty())
    {
        const int sel = modelIndex (modelList->getSelectedRow());
        saveModel (sel >= 0 ? sel : 0, true); // models already here: load now
    }
    else
    {
        autoLoadTone = id; // load as soon as the model list arrives
        setStatus ("Loading " + tones.getReference (row).title + "...");
    }
}

// loadAfter = preview: play the model without adding it to the library. It is downloaded into the
// preview cache (outside the library) unless it is already saved. Save (star / Save button) is the
// only thing that puts a model into the library: copied from the cache when it was previewed, so it
// works offline right away; blocks playing the cached copy are switched to the saved one.
void Tone3000Panel::saveModel (int modelRow, bool loadAfter)
{
    if (! juce::isPositiveAndBelow (selectedTone, tones.size()) || ! juce::isPositiveAndBelow (modelRow, models.size()))
        return;
    const auto tone = tones[selectedTone];
    const auto model = models[modelRow];
    const auto libFile = vfx::t3k::Client::fileForModel (libraryRoot(), tone, model);
    const auto cacheFile = vfx::t3k::Client::fileForModel (vfx::t3k::Client::getPreviewCacheRoot(), tone, model);
    auto safe = juce::Component::SafePointer<Tone3000Panel> (this);

    if (loadAfter)
    {
        if (libFile.existsAsFile() || cacheFile.existsAsFile())
        {
            const auto f = libFile.existsAsFile() ? libFile : cacheFile;
            if (onLoadFile) setStatus (onLoadFile (f, tone.slot) + (f == cacheFile ? "  (Live / Temp - Save to keep it)" : ""));
            return;
        }
        setStatus ("Loading " + model.name + "...");
        logLine ("preview: " + tone.title + " / " + model.name + " -> " + cacheFile.getFullPathName());
        client.downloadModels (tone, { model }, vfx::t3k::Client::getPreviewCacheRoot(), nullptr,
                               [safe, cacheFile, slot = tone.slot] (vfx::t3k::Result r, juce::Array<juce::File> files)
        {
            if (safe == nullptr) return;
            if (files.contains (cacheFile))
            {
                if (safe->onLoadFile)
                    safe->setStatus (safe->onLoadFile (cacheFile, slot) + "  (Live / Temp - Save to keep it)");
            }
            else
            {
                safe->setStatus ((r.error.isNotEmpty() ? r.error : juce::String ("Download failed."))
                                     + (r.status != 0 ? " (HTTP " + juce::String (r.status) + ")" : juce::String()), true);
            }
            safe->modelList->repaint();
        });
        return;
    }

    if (libFile.existsAsFile())
    {
        setStatus ("Already in your library: " + libFile.getFileName());
        return;
    }

    // previewed before: copy it (and its picture) from the cache - no download needed
    if (cacheFile.existsAsFile())
    {
        libFile.getParentDirectory().createDirectory();
        cacheFile.copyFileTo (libFile);
        const auto pic = cacheFile.getParentDirectory().getChildFile ("preview.jpg");
        if (pic.existsAsFile())
            pic.copyFileTo (libFile.getParentDirectory().getChildFile ("preview.jpg"));
    }

    setStatus ("Saving " + model.name + " to your library...");
    logLine ("save: " + tone.title + " / " + model.name + " -> " + libFile.getFullPathName());
    // downloads only what is missing, then writes tone.json (creator, license, slot, tags) next to it
    client.downloadModels (tone, { model }, libraryRoot(), nullptr,
                           [safe, libFile, cacheFile] (vfx::t3k::Result r, juce::Array<juce::File> files)
    {
        if (safe == nullptr) return;
        if (files.contains (libFile))
        {
            safe->setStatus ("Saved to library (works offline): " + libFile.getFileName());
            if (safe->onLibraryChanged) safe->onLibraryChanged();
            if (safe->onModelSaved) safe->onModelSaved (cacheFile, libFile);
        }
        else
        {
            safe->setStatus ((r.error.isNotEmpty() ? r.error : juce::String ("Download failed."))
                                 + (r.status != 0 ? " (HTTP " + juce::String (r.status) + ")" : juce::String()), true);
        }
        safe->modelList->repaint();
        safe->toneList->repaint();
    });
}

void Tone3000Panel::downloadAll()
{
    if (! juce::isPositiveAndBelow (selectedTone, tones.size()) || models.isEmpty())
        return;
    const auto tone = tones[selectedTone];
    downloadAllButton.setEnabled (false);
    setStatus ("Downloading 0 / " + juce::String (models.size()) + "...");
    auto safe = juce::Component::SafePointer<Tone3000Panel> (this);
    client.downloadModels (tone, models, libraryRoot(),
        [safe] (int done, int total)
        {
            if (safe == nullptr) return;
            safe->setStatus ("Downloading " + juce::String (done) + " / " + juce::String (total) + "...");
            safe->modelList->repaint();
        },
        [safe, tone, models = models] (vfx::t3k::Result r, juce::Array<juce::File> files)
        {
            if (safe == nullptr) return;
            safe->downloadAllButton.setEnabled (true);
            auto switchPreviews = [&]
            {
                // models of this tone being previewed now play from the library (like a single Save)
                for (auto& m : models)
                {
                    const auto lib = vfx::t3k::Client::fileForModel (safe->libraryRoot(), tone, m);
                    const auto cache = vfx::t3k::Client::fileForModel (vfx::t3k::Client::getPreviewCacheRoot(), tone, m);
                    if (files.contains (lib) && cache.existsAsFile() && safe->onModelSaved)
                        safe->onModelSaved (cache, lib);
                }
            };
            if (r.error.isNotEmpty())
                safe->setStatus ("Saved " + juce::String (files.size()) + ", some failed: " + r.error.upToFirstOccurrenceOf ("\n", false, false), true);
            else
                safe->setStatus ("Saved " + juce::String (files.size()) + " files to your library.");
            if (! files.isEmpty() && safe->onLibraryChanged)
                safe->onLibraryChanged();
            if (safe != nullptr && ! files.isEmpty())
                switchPreviews();
            if (safe == nullptr) return;
            safe->modelList->repaint();
            safe->toneList->repaint();
        });
}

// ---------------------------------------------------------------------------
void Tone3000Panel::paint (juce::Graphics& g)
{
    depth::raised (g, getLocalBounds().toFloat(), 10.0f);
    g.setColour (Colours::text);
    g.setFont (uiFont (16.0f, Weight::semiBold));
    g.drawText ("TONE3000", 14, 10, 120, 24, juce::Justification::centredLeft);

    if (! client.isSignedIn() && ! loggingIn)
    {
        g.setColour (Colours::textDim);
        g.setFont (uiFont (13.0f));
        g.drawFittedText ("Browse and download NAM captures and IRs from TONE3000 right here. "
                          "Everything you download is saved to your library folder and works offline.\n\n"
                          "One-time setup: create a publishable API key on tone3000.com (Settings > API), "
                          "paste it below and sign in.",
                          getLocalBounds().reduced (16).withTrimmedTop (36).withHeight (130), juce::Justification::topLeft, 9);
    }

    if (toneList->isVisible())
    {
        g.setColour (Colours::outline);
        g.fillRect (12, toneTitle.getY() - 6, getWidth() - 24, 1);
    }
}

void Tone3000Panel::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto top = r.removeFromTop (26);
    accountButton.setBounds (top.removeFromRight (130));

    auto bottom = r.removeFromBottom (18);
    poweredBy.setBounds (bottom.removeFromRight (130));
    status.setBounds (bottom);
    r.removeFromBottom (4);

    // login view
    {
        auto l = getLocalBounds().reduced (16).withTrimmedTop (36 + 136);
        keyLabel.setBounds (l.removeFromTop (20));
        auto row = l.removeFromTop (26);
        getKeyButton.setBounds (row.removeFromRight (90));
        row.removeFromRight (6);
        keyEditor.setBounds (row);
        l.removeFromTop (12);
        signInButton.setBounds (l.removeFromTop (32));

        auto c = getLocalBounds().reduced (16).withTrimmedTop (60);
        codeLabel.setBounds (c.removeFromTop (60));
        loginInfo.setBounds (c.removeFromTop (70));
        auto brow = c.removeFromTop (28);
        cancelLoginButton.setBounds (brow.removeFromRight (80));
        brow.removeFromRight (8);
        openActivateButton.setBounds (brow);
    }

    // browser view
    r.removeFromTop (8);
    auto row1 = r.removeFromTop (26);
    sourceBox.setBounds (row1.removeFromLeft (row1.getWidth() / 2 - 3));
    row1.removeFromLeft (6);
    gearBox.setBounds (row1);
    r.removeFromTop (6);
    auto row2 = r.removeFromTop (26);
    goButton.setBounds (row2.removeFromRight (44));
    row2.removeFromRight (6);
    sortBox.setBounds (row2.removeFromRight (juce::jmin (130, row2.getWidth() / 3)));
    row2.removeFromRight (6);
    searchBox.setBounds (row2);
    r.removeFromTop (6);

    // with no tone picked the list takes the whole height; picking one opens the details below
    const bool details = selectedTone >= 0;
    auto listArea = details ? r.removeFromTop (juce::roundToInt (r.getHeight() * 0.62f)) : r.removeFromTop (r.getHeight() - 30);
    if (moreButton.isVisible())
    {
        moreButton.setBounds (listArea.removeFromBottom (24));
        listArea.removeFromBottom (4);
    }
    toneList->setBounds (listArea);
    retryButton.setBounds (listArea.withSizeKeepingCentre (90, 26).translated (0, 60));

    if (! details)
    {
        toneInfo.setBounds (r.withTrimmedTop (6));
        for (juce::Component* c : { (juce::Component*) &toneTitle, (juce::Component*) &downloadAllButton, (juce::Component*) &saveButton,
                                    (juce::Component*) &favButton, (juce::Component*) &openPageButton, (juce::Component*) modelList.get(),
                                    (juce::Component*) &modelFilter })
            c->setBounds ({});
        modelsCaption.setBounds ({});
        return;
    }
    r.removeFromTop (12);
    toneTitle.setBounds (r.removeFromTop (20));
    toneInfo.setBounds (r.removeFromTop (32));
    auto brow = r.removeFromTop (24);
    downloadAllButton.setBounds (brow.removeFromRight (64));
    brow.removeFromRight (6);
    saveButton.setBounds (brow.removeFromRight (52));
    brow.removeFromRight (6);
    favButton.setBounds (brow.removeFromRight (56));
    brow.removeFromRight (6);
    openPageButton.setBounds (brow.removeFromRight (56));
    r.removeFromTop (8);
    modelsCaption.setBounds (r.removeFromTop (16));
    r.removeFromTop (2);
    if (modelFilter.isVisible())
    {
        modelFilter.setBounds (r.removeFromTop (24));
        r.removeFromTop (4);
    }
    modelList->setBounds (r);
}
