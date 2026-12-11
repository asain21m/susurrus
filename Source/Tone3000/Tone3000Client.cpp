#include "Tone3000Client.h"

namespace vfx::t3k
{

namespace
{
const juce::String apiBase = "https://www.tone3000.com/api/v1/";
constexpr int timeoutMs = 20000;

juce::String str (const juce::var& v)
{
    return v.isVoid() || v.isUndefined() ? juce::String() : v.toString();
}

juce::StringArray names (const juce::var& arr)
{
    juce::StringArray out;
    if (auto* a = arr.getArray())
        for (auto& item : *a)
            out.add (item.isObject() ? str (item["name"]) : str (item));
    return out;
}

juce::String formEncode (std::initializer_list<std::pair<const char*, juce::String>> fields)
{
    juce::StringArray parts;
    for (auto& [k, v] : fields)
        parts.add (juce::String (k) + "=" + juce::URL::addEscapeChars (v, true));
    return parts.joinIntoString ("&");
}

juce::String safeName (const juce::String& s, const juce::String& fallback)
{
    auto n = juce::File::createLegalFileName (s.trim()).trimCharactersAtEnd (". ");
    if (n.length() > 80)
        n = n.substring (0, 80).trimEnd();
    return n.isEmpty() ? fallback : n;
}

juce::String errorFrom (const juce::var& json, int status, const juce::String& body)
{
    for (auto key : { "error_description", "message", "error" })
        if (auto s = str (json[key]); s.isNotEmpty())
            return s;
    if (status == 429) return "TONE3000 rate limit reached - wait a minute and try again.";
    if (status == 401) return "Session expired - please sign in again.";
    if (status == 403) return "TONE3000 refused access to this item (403).";
    if (status == 404) return "Not found on TONE3000 (404).";
    return "TONE3000 error " + juce::String (status) + (body.isNotEmpty() ? ": " + body.substring (0, 200) : juce::String());
}
} // namespace

// ===========================================================================
Tone Tone::fromVar (const juce::var& v)
{
    Tone t;
    t.raw = v;
    t.id = (juce::int64) v["id"];
    t.title = str (v["title"]);
    t.description = str (v["description"]);
    t.gear = str (v["gear"]);
    t.format = str (v["format"]);
    if (t.format.isEmpty())
        t.format = str (v["platform"]);
    t.license = str (v["license"]);
    t.url = str (v["url"]);
    t.modelsCount = (int) v["models_count"];
    t.downloads = (int) v["downloads_count"];
    t.favorites = (int) v["favorites_count"];
    t.isFavorite = (bool) v["is_favorite"];
    t.makes = names (v["makes"]);
    t.tags = names (v["tags"]);
    t.sizes = names (v["sizes"]);
    if (auto* imgs = v["images"].getArray(); imgs != nullptr && ! imgs->isEmpty())
        t.imageUrl = str (imgs->getFirst());

    const auto& u = v["user"];
    t.creator = str (u["username"]);
    t.creatorName = str (u["display_name"]);
    if (t.creatorName.isEmpty())
        t.creatorName = t.creator;
    t.avatarUrl = str (u["avatar_url"]);
    if (t.url.isEmpty() && t.id != 0)
        t.url = "https://www.tone3000.com/tones/" + juce::String (t.id);
    t.slot = classifySlot (t.gear, t.format, t.title + " " + t.tags.joinIntoString (" ") + " " + t.makes.joinIntoString (" "));
    return t;
}

juce::String Tone::classifySlot (const juce::String& gear, const juce::String& format, const juce::String& text)
{
    juce::StringArray words;
    words.addTokens (text.toLowerCase().replaceCharacters ("-_/.,()[]+&", "           "), " ", {});
    words.removeEmptyStrings();
    auto has = [&words] (std::initializer_list<const char*> list)
    {
        for (auto* w : list)
            if (words.contains (w))
                return true;
        return false;
    };
    const bool reverb = has ({ "reverb", "verb", "hall", "plate", "spring", "cathedral", "chamber", "shimmer" });
    const bool delay = has ({ "delay", "echo", "echoplex", "slapback" });
    const bool mod = has ({ "chorus", "flanger", "flange", "phaser", "phase", "tremolo", "trem", "vibrato",
                            "rotary", "leslie", "univibe", "vibe", "ensemble" });
    const bool dyn = has ({ "compressor", "compression", "comp", "limiter", "opto", "1176", "la2a", "dyna" });
    const bool eq = has ({ "eq", "equalizer", "equaliser", "graphic", "parametric" });
    const bool dist = has ({ "distortion", "dist", "fuzz", "muff", "rat", "ds-1", "ds1", "hm-2", "hm2", "metal", "high-gain", "highgain", "grunge", "superfuzz", "tone bender", "fuzz face" });

    if (format == "ir")
    {
        if (gear == "space" || reverb) return "Reverb";
        if (delay) return "Delay";
        return "Cab";
    }
    if (gear == "amp" || gear == "amp-cab" || gear == "full-rig")
        return "Amp";
    if (mod) return "Modulation";
    if (delay) return "Delay";
    if (reverb) return "Reverb";
    if (dyn) return "Dynamics";
    if (eq) return "EQ";
    if (gear == "outboard") return "Dynamics";
    if (dist) return "Distortion";
    return "Drive";
}

juce::String Tone::gearLabel() const
{
    if (isIr()) return "IR";
    if (gear == "amp") return "Amp";
    if (gear == "amp-cab" || gear == "full-rig") return "Amp + Cab";
    if (gear == "pedal") return "Pedal";
    if (gear == "outboard") return "Outboard";
    if (gear == "cab") return "Cab";
    return gear.isEmpty() ? juce::String ("-") : gear.substring (0, 1).toUpperCase() + gear.substring (1);
}

Model Model::fromVar (const juce::var& v)
{
    Model m;
    m.raw = v;
    m.id = (juce::int64) v["id"];
    m.toneId = (juce::int64) v["tone_id"];
    m.name = str (v["name"]);
    m.size = str (v["size"]);
    m.url = str (v["model_url"]);
    m.architecture = str (v["architecture_version"]);
    return m;
}

// ===========================================================================
Client::Client (juce::ApplicationProperties& props) : appProps (props) {}

Client::~Client()
{
    alive->store (false);
    loginCancelled = true;
    pool.removeAllJobs (true, 25000);
}

juce::PropertiesFile& Client::settings() const { return *appProps.getUserSettings(); }

template <typename Fn>
void Client::post (Fn&& fn)
{
    juce::MessageManager::callAsync ([a = alive, f = std::forward<Fn> (fn)]() mutable
    {
        if (a->load())
            f();
    });
}

juce::String Client::getClientId() const { return settings().getValue ("t3k_client_id").trim(); }

void Client::setClientId (const juce::String& id)
{
    settings().setValue ("t3k_client_id", id.trim());
    appProps.saveIfNeeded();
}

bool Client::isSignedIn() const
{
    const juce::ScopedLock sl (tokenLock);
    return settings().getValue ("t3k_refresh").isNotEmpty() || settings().getValue ("t3k_access").isNotEmpty();
}

juce::String Client::getUsername() const { return settings().getValue ("t3k_username"); }

juce::String Client::accessToken() const
{
    const juce::ScopedLock sl (tokenLock);
    return settings().getValue ("t3k_access");
}

void Client::signOut()
{
    const juce::ScopedLock sl (tokenLock);
    for (auto k : { "t3k_access", "t3k_refresh", "t3k_expiry", "t3k_username" })
        settings().removeValue (k);
    appProps.saveIfNeeded();
}

void Client::storeTokens (const juce::var& j)
{
    const juce::ScopedLock sl (tokenLock);
    settings().setValue ("t3k_access", str (j["access_token"]));
    if (auto r = str (j["refresh_token"]); r.isNotEmpty())
        settings().setValue ("t3k_refresh", r);
    const auto expiresIn = j.hasProperty ("expires_in") ? (juce::int64) j["expires_in"] : (juce::int64) 3600;
    settings().setValue ("t3k_expiry", juce::Time::currentTimeMillis() + expiresIn * 1000);
    appProps.saveIfNeeded();
}

bool Client::refreshTokens()
{
    juce::String refresh;
    {
        const juce::ScopedLock sl (tokenLock);
        settings().reload(); // another plugin instance may have refreshed already
        if (settings().getValue ("t3k_expiry").getLargeIntValue() > juce::Time::currentTimeMillis() + 60000
            && settings().getValue ("t3k_access").isNotEmpty())
            return true;
        refresh = settings().getValue ("t3k_refresh");
    }
    if (refresh.isEmpty())
        return false;

    auto r = request ("POST", juce::URL (apiBase + "oauth/token"),
                      formEncode ({ { "grant_type", "refresh_token" }, { "refresh_token", refresh }, { "client_id", getClientId() } }),
                      false);
    if (r.ok && str (r.json["access_token"]).isNotEmpty())
    {
        storeTokens (r.json);
        return true;
    }
    if (r.status == 400 || r.status == 401) // invalid_grant: refresh token expired -> sign in again
        signOut();
    return false;
}

bool Client::ensureToken()
{
    {
        const juce::ScopedLock sl (tokenLock);
        if (settings().getValue ("t3k_access").isNotEmpty()
            && settings().getValue ("t3k_expiry").getLargeIntValue() > juce::Time::currentTimeMillis() + 60000)
            return true;
    }
    return refreshTokens();
}

Result Client::request (const juce::String& method, const juce::URL& url, const juce::String& formBody, bool auth)
{
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        juce::String headers = "Accept: application/json\r\nUser-Agent: Susurrus/0.1\r\n";
        if (auth)
        {
            if (! ensureToken())
                return { false, 401, "Not signed in to TONE3000." };
            headers << "Authorization: Bearer " << accessToken() << "\r\n";
        }

        auto u = url;
        const bool isPost = method == "POST";
        if (formBody.isNotEmpty())
        {
            u = u.withPOSTData (formBody);
            headers << "Content-Type: application/x-www-form-urlencoded\r\n";
        }

        juce::WebInputStream stream (u, isPost);
        stream.withExtraHeaders (headers).withConnectionTimeout (timeoutMs).withNumRedirectsToFollow (5);
        if (method != "GET" && method != "POST")
            stream.withCustomRequestCommand (method);

        if (! stream.connect (nullptr))
            return { false, 0, "Could not reach tone3000.com - check the internet connection." };

        Result r;
        r.status = stream.getStatusCode();
        const auto body = stream.readEntireStreamAsString();
        r.json = juce::JSON::parse (body);

        if (r.status == 401 && auth && attempt == 0)
        {
            {
                const juce::ScopedLock sl (tokenLock);
                settings().setValue ("t3k_expiry", 0); // force a refresh
            }
            if (refreshTokens())
                continue;
        }

        r.ok = r.status >= 200 && r.status < 300;
        if (! r.ok)
            r.error = errorFrom (r.json, r.status, body);
        return r;
    }
    return { false, 401, "Session expired - please sign in again." };
}

