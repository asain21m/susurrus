#pragma once

#include "../Chain.h"
#include "../Tone3000/Tone3000Client.h"

// My library - data layout
// ------------------------
// <library>/                         any folder the user picks (default Documents/VibeFX/Library)
//   TONE3000/<creator>/<tone> [id]/  one folder per saved TONE3000 tone
//       *.nam | *.wav                the model files
//       tone.json                    TONE3000 metadata (creator, license, link, tags) +
//                                    "vibefx": { category, title, creator, tags, description, preview }
//       preview.jpg                  tone image
//   <anything else>/*.nam|*.wav      the user's own files
//   .vibefx/library.json             the user's edits, by path relative to the library:
//                                    { "items": { "<rel path>": { "name", "category", "favorite" } } }
//
// Category (slot) of a file: user override -> tone.json vibefx.category -> classified from the
// TONE3000 metadata -> unknown (shown in every slot that can load that file type).
struct LibraryItem
{
    juce::File file;
    juce::String name;          // display name (user rename or file name)
    juce::String tone, creator, description;
    juce::String category;      // VibeFX slot, "" = unknown
    juce::StringArray tags;
    juce::File preview;
    juce::String baseName, baseCategory; // before the user's edits (library.json)
    bool favorite = false;
    bool fromTone3000 = false;
    juce::String searchText;

    bool fits (const juce::String& slot) const
    {
        if (! vfx::categoryAcceptsFile (slot, file))
            return false;
        return category.isEmpty() || category == slot;
    }
};

class LibraryIndex
{
public:
    void rescan (const juce::File& root)
    {
        items.clear();
        folder = root;
        loadUserData();
        std::map<juce::String, juce::var> toneInfo; // folder path -> parsed tone.json (or void)

        if (root.isDirectory())
        {
            for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*.nam;*.wav;*.aif;*.aiff", juce::File::findFiles))
            {
                const auto f = entry.getFile();
                LibraryItem it;
                it.file = f;
                it.name = f.getFileNameWithoutExtension();

                const auto dir = f.getParentDirectory();
                auto found = toneInfo.find (dir.getFullPathName());
                if (found == toneInfo.end())
                {
                    const auto json = dir.getChildFile ("tone.json");
                    found = toneInfo.emplace (dir.getFullPathName(),
                                              json.existsAsFile() ? juce::JSON::parse (json) : juce::var()).first;
                }
                const auto& info = found->second;
                const auto& tone = info["tone"];
                const auto& meta = info["vibefx"];
                if (tone.isObject())
                {
                    it.fromTone3000 = true;
                    it.tone = tone["title"].toString();
                    it.creator = tone["user"]["display_name"].toString();
                    if (it.creator.isEmpty())
                        it.creator = tone["user"]["username"].toString();
                    it.description = tone["description"].toString();
                    if (auto* tagArr = tone["tags"].getArray())
                        for (auto& tg : *tagArr)
                            it.tags.add (tg.isObject() ? tg["name"].toString() : tg.toString());

                    it.category = meta["category"].toString();
                    if (it.category.isEmpty())
                    {
                        auto fmt = tone["format"].toString();
                        if (fmt.isEmpty()) fmt = f.hasFileExtension ("nam") ? "nam" : "ir";
                        it.category = vfx::t3k::Tone::classifySlot (tone["gear"].toString(), fmt,
                                                                    it.tone + " " + it.tags.joinIntoString (" "));
                    }
                    const auto prev = dir.getChildFile (meta["preview"].toString().isNotEmpty() ? meta["preview"].toString() : "preview.jpg");
                    if (prev.existsAsFile())
                        it.preview = prev;
                }

                it.baseName = it.name;
                it.baseCategory = it.category;
                applyUserEdits (it); // user edits win
                items.add (it);
                if (items.size() >= 50000)
                    break;
            }
        }

        sortItems();
        if (onChanged) onChanged();
    }

    // slot: "" = everything
    juce::Array<LibraryItem> filter (const juce::String& slot, const juce::String& query, bool favoritesOnly = false) const
    {
        juce::Array<LibraryItem> out;
        const auto words = juce::StringArray::fromTokens (query.toLowerCase(), " ", {});
        for (auto& it : items)
        {
            if (slot.isNotEmpty() && ! it.fits (slot))
                continue;
            if (favoritesOnly && ! it.favorite)
                continue;
            bool match = true;
            for (auto& w : words)
                if (w.isNotEmpty() && ! it.searchText.contains (w)) { match = false; break; }
            if (match)
                out.add (it);
        }
        return out;
    }

