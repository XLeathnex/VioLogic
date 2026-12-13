// The instrument profiles in the settings file (see ProfileStore.h).
#include "ProfileStore.h"

#include "PresetStore.h"
#include "SettingsFields.h"
#include "SettingsStore.h"
#include "UpdatePolicy.h"

#include <climits>
#include <cmath>

namespace
{
    constexpr int kFormat = 1;
    constexpr int kMaxTextBytes = 1024 * 1024;   // more is treated as unreadable (about 1 500 profiles)

    constexpr const char* kKeyFormat   = "format";
    constexpr const char* kKeyActive   = "active";
    constexpr const char* kKeyNextId   = "nextId";
    constexpr const char* kKeyProfiles = "profiles";
    constexpr const char* kKeyId       = "id";
    constexpr const char* kKeyName     = "name";
    constexpr const char* kKeyValues   = "values";

    /** A whole number from JSON that fits an id, else 0. */
    int wholeNumber (const juce::var& v)
    {
        if (! (v.isInt() || v.isInt64()))
            return 0;
        const auto n = static_cast<juce::int64> (v);
        return n > 0 && n < INT_MAX ? static_cast<int> (n) : 0;
    }

    /** A deep copy of a JSON object, or a new empty one. */
    juce::DynamicObject::Ptr copyOf (const juce::var& v)
    {
        if (const auto* object = v.getDynamicObject())
            return object->clone().release();
        return new juce::DynamicObject();
    }

    juce::String utf8 (const std::string& s)   { return juce::String::fromUTF8 (s.c_str(), static_cast<int> (s.size())); }

    bool isLineBreakOrControl (juce::juce_wchar c) noexcept
    {
        return c < 0x20 || c == 0x7f || c == 0x85 || c == 0x2028 || c == 0x2029;
    }
}

//==============================================================================
ProfileStore::Opened ProfileStore::open (const juce::String& json, vm::Settings& engine, float& deadZone,
                                         const juce::String& lastVersion, const juce::String& runningVersion)
{
    Opened result;
    const auto plain = vm::ProfileValues::of (engine, deadZone).clamped();   // what the plain keys say

    list = {};
    stored = juce::var();
    storedProfiles.clear();
    unreadableText.clear();
    dirty = true;

    bool readable = false;

    if (json.trim().isNotEmpty())
    {
        juce::var parsed;
        if (json.getNumBytesAsUTF8() < static_cast<size_t> (kMaxTextBytes)
            && juce::JSON::parse (json, parsed).wasOk()
            && parsed.isObject()
            && parsed.getProperty (kKeyProfiles, juce::var()).isArray())
        {
            readable = true;
            stored = parsed;

            std::vector<vm::InstrumentProfile> entries;
            std::vector<juce::var> objects;

            for (const auto& entry : *parsed.getProperty (kKeyProfiles, juce::var()).getArray())
            {
                // The values are what matters: an entry keeps them even with a broken id or name.
                const auto values = entry.getProperty (kKeyValues, juce::var());
                if (! entry.isObject() || ! values.isObject())
                    continue;

                vm::InstrumentProfile p;
                p.id = wholeNumber (entry.getProperty (kKeyId, juce::var()));
                const auto name = entry.getProperty (kKeyName, juce::var());
                p.name = name.isString() ? cleanName (name.toString()).toStdString() : std::string();
                p.values = fields::profileFromVar (values);
                entries.push_back (p);
                objects.push_back (entry);
            }

            list.restore (entries, wholeNumber (parsed.getProperty (kKeyActive, juce::var())),
                          wholeNumber (parsed.getProperty (kKeyNextId, juce::var())));

            // restore() keeps the order (and drops nothing short of a billion ids), so entry i is profile i.
            const auto& restored = list.all();
            for (size_t i = 0; i < restored.size() && i < objects.size(); ++i)
                storedProfiles[restored[i].id] = objects[i];
        }
        else
        {
            unreadableText = json;
        }
    }

    if (! readable || list.empty())
    {
        // First start of 2.1 (or nothing usable): the profile gets exactly the values the app ran with.
        list.add (firstProfileName().toStdString(), plain);
        result.created = true;
    }
    else if (const auto* active = list.activeProfile())
    {
        // The plain keys and the profile are written in one save, so a difference means that
        // another version changed them. The profile wins; after a hand edit (same version) silently.
        auto seen = plain;
        // 2.3: a version before 2.3 knows no Leersaiten-Daempfung: its plain key is an old one of 2.3,
        // never a change made there
        if (lastVersion.isNotEmpty() && updpolicy::compareVersions (lastVersion.toStdString(), "2.3.0") < 0)
            seen.bleedSuppression = active->values.bleedSuppression;
        // 2.4: nor does one before 2.4 know the Leersaiten-Daempfung's options
        if (lastVersion.isNotEmpty() && updpolicy::compareVersions (lastVersion.toStdString(), "2.4.0") < 0)
        {
            seen.bleedStrength = active->values.bleedStrength;
            seen.bleedWindowMs = active->values.bleedWindowMs;
            seen.bleedRetrigger = active->values.bleedRetrigger;
        }
        const auto changed = vm::outsideChanges (seen, active->values);
        if (! changed.empty() && lastVersion.isNotEmpty() && lastVersion != runningVersion)
        {
            result.outside = seen;
            result.outsideVersion = lastVersion;
            for (const int index : changed)
                result.outsideLabels.add (juce::String::fromUTF8 (vm::kProfileFields[index].label));
        }
    }

    if (const auto* active = list.activeProfile())
    {
        active->values.applyTo (engine);
        deadZone = active->values.deadZone;
    }

    return result;
}

