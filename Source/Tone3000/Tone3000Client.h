#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_data_structures/juce_data_structures.h>

// Client for the public TONE3000 API (https://www.tone3000.com/api).
//
// Sign-in uses the OAuth device flow: the plugin shows a short code, the user confirms it
// on tone3000.com/activate. Only the *publishable* key (client id) is used - never a secret key.
// All network work runs on a background pool; callbacks arrive on the message thread.
namespace vfx::t3k
{

struct Tone
{
    juce::int64 id = 0;
    juce::String title, description, gear, format, license, url;
    juce::String creator, creatorName, avatarUrl, imageUrl;
    juce::StringArray makes, tags, sizes;
    juce::String slot; // VibeFX slot category this tone belongs to (Amp, Cab, Drive, Modulation, ...)
    int modelsCount = 0, downloads = 0, favorites = 0;
    bool isFavorite = false;
    juce::var raw;

    static Tone fromVar (const juce::var&);

    // Maps TONE3000 gear / format / tags / title onto VibeFX slots:
    //   nam + amp|amp-cab|full-rig -> Amp          ir + space or reverb words -> Reverb
    //   nam + chorus/flanger/phaser/tremolo/vibrato/rotary/uni-vibe -> Modulation
    //   delay/echo words -> Delay                  compressor/limiter -> Dynamics
    //   eq/equalizer -> EQ                         other ir -> Cab, other nam -> Drive
    static juce::String classifySlot (const juce::String& gear, const juce::String& format, const juce::String& text);
    juce::String gearLabel() const;
    bool isIr() const { return format == "ir"; }
    bool isSupported() const { return format == "nam" || format == "ir"; }
    bool fitsSlot (const juce::String& slot, bool serverFiltered) const;
};

struct Model
{
    juce::int64 id = 0, toneId = 0;
    juce::String name, size, url, architecture;
    juce::var raw;

    static Model fromVar (const juce::var&);
};

enum class Source { search, trending, latest, favorited, downloaded, created };

struct Result
{
    bool ok = false;
    int status = 0;
    juce::String error;
    juce::var json;
};

struct Page
{
    juce::Array<Tone> tones;
    int page = 1, totalPages = 1, total = 0;
    int received = 0, unsupported = 0;   // items the server sent / skipped as unplayable formats
    bool fixedList = false;              // trending / latest: always the top 10, no pages
};

struct DeviceCode
{
    juce::String userCode, verifyUri, verifyUriComplete;
};

class Client
{
public:
    explicit Client (juce::ApplicationProperties& props);
    ~Client();

    // ---- account ----
    juce::String getClientId() const;
    void setClientId (const juce::String& id);
    bool isSignedIn() const;
    juce::String getUsername() const;
    void signOut();

    // Starts the device flow: onCode gets the code to show, onDone fires when the user
    // confirmed it (or it failed / expired / was cancelled).
    void startDeviceLogin (std::function<void (Result, DeviceCode)> onCode, std::function<void (Result)> onDone);
    void cancelLogin() { loginCancelled = true; }

    // ---- catalogue ----
    // slot: "" (all gear) or a VibeFX category (Amp, Cab, Drive, Modulation, Delay, Reverb, EQ, Dynamics)
    // sort: best-match, trending, downloads-all-time, newest (search only; empty = automatic)
    void fetchTones (Source, const juce::String& query, const juce::String& slot, int page,
                     const juce::String& sort, std::function<void (Result, Page)> done);
    void fetchModels (juce::int64 toneId, std::function<void (Result, juce::Array<Model>)> done);
    void setFavorite (juce::int64 toneId, bool fav, std::function<void (Result)> done);

    // Downloads the given models of a tone into libraryRoot/TONE3000/<creator>/<tone>/ and writes
    // tone.json next to them (creator, license, link - kept as TONE3000's terms require).
    // Also saves the tone's preview image and VibeFX metadata (slot category, tags) in tone.json.
    void downloadModels (const Tone&, const juce::Array<Model>&, const juce::File& libraryRoot,
                         std::function<void (int done, int total)> progress,
                         std::function<void (Result, juce::Array<juce::File>)> done);

    // ---- local files ----
    static juce::File folderForTone (const juce::File& libraryRoot, const Tone&);
    // Previews (models tried but not saved) and the picture cache live outside the library:
    // %APPDATA%/VibeFX/Cache/{Preview,Images}
    static juce::File getCacheRoot();
    static juce::File getPreviewCacheRoot() { return getCacheRoot().getChildFile ("Preview"); }
    static juce::File imageCacheFile (const juce::String& url);
    static juce::File fileForModel (const juce::File& libraryRoot, const Tone&, const Model&);

    // ---- images (thumbnails / avatars), cached in memory ----
    juce::Image getCachedImage (const juce::String& url);
    void requestImage (const juce::String& url, std::function<void()> loaded);

private:
    Result request (const juce::String& method, const juce::URL& url, const juce::String& formBody, bool auth);
    Result fetchToFile (const juce::String& url, const juce::File& dest);
    bool ensureToken();
    bool refreshTokens();
    void storeTokens (const juce::var& tokenJson);
    void fetchUsername();
    juce::String accessToken() const;
    juce::PropertiesFile& settings() const;

    template <typename Fn>
    void post (Fn&& fn); // run on the message thread if the client is still alive

    juce::ApplicationProperties& appProps;
    mutable juce::CriticalSection tokenLock, imageLock;
    std::map<juce::String, juce::Image> images;
    std::set<juce::String> imagesPending;
    std::atomic<bool> loginCancelled { false };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    // last member: destroyed first, so running jobs never outlive the rest of the client
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("TONE3000").withNumberOfThreads (3) };
};

} // namespace vfx::t3k