// ===========================================================================
void Client::startDeviceLogin (std::function<void (Result, DeviceCode)> onCode, std::function<void (Result)> onDone)
{
    loginCancelled = false;
    pool.addJob ([this, onCode, onDone]
    {
        const auto clientId = getClientId();
        auto r = request ("POST", juce::URL (apiBase + "oauth/device_authorization"),
                          formEncode ({ { "client_id", clientId } }), false);
        DeviceCode code;
        if (r.ok)
        {
            code.userCode = str (r.json["user_code"]);
            code.verifyUri = str (r.json["verification_uri"]);
            code.verifyUriComplete = str (r.json["verification_uri_complete"]);
            if (code.verifyUri.isEmpty())
                code.verifyUri = "https://www.tone3000.com/activate";
            if (code.userCode.isEmpty())
                r = { false, r.status, "TONE3000 did not return a sign-in code." };
        }
        post ([onCode, r, code] { onCode (r, code); });
        if (! r.ok)
            return;

        const auto deviceCode = str (r.json["device_code"]);
        int interval = juce::jmax (2, (int) r.json.getProperty ("interval", 5));
        const auto deadline = juce::Time::currentTimeMillis() + (juce::int64) r.json.getProperty ("expires_in", 600) * 1000;

        while (! loginCancelled && alive->load() && juce::Time::currentTimeMillis() < deadline)
        {
            for (int i = 0; i < interval * 10 && ! loginCancelled; ++i)
                juce::Thread::sleep (100);
            if (loginCancelled)
                break;

            auto t = request ("POST", juce::URL (apiBase + "oauth/token"),
                              formEncode ({ { "grant_type", "urn:ietf:params:oauth:grant-type:device_code" },
                                            { "device_code", deviceCode },
                                            { "client_id", clientId } }),
                              false);
            if (t.ok && str (t.json["access_token"]).isNotEmpty())
            {
                storeTokens (t.json);
                fetchUsername();
                post ([onDone] { onDone ({ true, 200, {} }); });
                return;
            }
            const auto err = str (t.json["error"]);
            if (err == "authorization_pending")
                continue;
            if (err == "slow_down")
            {
                interval += 5;
                continue;
            }
            if (t.status == 0)
                continue; // transient network hiccup, keep polling
            post ([onDone, t, err] { onDone ({ false, t.status, err == "access_denied" ? "Sign-in was declined." : t.error }); });
            return;
        }
        const bool cancelled = loginCancelled.load();
        post ([onDone, cancelled] { onDone ({ false, 0, cancelled ? "Sign-in cancelled." : "The code expired - try again." }); });
    });
}