juce::String ProfileStore::toJson() const
{
    // The cache also notices a change that was not marked.
    const auto& now = list.all();
    bool same = ! dirty && cachedActive == list.activeId() && cachedNextId == list.nextId() && cachedList.size() == now.size();
    for (size_t i = 0; same && i < now.size(); ++i)
        same = cachedList[i].id == now[i].id && cachedList[i].name == now[i].name
            && vm::sameProfileValues (cachedList[i].values, now[i].values);

    if (same)
        return cached;

    // Start from what was read, so the keys of later versions stay; overwrite the known ones.
    auto top = copyOf (stored);
    top->setProperty (kKeyFormat, kFormat);
    top->setProperty (kKeyActive, list.activeId());
    top->setProperty (kKeyNextId, list.nextId());

    juce::Array<juce::var> profiles;
    for (const auto& p : now)
    {
        const auto it = storedProfiles.find (p.id);
        const auto old = it != storedProfiles.end() ? it->second : juce::var();

        auto object = copyOf (old);
        object->setProperty (kKeyId, p.id);
        object->setProperty (kKeyName, utf8 (p.name));

        auto values = copyOf (old.getProperty (kKeyValues, juce::var()));
        const auto known = fields::profileToVar (p.values);
        if (const auto* knownObject = known.getDynamicObject())
            for (const auto& property : knownObject->getProperties())
                values->setProperty (property.name, property.value);
        object->setProperty (kKeyValues, juce::var (values.get()));

        profiles.add (juce::var (object.get()));
    }
    top->setProperty (kKeyProfiles, profiles);

    cached = juce::JSON::toString (juce::var (top.get()), true);
    cachedList = now;
    cachedActive = list.activeId();
    cachedNextId = list.nextId();
    dirty = false;
    return cached;
}

void ProfileStore::markChanged() noexcept
{
    dirty = true;
}

juce::String ProfileStore::cleanName (const juce::String& name)
{
    // Line breaks, tabs and other control characters become one space between words.
    juce::String out;
    bool gap = false;
    for (auto p = name.getCharPointer(); ! p.isEmpty();)
    {
        const auto c = p.getAndAdvance();
        if (isLineBreakOrControl (c))
        {
            gap = true;
            continue;
        }
        if (gap && out.isNotEmpty() && ! out.endsWithChar (' ') && c != ' ')
            out << ' ';
        gap = false;
        out << juce::String::charToString (c);
    }

    out = out.trim();
    if (out.length() > kMaxNameLength)
        out = out.substring (0, kMaxNameLength).trimEnd();
    return out;
}

juce::String ProfileStore::firstProfileName()
{
    return juce::String::fromUTF8 ("Meine Geige");
}