    // ---- user edits (saved to .vibefx/library.json) ----
    // Applied in memory at once (no folder rescan); false if library.json could not be written.
    bool setFavorite (const juce::File& f, bool fav) { return setUserValue (f, "favorite", fav); }
    bool rename (const juce::File& f, const juce::String& name) { return setUserValue (f, "name", name.trim()); }
    bool setCategory (const juce::File& f, const juce::String& cat) { return setUserValue (f, "category", cat); }

    // Moves the file to the recycle bin; removes the tone folder too when nothing is left in it.
    bool moveToTrash (const juce::File& f)
    {
        if (! f.moveToTrash())
            return false;
        userItems.erase (relPath (f));
        saveUserData();
        items.removeIf ([&f] (const LibraryItem& it) { return it.file == f; });
        const auto dir = f.getParentDirectory();
        if (dir.getChildFile ("tone.json").existsAsFile() && dir.findChildFiles (juce::File::findFiles, false, "*.nam;*.wav;*.aif;*.aiff").isEmpty())
            dir.moveToTrash();
        return true;
    }

    const juce::Array<LibraryItem>& getItems() const { return items; }
    juce::File getFolder() const { return folder; }
    const LibraryItem* find (const juce::File& f) const
    {
        for (auto& it : items)
            if (it.file == f)
                return &it;
        return nullptr;
    }

    std::function<void()> onChanged;

private:
    juce::File dataFile() const { return folder.getChildFile (".vibefx").getChildFile ("library.json"); }
    juce::String relPath (const juce::File& f) const { return f.getRelativePathFrom (folder).replaceCharacter ('\\', '/'); }

    void loadUserData()
    {
        userItems.clear();
        const auto file = dataFile();
        if (! file.existsAsFile())
            return;
        juce::var j;
        const auto parsed = juce::JSON::parse (file.loadFileAsString(), j);
        if (parsed.failed() || ! j.isObject())
        {
            // never overwrite a damaged file silently: keep a copy, start from an empty set
            file.copyFileTo (file.getSiblingFile ("library.broken-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + ".json"));
            return;
        }
        if (auto* obj = j["items"].getDynamicObject())
            for (auto& prop : obj->getProperties())
                userItems[prop.name.toString()] = prop.value;
    }

    bool saveUserData()
    {
        auto* itemsObj = new juce::DynamicObject();
        for (auto& [path, v] : userItems)
            itemsObj->setProperty (juce::Identifier (path), v);
        auto* root = new juce::DynamicObject();
        root->setProperty ("version", 1);
        root->setProperty ("items", juce::var (itemsObj));
        const auto file = dataFile();
        if (! file.getParentDirectory().createDirectory())
            return false;
        // write a temporary file, then swap it in: a crash or a full disk never leaves half a file
        juce::TemporaryFile tmp (file);
        if (! tmp.getFile().replaceWithText (juce::JSON::toString (juce::var (root))))
            return false;
        return tmp.overwriteTargetFileWithTemporary();
    }

    bool setUserValue (const juce::File& f, const char* key, const juce::var& value)
    {
        auto& entry = userItems[relPath (f)];
        if (! entry.isObject())
            entry = juce::var (new juce::DynamicObject());
        entry.getDynamicObject()->setProperty (key, value);
        const bool saved = saveUserData();
        for (auto& it : items)
            if (it.file == f)
                applyUserEdits (it);
        sortItems();
        if (onChanged) onChanged();
        return saved;
    }

    void applyUserEdits (LibraryItem& it) const
    {
        it.name = it.baseName;
        it.category = it.baseCategory;
        it.favorite = false;
        if (auto found = userItems.find (relPath (it.file)); found != userItems.end() && found->second.isObject())
        {
            const auto& user = found->second;
            if (user["name"].toString().isNotEmpty()) it.name = user["name"].toString();
            if (user.hasProperty ("category"))        it.category = user["category"].toString();
            it.favorite = (bool) user["favorite"];
        }
        it.searchText = (relPath (it.file) + " " + it.name + " " + it.tone + " " + it.creator + " "
                         + it.tags.joinIntoString (" ")).toLowerCase();
    }

    void sortItems()
    {
        std::sort (items.begin(), items.end(), [] (const LibraryItem& a, const LibraryItem& b)
        {
            if (a.favorite != b.favorite) return a.favorite; // favorites first
            return a.name.compareNatural (b.name) < 0;
        });
    }

    juce::Array<LibraryItem> items;
    juce::File folder;
    std::map<juce::String, juce::var> userItems;
};