void Client::fetchUsername()
{
    auto r = request ("GET", juce::URL (apiBase + "user"), {}, true);
    if (r.ok)
    {
        auto name = str (r.json["username"]);
        if (name.isEmpty())
            name = str (r.json["data"]["username"]);
        settings().setValue ("t3k_username", name);
        appProps.saveIfNeeded();
    }
}

// ===========================================================================
bool Tone::fitsSlot (const juce::String& slot, bool serverFiltered) const
{
    if (slot.isEmpty())
        return true;
    const bool ir = isIr();
    const bool ampGear = gear == "amp" || gear == "amp-cab" || gear == "full-rig";
    const bool pedalGear = gear == "pedal" || gear == "outboard" || gear == "experimental" || gear.isEmpty();
    // Only format / gear decide here: names are never used to hide a tone the server returned
    // ("Good Vibes OD", "Spring Drive" or "Comp + Fuzz" are still drives).
    if (slot == "Amp")    return ! ir && ampGear;
    if (slot == "Cab")    return ir && gear != "space";
    if (slot == "Drive")  return ! ir && pedalGear && (serverFiltered || this->slot != "Distortion");
    if (slot == "Distortion") return ! ir && pedalGear && (serverFiltered || this->slot == "Distortion");
    if (slot == "Reverb") return ir || (! ampGear && (serverFiltered || this->slot == "Reverb"));
    if (slot == "Delay")  return ! ampGear && (serverFiltered || this->slot == "Delay");
    // Modulation / EQ / Dynamics: NAM captures of pedals or outboard gear. The server narrows them
    // with tags; lists without a tag filter (trending, favorites...) fall back to the name guess.
    return ! ir && ! ampGear && (serverFiltered || this->slot == slot);
}