//==============================================================================
juce::StringArray ProfileStore::selfTest()
{
    juce::StringArray failures;
    const auto expect = [&failures] (bool ok, const char* what)
    {
        if (! ok)
            failures.add (juce::String ("profiles: ") + juce::String::fromUTF8 (what));
    };

    const auto near = [] (float a, float b) { return std::abs (a - b) < 1.0e-4f; };

    // A first start of 2.1: one profile, "Meine Geige", with exactly the plain keys.
    {
        vm::Settings engine;
        engine.inputGainDb = 6.0f;
        engine.lowestNote = 48;
        float zone = 0.08f;
        ProfileStore store;
        const auto opened = store.open ({}, engine, zone, "2.0.0", "2.1.0");
        const auto* active = store.list.activeProfile();
        expect (opened.created && ! opened.outside && store.list.all().size() == 1 && active != nullptr
                    && utf8 (active->name) == firstProfileName(),
                "a first start makes one profile \"Meine Geige\"");
        expect (active != nullptr && near (active->values.inputGainDb, 6.0f) && active->values.lowestNote == 48
                    && near (active->values.deadZone, 0.08f) && near (engine.inputGainDb, 6.0f) && near (zone, 0.08f),
                "the first profile holds the values the app ran with");
        expect (store.unreadableText.isEmpty(), "an empty text is not unreadable");
    }

    // toJson -> open gives the same list, the same active profile and the same next id.
    {
        vm::Settings engine;
        float zone = 0.06f;
        ProfileStore store;
        store.open ({}, engine, zone, {}, "2.1.0");
        vm::ProfileValues second;
        second.inputGainDb = 12.5f;
        second.jumpGuard = true;
        second.deadZone = 0.22f;
        const int b = store.list.add (juce::String::fromUTF8 ("E-Geige f\xc3\xbcnf Saiten").toStdString(), second);
        const int c = store.list.add ("Dritte", {});
        store.list.setActive (b);
        store.list.remove (c);
        store.markChanged();
        const auto text = store.toJson();

        vm::Settings other;
        other.inputGainDb = -3.0f;
        float otherZone = 0.1f;
        ProfileStore again;
        const auto opened = again.open (text, other, otherZone, "2.1.0", "2.1.0");
        bool same = again.list.all().size() == store.list.all().size();
        for (size_t i = 0; same && i < store.list.all().size(); ++i)
            same = again.list.all()[i].id == store.list.all()[i].id && again.list.all()[i].name == store.list.all()[i].name
                && vm::sameProfileValues (again.list.all()[i].values, store.list.all()[i].values);
        expect (same && again.list.activeId() == b && again.list.nextId() == store.list.nextId() && ! opened.created,
                "the profiles come back from the settings file");
        expect (! opened.outside && near (other.inputGainDb, 12.5f) && near (otherZone, 0.22f) && other.jumpGuard,
                "the active profile goes into the engine; the same version reports no outside change");
        expect (again.toJson() == text, "written again unchanged, the text stays the same");
    }

    // Keys of later versions survive: at the top, per profile and in the values.
    {
        vm::Settings engine;
        float zone = 0.06f;
        ProfileStore store;
        store.open ({}, engine, zone, {}, "2.1.0");
        auto doc = juce::JSON::parse (store.toJson());
        if (auto* top = doc.getDynamicObject())
            top->setProperty ("future", 1);
        if (auto* first = doc[kKeyProfiles][0].getDynamicObject())
        {
            first->setProperty ("color", "red");
            if (auto* values = first->getProperty (kKeyValues).getDynamicObject())
                values->setProperty ("response", 2);
        }

        ProfileStore later;
        later.open (juce::JSON::toString (doc, true), engine, zone, "2.2.0", "2.1.0");
        const auto first = later.toJson();   // fills the cache
        auto louder = later.list.activeProfile() != nullptr ? later.list.activeProfile()->values : vm::ProfileValues();
        louder.inputGainDb = 9.0f;
        expect (later.list.updateActive (louder), "a changed value updates the active profile");
        const auto back = juce::JSON::parse (later.toJson());   // not marked: the cache notices the change itself
        expect (later.toJson() != first, "a change that was not marked still reaches the text");
        expect ((int) back["future"] == 1, "an unknown top-level key survives");
        expect (back[kKeyProfiles][0]["color"].toString() == "red", "an unknown key of a profile survives");
        expect ((int) back[kKeyProfiles][0][kKeyValues]["response"] == 2, "an unknown key in a profile's values survives");
        expect (std::abs ((double) back[kKeyProfiles][0][kKeyValues]["gainDb"] - 9.0) < 1.0e-6, "the known values are written");
    }

    // Unreadable text: kept once, and the start continues as a first start.
    for (const char* text : { "{ nicht lesbar", "[1, 2, 3]", "{ \"profiles\": 7 }" })
    {
        vm::Settings engine;
        engine.gateDb = -50.0f;
        float zone = 0.06f;
        ProfileStore store;
        const auto opened = store.open (text, engine, zone, "2.1.0", "2.1.0");
        expect (opened.created && store.unreadableText == text && store.list.all().size() == 1
                    && store.list.activeProfile() != nullptr && near (store.list.activeProfile()->values.gateDb, -50.0f),
                "unreadable profile text: kept, and a profile is made from the plain keys");
    }
    {
        vm::Settings engine;
        float zone = 0.06f;
        ProfileStore store;
        const auto huge = "{ \"profiles\": [], \"pad\": \"" + juce::String::repeatedString ("x", kMaxTextBytes) + "\" }";
        expect (store.open (huge, engine, zone, {}, "2.1.0").created && store.unreadableText.isNotEmpty(),
                "profile text over 1 MB is treated as unreadable");
    }

    // A visit to 2.0: the profile wins, and the change is reported.
    {
        vm::Settings engine;
        float zone = 0.06f;
        ProfileStore first;
        engine.inputGainDb = 6.0f;
        first.open ({}, engine, zone, {}, "2.1.0");
        const auto text = first.toJson();

        vm::Settings plain;      // what 2.0 left in the plain keys
        plain.inputGainDb = 0.0f;
        float plainZone = 0.06f;
        ProfileStore store;
        const auto opened = store.open (text, plain, plainZone, "2.0.0", "2.1.0");
        expect (near (plain.inputGainDb, 6.0f), "after a visit to 2.0 the profile's gain is used");
        expect (opened.outside.has_value() && near (opened.outside->inputGainDb, 0.0f) && opened.outsideVersion == "2.0.0"
                    && opened.outsideLabels.size() == 1 && opened.outsideLabels[0] == juce::String::fromUTF8 ("Verst\xc3\xa4rkung"),
                "the gain 2.0 set is reported (\"Verstaerkung\")");

        vm::Settings same;
        float sameZone = 0.06f;
        ProfileStore edited;
        expect (! edited.open (text, same, sameZone, "2.1.0", "2.1.0").outside && near (same.inputGainDb, 6.0f),
                "the same version: no outside change, the profile still wins");

        // 2.0 clamps a dead zone of 0.2 to its maximum 0.15: that is no change.
        vm::Settings wide;
        float wideZone = 0.2f;
        ProfileStore withWide;
        withWide.open ({}, wide, wideZone, {}, "2.1.0");
        float clampedZone = vm::ProfileValues::kLegacyMaxDeadZone;
        ProfileStore back;
        expect (! back.open (withWide.toJson(), wide, clampedZone, "2.0.0", "2.1.0").outside && near (clampedZone, 0.2f),
                "2.0's clamp of the dead zone is no outside change, and the profile's 0.2 stays");
    }

    // The settings table: the preset image has no profile key, the profile keys are the first kProfileTableFields of kProfileFields (2.3: 14, 2.4: 17).
    {
        const vm::Settings e;
        expect (fields::toVar (e).hasProperty ("gainDb") && ! fields::toVar (e, fields::Part::presetImage).hasProperty ("gainDb"),
                "the preset image leaves out the profile");
        const auto keys = fields::profileKeys();
        bool agree = keys.size() == vm::kProfileTableFields;
        for (int i = 0; agree && i < vm::kProfileTableFields; ++i)
            agree = keys.contains (vm::kProfileFields[i].key);
        expect (agree, "the table's profile rows are the table values of the profile");
        expect (! fields::toVar (e, fields::Part::presetImage).hasProperty (vm::settingsfile::kHarmonyLevelCurve)
                    && fields::toVar (e).hasProperty (vm::settingsfile::kHarmonyLevelCurve),
                "2.2: the level per string is in preset files, not in the preset image");
    }

    // 2.2: the level per string belongs to the profile; a profile of 2.1 has none and gets 0 dB.
    {
        vm::Settings engine;
        engine.harmonyLevelCurve = vm::curve::make ({ { 55.0f, -3.0f }, { 76.0f, 4.5f } });
        float zone = 0.06f;
        ProfileStore store;
        store.open ({}, engine, zone, {}, "2.2.0");
        const auto text = store.toJson();
        expect (juce::JSON::parse (text)[kKeyProfiles][0][kKeyValues].hasProperty (vm::settingsfile::kHarmonyLevelCurve),
                "2.2: a profile stores its level per string");

        vm::Settings other;
        float otherZone = 0.06f;
        ProfileStore again;
        again.open (text, other, otherZone, "2.2.0", "2.2.0");
        expect (other.harmonyLevelCurve == engine.harmonyLevelCurve, "2.2: the level per string comes back with the profile");

        auto old = juce::JSON::parse (text);
        if (auto* values = old[kKeyProfiles][0][kKeyValues].getDynamicObject())
            values->removeProperty (vm::settingsfile::kHarmonyLevelCurve);
        vm::Settings from21;
        float zone21 = 0.06f;
        ProfileStore store21;
        const auto opened = store21.open (juce::JSON::toString (old, true), from21, zone21, "2.1.2", "2.2.0");
        expect (from21.harmonyLevelCurve == vm::curve::defaultLevel() && ! opened.outside && ! opened.created,
                "2.2: a profile of 2.1 opens with 0 dB per string and no outside change");
    }

    // 2.4: the measured open strings and tone prints belong to the profile; a profile of 2.3 has none.
    {
        vm::Settings engine;
        engine.stringCal[1] = { 293.9f, 3600.0f };
        engine.stringTone[1][1].f0Hz = 440.0f;
        engine.stringTone[1][1].centroidHz = 1500.0f;
        engine.stringTone[1][1].hfRatioDb = -12.5f;
        engine.stringTone[1][1].harmonicDb[0] = -4.0f;
        float zone = 0.06f;
        ProfileStore store;
        store.open ({}, engine, zone, {}, "2.4.0");
        const auto text = store.toJson();

        vm::Settings other;
        float otherZone = 0.06f;
        ProfileStore again;
        again.open (text, other, otherZone, "2.4.0", "2.4.0");
        expect (near (other.stringCal[1].openHz, 293.9f) && near (other.stringCal[1].decayMs, 3600.0f)
                    && vm::tone::samePrint (other.stringTone[1][1], engine.stringTone[1][1]) && ! other.stringTone[0][0].measured(),
                "2.4: the string data comes back with the profile");

        auto old = juce::JSON::parse (text);
        if (auto* values = old[kKeyProfiles][0][kKeyValues].getDynamicObject())
        {
            values->removeProperty (vm::settingsfile::kStringCal);
            values->removeProperty (vm::settingsfile::kStringTone);
        }
        vm::Settings from23;
        float zone23 = 0.06f;
        ProfileStore store23;
        const auto opened = store23.open (juce::JSON::toString (old, true), from23, zone23, "2.3.1", "2.4.0");
        expect (! (from23.stringCal[1].openHz > 0.0f) && ! from23.stringTone[1][1].measured() && ! opened.outside && ! opened.created,
                "2.4: a profile of 2.3 opens without string data (not measured) and no outside change");
    }

    // Files: a preset load keeps the profile; the settings file carries the profiles.
    {
        struct Folder
        {
            juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                 .getNonexistentChildFile ("viologic-profiles-check", {}, false);
            Folder()  { dir.createDirectory(); }
            ~Folder() { dir.deleteRecursively(); }
        } folder;

        {
            PresetStore presets (folder.dir.getChildFile ("Presets"));
            vm::Settings preset;
            preset.inputGainDb = 12.0f;
            preset.keyRoot = 9;
            vm::Settings live;
            live.inputGainDb = 3.0f;
            live.keyRoot = 0;
            vm::Settings loaded = live;
            expect (presets.save (1, "Laut", preset) && presets.load (1, loaded), "a preset is saved and loaded");
            vm::keepProfile (loaded, live);
            expect (near (loaded.inputGainDb, 3.0f) && loaded.keyRoot == 9, "a loaded preset keeps the live gain and brings its key");
            expect (juce::JSON::toString (fields::toVar (loaded, fields::Part::presetImage))
                        == juce::JSON::toString (fields::toVar (preset, fields::Part::presetImage)),
                    "the preset image of the loaded preset equals the saved one");
        }

        {
            juce::PropertiesFile::Options options;
            options.millisecondsBeforeSaving = -1;
            const auto file = folder.dir.getChildFile ("profiles.settings");
            const juce::String text ("{\"format\":1,\"active\":1,\"nextId\":2,\"profiles\":[]}");
            {
                juce::PropertiesFile props (file, options);
                props.setValue ("lastVersion", "2.0.0");
                SettingsStore store (props);
                auto s = store.load();
                expect (s.lastVersion == "2.0.0", "lastVersion is the version that wrote the file");
                s.profilesJson = text;
                store.save (s);
                store.flush();
            }
            juce::PropertiesFile props (file, options);
            SettingsStore store (props);
            const auto s = store.load();
            expect (s.profilesJson == text, "the settings file gives back the profiles");
            expect (s.lastVersion == JUCE_APPLICATION_VERSION_STRING, "a save writes this version as lastVersion");
        }
    }

    // Names: one line, at most 40 characters.
    expect (cleanName ("  Meine\n\tGeige  ") == "Meine Geige" && cleanName (juce::String::repeatedString ("a", 60)).length() == kMaxNameLength,
            "names are cleaned");

    return failures;
}