void Client::fetchTones (Source source, const juce::String& query, const juce::String& slot, int page,
                         const juce::String& sort, std::function<void (Result, Page)> done)
{
    pool.addJob ([=, this]
    {
        // Server-side filters per slot (search endpoint). Tags only narrow the empty-query browse:
        // with a query the user's words decide, so a pedal without tags is still found.
        juce::String gears, format, tags;
        if (slot == "Amp")             { gears = "amp_amp-cab"; format = "nam"; }
        else if (slot == "Cab")        { format = "ir"; }
        else if (slot == "Drive")      { gears = "pedal_outboard_experimental"; format = "nam"; }
        else if (slot == "Distortion") { gears = "pedal_experimental"; format = "nam"; tags = "distortion_fuzz_metal_high-gain_rat_muff_big-muff_ds-1"; }
        else if (slot == "Modulation") { gears = "pedal_outboard_experimental"; format = "nam"; tags = "chorus_flanger_phaser_tremolo_vibrato_rotary_univibe_uni-vibe_leslie_modulation"; }
        else if (slot == "Delay")      { tags = "delay_echo_tape-echo"; }
        else if (slot == "Reverb")     { gears = "space"; format = "ir"; }
        else if (slot == "EQ")         { gears = "outboard_pedal"; format = "nam"; tags = "eq_equalizer"; }
        else if (slot == "Dynamics")   { gears = "outboard_pedal"; format = "nam"; tags = "compressor_compression_limiter_comp"; }
        const auto gearList = juce::StringArray::fromTokens (gears, "_", {});
        const auto singleGear = gearList.size() == 1 ? gearList[0] : juce::String(); // list endpoints take one gear
        const bool tagFilter = tags.isNotEmpty() && query.isEmpty();

        juce::URL url;
        bool serverFiltered = false;
        switch (source)
        {
            case Source::search:
            {
                serverFiltered = true;
                url = juce::URL (apiBase + "tones/search")
                          .withParameter ("page", juce::String (page))
                          .withParameter ("page_size", "25");
                if (format.isNotEmpty()) url = url.withParameter ("format", format);
                if (gears.isNotEmpty())  url = url.withParameter ("gears", gears);
                if (tagFilter)           url = url.withParameter ("tags", tags);
                if (query.isNotEmpty())  url = url.withParameter ("query", query);
                auto s = sort;
                if (s.isEmpty()) s = query.isNotEmpty() ? "best-match" : "trending";
                if (s == "best-match" && query.isEmpty()) s = "trending";
                url = url.withParameter ("sort", s);
                break;
            }
            case Source::trending:
                url = juce::URL (apiBase + "tones/trending");
                if (singleGear.isNotEmpty()) url = url.withParameter ("gear", singleGear);
                break;
            case Source::latest:
                url = juce::URL (apiBase + "tones/latest");
                break;
            case Source::favorited:
            case Source::downloaded:
            case Source::created:
            {
                const char* path = source == Source::favorited ? "tones/favorited"
                                 : source == Source::downloaded ? "tones/downloaded" : "tones/created";
                url = juce::URL (apiBase + path)
                          .withParameter ("page", juce::String (page))
                          .withParameter ("page_size", "100");
                if (singleGear.isNotEmpty()) url = url.withParameter ("gear", singleGear);
                if (query.isNotEmpty()) url = url.withParameter ("query", query);
                break;
            }
        }

        auto r = request ("GET", url, {}, true);
        Page p;
        if (r.ok)
        {
            const auto data = r.json.isArray() ? r.json : r.json["data"];
            if (auto* arr = data.getArray())
                for (auto& item : *arr)
                {
                    ++p.received;
                    auto t = Tone::fromVar (item);
                    if (! t.isSupported())
                    {
                        ++p.unsupported; // aida-x / proteus / aa-snapshot cannot be loaded by VibeFX
                        continue;
                    }
                    if (! t.fitsSlot (slot, serverFiltered))
                        continue;
                    if (slot.isNotEmpty())
                        t.slot = slot; // load it into the slot it was found for
                    p.tones.add (t);
                }
            p.page = r.json.hasProperty ("page") ? (int) r.json["page"] : page;
            p.totalPages = r.json.hasProperty ("total_pages") ? (int) r.json["total_pages"] : 1;
            p.total = r.json.hasProperty ("total") ? (int) r.json["total"] : p.tones.size();
            p.fixedList = source == Source::trending || source == Source::latest;
        }
        post ([done, r, p] { done (r, p); });
    });
}

void Client::fetchModels (juce::int64 toneId, std::function<void (Result, juce::Array<Model>)> done)
{
    pool.addJob ([=, this]
    {
        auto r = request ("GET", juce::URL (apiBase + "models")
                                     .withParameter ("tone_id", juce::String (toneId))
                                     .withParameter ("page_size", "300"),
                          {}, true);
        juce::Array<Model> models;
        if (r.ok)
            if (auto* arr = r.json["data"].getArray())
                for (auto& item : *arr)
                    models.add (Model::fromVar (item));
        post ([done, r, models] { done (r, models); });
    });
}

void Client::setFavorite (juce::int64 toneId, bool fav, std::function<void (Result)> done)
{
    pool.addJob ([=, this]
    {
        auto r = request (fav ? "PUT" : "DELETE",
                          juce::URL (apiBase + "tones/" + juce::String (toneId) + "/favorite"), {}, true);
        post ([done, r] { done (r); });
    });
}

// ===========================================================================
juce::File Client::folderForTone (const juce::File& root, const Tone& t)
{
    return root.getChildFile ("TONE3000")
               .getChildFile (safeName (t.creator, "unknown"))
               .getChildFile (safeName (t.title, "tone") + " [" + juce::String (t.id) + "]");
}

juce::File Client::getCacheRoot()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("VibeFX").getChildFile ("Cache");
}

juce::File Client::imageCacheFile (const juce::String& url)
{
    return getCacheRoot().getChildFile ("Images").getChildFile (juce::String::toHexString (url.hashCode64()) + ".img");
}

juce::File Client::fileForModel (const juce::File& root, const Tone& t, const Model& m)
{
    const auto ext = t.isIr() ? juce::String (".wav") : juce::String (".nam");
    auto base = m.name;
    if (base.endsWithIgnoreCase (ext))
        base = base.dropLastCharacters (ext.length());
    return folderForTone (root, t).getChildFile (safeName (base, "model " + juce::String (m.id)) + ext);
}

Result Client::fetchToFile (const juce::String& modelUrl, const juce::File& dest)
{
    // First hop with the bearer token and no automatic redirects: storage back-ends (signed URLs)
    // reject requests that still carry an Authorization header.
    juce::String nextUrl = modelUrl.startsWith ("http") ? modelUrl : "https://www.tone3000.com" + modelUrl;
    bool withAuth = true;

    for (int hop = 0; hop < 6; ++hop)
    {
        juce::String headers = "User-Agent: Susurrus/0.1\r\n";
        if (withAuth)
        {
            if (! ensureToken())
                return { false, 401, "Not signed in to TONE3000." };
            headers << "Authorization: Bearer " << accessToken() << "\r\n";
        }

        juce::WebInputStream stream (juce::URL (nextUrl), false);
        stream.withExtraHeaders (headers).withConnectionTimeout (timeoutMs).withNumRedirectsToFollow (0);
        if (! stream.connect (nullptr))
            return { false, 0, "Could not reach the download server." };

        const int status = stream.getStatusCode();
        auto respHeaders = stream.getResponseHeaders();

        if (status >= 300 && status < 400)
        {
            auto loc = respHeaders.getValue ("Location", {});
            if (loc.isEmpty())
                loc = respHeaders.getValue ("location", {});
            if (loc.isEmpty())
                return { false, status, "Download redirect without a target." };
            if (loc.startsWith ("/"))
                loc = juce::URL (nextUrl).getOrigin() + loc;
            withAuth = loc.contains ("tone3000.com/api");
            nextUrl = loc;
            continue;
        }

        if (status < 200 || status >= 300)
        {
            const auto body = stream.readEntireStreamAsString();
            return { false, status, errorFrom (juce::JSON::parse (body), status, body) };
        }

        const auto contentType = respHeaders.getValue ("Content-Type", {}) + respHeaders.getValue ("content-type", {});
        juce::MemoryBlock data;
        stream.readIntoMemoryBlock (data);

        if (contentType.containsIgnoreCase ("json") && data.getSize() < 65536)
        {
            // Some endpoints answer with { "url": "<signed url>" } instead of the file itself.
            const auto j = juce::JSON::parse (data.toString());
            const auto u = str (j["url"]).isNotEmpty() ? str (j["url"]) : str (j["model_url"]);
            if (u.isNotEmpty() && u != nextUrl)
            {
                nextUrl = u;
                withAuth = u.contains ("tone3000.com/api");
                continue;
            }
            if (! dest.hasFileExtension ("nam")) // a .nam file is JSON itself; anything else is an error page
                return { false, status, "Unexpected response from TONE3000." };
        }

        if (data.isEmpty())
            return { false, status, "Downloaded file is empty." };

        dest.getParentDirectory().createDirectory();
        juce::TemporaryFile tmp (dest);
        if (! tmp.getFile().replaceWithData (data.getData(), data.getSize()) || ! tmp.overwriteTargetFileWithTemporary())
            return { false, 0, "Could not write " + dest.getFullPathName() };
        return { true, status, {} };
    }
    return { false, 0, "Too many redirects while downloading." };
}

void Client::downloadModels (const Tone& tone, const juce::Array<Model>& models, const juce::File& root,
                             std::function<void (int, int)> progress,
                             std::function<void (Result, juce::Array<juce::File>)> done)
{
    pool.addJob ([=, this]
    {
        juce::Array<juce::File> files;
        Result last { true, 200, {} };
        juce::StringArray failures;
        const int total = models.size();

        for (int i = 0; i < total && alive->load(); ++i)
        {
            const auto& m = models.getReference (i);
            const auto dest = fileForModel (root, tone, m);
            if (! dest.existsAsFile())
            {
                auto r = m.url.isNotEmpty() ? fetchToFile (m.url, dest)
                                            : Result { false, 0, "No download link for this model." };
                if (! r.ok)
                {
                    failures.add (m.name + ": " + r.error);
                    last = r;
                }
            }
            if (dest.existsAsFile())
                files.add (dest);
            post ([progress, i, total] { if (progress) progress (i + 1, total); });
        }

        // Keep creator / license info next to the files (TONE3000 terms: never strip attribution).
        if (! files.isEmpty())
        {
            const auto folder = folderForTone (root, tone);
            auto* info = new juce::DynamicObject();
            info->setProperty ("source", "TONE3000 - https://www.tone3000.com");
            info->setProperty ("tone", tone.raw);
            juce::Array<juce::var> ms;
            for (auto& m : models)
                if (fileForModel (root, tone, m).existsAsFile())
                {
                    auto mv = m.raw.isObject() ? m.raw : juce::var (new juce::DynamicObject());
                    if (auto* o = mv.getDynamicObject())
                        o->setProperty ("file", fileForModel (root, tone, m).getFileName());
                    ms.add (mv);
                }
            info->setProperty ("models", ms);
            info->setProperty ("downloaded_at", juce::Time::getCurrentTime().toISO8601 (true));

            // VibeFX metadata: which slot it belongs to, tags, preview - used by My library
            auto* meta = new juce::DynamicObject();
            meta->setProperty ("category", tone.slot);
            meta->setProperty ("title", tone.title);
            meta->setProperty ("creator", tone.creatorName);
            meta->setProperty ("license", tone.license);
            meta->setProperty ("url", tone.url);
            meta->setProperty ("description", tone.description);
            juce::Array<juce::var> tagVars;
            for (auto& tg : tone.tags) tagVars.add (tg);
            meta->setProperty ("tags", tagVars);

            const auto preview = folder.getChildFile ("preview.jpg");
            if (! preview.existsAsFile() && tone.imageUrl.isNotEmpty())
            {
                juce::MemoryBlock img;
                const auto cachedImg = imageCacheFile (tone.imageUrl);
                if ((cachedImg.existsAsFile() && cachedImg.loadFileAsData (img) && img.getSize() > 0)
                    || (juce::URL (tone.imageUrl).readEntireBinaryStream (img) && img.getSize() > 0))
                    preview.replaceWithData (img.getData(), img.getSize());
            }
            if (preview.existsAsFile())
                meta->setProperty ("preview", preview.getFileName());
            info->setProperty ("vibefx", juce::var (meta));

            folder.getChildFile ("tone.json").replaceWithText (juce::JSON::toString (juce::var (info)));
        }

        Result r;
        r.ok = failures.isEmpty() || ! files.isEmpty();
        r.status = last.status;
        r.error = failures.joinIntoString ("\n");
        post ([done, r, files] { done (r, files); });
    });
}

// ===========================================================================
juce::Image Client::getCachedImage (const juce::String& url)
{
    const juce::ScopedLock sl (imageLock);
    auto it = images.find (url);
    return it != images.end() ? it->second : juce::Image();
}

void Client::requestImage (const juce::String& url, std::function<void()> loaded)
{
    if (url.isEmpty())
        return;
    {
        const juce::ScopedLock sl (imageLock);
        if (images.count (url) > 0 || imagesPending.count (url) > 0)
            return;
        imagesPending.insert (url);
    }
    pool.addJob ([=, this]
    {
        juce::Image img;
        juce::MemoryBlock data;
        const auto cached = imageCacheFile (url); // pictures survive restarts and work offline
        bool ok = cached.existsAsFile() && cached.loadFileAsData (data) && data.getSize() > 0;
        if (! ok && juce::URL (url).readEntireBinaryStream (data) && data.getSize() > 0)
        {
            ok = true;
            cached.getParentDirectory().createDirectory();
            cached.replaceWithData (data.getData(), data.getSize());
        }
        if (ok)
        {
            img = juce::ImageFileFormat::loadFrom (data.getData(), data.getSize());
            if (img.isValid() && (img.getWidth() > 128 || img.getHeight() > 128))
            {
                const float s = 128.0f / (float) juce::jmax (img.getWidth(), img.getHeight());
                img = img.rescaled (juce::roundToInt (img.getWidth() * s), juce::roundToInt (img.getHeight() * s));
            }
        }
        {
            const juce::ScopedLock sl (imageLock);
            images[url] = img; // invalid image = failed, don't retry
            imagesPending.erase (url);
            if (images.size() > 400)
                images.clear();
        }
        post ([loaded] { if (loaded) loaded(); });
    });
}

} // namespace vfx::t3k
