// ViolinMIDI - tests for the instrument profiles (2.1, core/Profiles.h): the
// values and their round trip, changes made by another version, the preset
// rule, "Lowest Latenz", the list operations and the agreement with the
// settings table's profile rows.
//
// Included by test_main.cpp inside its anonymous namespace (it uses check());
// Profiles.h is included at its top.
#pragma once

namespace profiletest
{
    using Field = vm::settingsfile::Field;

    bool near (double a, double b, double tolerance = 1.0e-5) { return std::abs (a - b) <= tolerance; }

    /** A value of the row that differs from the default settings' one, inside the row's range. */
    double otherValue (const Field& f)
    {
        const double now = f.get (vm::Settings());
        if (f.type == Field::Type::Flag)
            return now >= 0.5 ? 0.0 : 1.0;
        const double candidate = f.type == Field::Type::Whole ? std::floor (f.low + (f.high - f.low) * 0.37)
                                                              : f.low + (f.high - f.low) * 0.37;
        return near (candidate, now) ? f.high : candidate;
    }

    /** Keys of the rows in which the two settings differ. */
    std::vector<std::string> differingRows (const vm::Settings& a, const vm::Settings& b)
    {
        std::vector<std::string> keys;
        for (const auto& f : vm::settingsfile::table())
            if (! near (f.get (a), f.get (b)))
                keys.emplace_back (f.key);
        return keys;
    }

    bool contains (const std::vector<std::string>& keys, const std::string& key)
    {
        return std::find (keys.begin(), keys.end(), key) != keys.end();
    }

    /** Settings with every table row at a random value inside its range. */
    vm::Settings randomSettings (std::mt19937& rng)
    {
        vm::Settings s;
        for (const auto& f : vm::settingsfile::table())
        {
            std::uniform_real_distribution<double> d (f.low, f.high);
            double v = d (rng);
            if (f.type != Field::Type::Number)
                v = std::floor (v + 0.5);
            f.set (s, v);
        }
        return s;
    }

    /** The 15 values, each different from the defaults. */
    vm::ProfileValues unusual()
    {
        vm::ProfileValues v;
        v.inputGainDb = 6.5f;
        v.gateDb = -48.0f;
        v.gateOffDb = -56.0f;
        v.octaveAttackGuard = false;
        v.octaveAttackMs = 31.0f;
        v.octaveSustainGuard = false;
        v.octaveSustainMs = 42.0f;
        v.jumpGuard = true;
        v.jumpIntervalSemis = 12;
        v.jumpWindowMs = 120.0f;
        v.jumpLockMs = 90.0f;
        v.bridgeMs = 45.0f;
        v.lowestNote = 48;
        v.deadZone = 0.2f;
        v.levelCurve = vm::curve::make ({ { 48.0f, -3.0f }, { 55.0f, 2.5f }, { 76.0f, -6.0f } });   // 2.2
        return v;
    }

    /** Index of the key in kProfileFields, or -1. */
    int fieldIndex (const std::string& key)
    {
        for (int i = 0; i < vm::kProfileFieldCount; ++i)
            if (key == vm::kProfileFields[i].key)
                return i;
        return -1;
    }
}

void profilesValues()
{
    using namespace profiletest;

    check (near (vm::ProfileValues::kLegacyMaxDeadZone, 0.15) && vm::ProfileValues::kLegacyMaxDeadZone < vm::ProfileValues::kMaxDeadZone,
           "2.0's dead zone maximum (0.15) is below 2.1's");
    check (near (vm::ProfileValues::kMinDeadZone, 0.03) && near (vm::ProfileValues::kMaxDeadZone, 0.25), "dead zone range 0.03 .. 0.25");

    // The defaults are those of vm::Settings and of the camera (0.06).
    check (vm::sameProfileValues (vm::ProfileValues::of (vm::Settings(), 0.06f), vm::ProfileValues()),
           "the profile defaults are the settings defaults");

    // of / applyTo round trip with every value away from its default.
    const auto v = unusual();
    vm::Settings s;
    v.applyTo (s);
    check (vm::sameProfileValues (vm::ProfileValues::of (s, v.deadZone), v), "of (applyTo (v)) gives v back");
    check (differingRows (s, vm::Settings()).size() == 13, "applyTo changes the 13 engine fields (got %d rows)",
           (int) differingRows (s, vm::Settings()).size());

    // applyTo leaves everything else alone: tone, key, harmony, harmonizer, wiring.
    vm::Settings other;
    other.response = vm::Response::Safe;
    other.a4Hz = 442.0f;
    other.articulation = vm::Articulation::Strong;
    other.keyRoot = 9;
    other.scaleMode = 5;
    other.triad = true;
    other.voicing = 3;
    other.harmonyGainDb = -7.0f;
    other.dryKill = true;
    other.releaseMs = 300.0f;
    other.highestNote = 100;
    const auto before = other;
    v.applyTo (other);
    const auto changed = differingRows (other, before);
    bool onlyProfile = changed.size() == 13;
    for (const auto& key : changed)
        onlyProfile = onlyProfile && fieldIndex (key) >= 0 && fieldIndex (key) < 13;
    check (onlyProfile, "applyTo changes only profile rows");
    check (other.response == vm::Response::Safe && near (other.a4Hz, 442.0) && other.articulation == vm::Articulation::Strong && other.keyRoot == 9 && other.dryKill
               && near (other.harmonyGainDb, -7.0) && other.highestNote == 100 && other.formantCurve == before.formantCurve,
           "applyTo leaves Ansprache, Kammerton, key, harmony, harmonizer and wiring alone");

    // clamped: the ranges of the settings table, Out <= In, the dead zone 0.03 .. 0.25.
    for (const auto& f : vm::settingsfile::table())
    {
        if (f.scope != Field::Scope::profile)
            continue;

        for (const double outside : { f.high + 1000.0, f.low - 1000.0 })
        {
            vm::Settings wild;
            f.set (wild, outside);
            auto c = vm::ProfileValues::of (wild, 0.06f).clamped();
            vm::Settings back;
            c.applyTo (back);
            const double got = f.get (back);
            check (got >= f.low - 1.0e-6 && got <= f.high + 1.0e-6, "clamped: %s = %g is outside %g .. %g", f.key, got, f.low, f.high);
        }
    }

    auto wild = v;
    wild.gateDb = -30.0f;
    wild.gateOffDb = -25.0f;
    wild.deadZone = 0.9f;
    wild.lowestNote = 99;
    auto c = wild.clamped();
    check (c.gateOffDb <= c.gateDb && near (c.gateOffDb, -30.0), "clamped: Out is never above In (got %g / %g)", c.gateOffDb, c.gateDb);
    check (near (c.deadZone, 0.25) && c.lowestNote == 60, "clamped: dead zone <= 0.25, lowest note <= 60");
    wild.deadZone = 0.0f;
    wild.lowestNote = 0;
    c = wild.clamped();
    check (near (c.deadZone, 0.03) && c.lowestNote == vm::kAbsLowestNote, "clamped: dead zone >= 0.03, lowest note >= %d", vm::kAbsLowestNote);
    check (vm::sameProfileValues (v.clamped(), v), "values inside the ranges are not changed by clamped()");

    // sameProfileValues: floats within 1e-4, every field counts.
    auto almost = v;
    almost.inputGainDb += 5.0e-5f;
    check (vm::sameProfileValues (almost, v), "a difference below 1e-4 is the same value");
    almost.inputGainDb = v.inputGainDb + 5.0e-3f;
    check (! vm::sameProfileValues (almost, v), "a difference of 5e-3 is not");
    for (int i = 0; i < vm::kProfileFieldCount; ++i)
    {
        vm::Settings a;
        float zone = 0.06f;
        if (i == vm::kProfileDeadZoneField)
            zone = 0.11f;
        else if (i == vm::kProfileLevelCurveField)
            a.harmonyLevelCurve = vm::curve::flat (-2.0f);
        else if (const auto* f = vm::settingsfile::find (vm::kProfileFields[i].key))
            f->set (a, otherValue (*f));
        check (! vm::sameProfileValues (vm::ProfileValues::of (a, zone), vm::ProfileValues()),
               "sameProfileValues sees a change of %s", vm::kProfileFields[i].key);
    }
}

void profilesOutsideChanges()
{
    using namespace profiletest;

    const auto profile = unusual();   // dead zone 0.2
    check (vm::outsideChanges (profile, profile).empty(), "equal values: no change");

    auto outside = profile;
    outside.inputGainDb = 0.0f;
    auto changes = vm::outsideChanges (outside, profile);
    check (changes.size() == 1 && changes[0] == 0, "a different gain: {0}");

    // 2.0 clamps the dead zone to 0.15 when it writes the camera settings: no change.
    outside = profile;
    outside.deadZone = 0.15f;
    check (vm::outsideChanges (outside, profile).empty(), "profile 0.20, plain key 0.15 (2.0's clamp): no change");
    outside.deadZone = 0.10f;
    changes = vm::outsideChanges (outside, profile);
    check (changes.size() == 1 && changes[0] == vm::kProfileDeadZoneField, "profile 0.20, plain key 0.10: {dead zone}");

    // A profile below 0.15 is not clamped by 2.0, so 0.15 outside is a real change.
    auto narrow = profile;
    narrow.deadZone = 0.12f;
    outside = narrow;
    outside.deadZone = 0.15f;
    changes = vm::outsideChanges (outside, narrow);
    check (changes.size() == 1 && changes[0] == vm::kProfileDeadZoneField, "profile 0.12, plain key 0.15: a change");
    outside.deadZone = 0.12f;
    check (vm::outsideChanges (outside, narrow).empty(), "profile 0.12, plain key 0.12: no change");

    // Each field on its own gives exactly its index; several give them in order.
    for (int i = 0; i < vm::kProfileTableFields; ++i)
    {
        const auto* f = vm::settingsfile::find (vm::kProfileFields[i].key);
        check (f != nullptr, "kProfileFields[%d] = %s is a table row", i, vm::kProfileFields[i].key);
        if (f == nullptr)
            continue;
        vm::Settings a;
        f->set (a, otherValue (*f));
        const auto one = vm::outsideChanges (vm::ProfileValues::of (a, 0.06f), vm::ProfileValues());
        check (one.size() == 1 && one[0] == i, "a change of %s is reported as field %d", f->key, i);
    }

    outside = profile;
    outside.lowestNote = 34;
    outside.gateDb = -40.0f;
    outside.jumpGuard = false;
    changes = vm::outsideChanges (outside, profile);
    check (changes == std::vector<int> ({ 1, 7, 12 }), "several changes in field order: {1, 7, 12}");

    // 2.2: the harmony level per string is a profile value; versions before 2.2 never write it.
    outside = profile;
    outside.levelCurve = vm::curve::defaultLevel();
    changes = vm::outsideChanges (outside, profile);
    check (changes.size() == 1 && changes[0] == vm::kProfileLevelCurveField, "a different level curve: {level curve}");
    outside.levelCurve = profile.levelCurve;
    outside.levelCurve.y[1] += 5.0e-5f;
    check (vm::outsideChanges (outside, profile).empty(), "a level curve within 1e-4: no change");
}

void profilesPresetRule()
{
    using namespace profiletest;

    vm::Settings live;
    unusual().applyTo (live);
    live.dryKill = true;
    live.keyRoot = 0;
    live.response = vm::Response::Normal;

    // A preset with gain 12 dB and A minor: the key comes, the gain stays.
    vm::Settings preset;
    preset.inputGainDb = 12.0f;
    preset.gateDb = -30.0f;
    preset.lowestNote = 55;
    preset.keyRoot = 9;
    preset.scaleMode = 1;
    preset.response = vm::Response::Fast;
    preset.harmonyGainDb = -4.0f;
    preset.dryKill = false;

    auto loaded = preset;
    vm::keepProfile (loaded, live);
    check (vm::sameProfileValues (vm::ProfileValues::of (loaded, 0.2f), vm::ProfileValues::of (live, 0.2f)),
           "a loaded preset keeps the 13 live profile values");
    check (near (loaded.inputGainDb, live.inputGainDb) && loaded.lowestNote == live.lowestNote, "the gain and lowest note stay");
    check (loaded.keyRoot == 9 && loaded.scaleMode == 1 && loaded.response == vm::Response::Fast && near (loaded.harmonyGainDb, -4.0),
           "the preset's key, Ansprache and harmony level come");
    check (loaded.dryKill, "the wiring (dryKill) stays as it is live");
    check (loaded.harmonyLevelCurve == live.harmonyLevelCurve && loaded.formantCurve == preset.formantCurve,
           "2.2: the level per string stays (profile), the formant curve comes (sound)");

    // Exactly the rows that are not Scope::preset come from live.
    const auto fromLive = differingRows (loaded, preset);
    bool onlyKept = true;
    for (const auto& key : fromLive)
        onlyKept = onlyKept && vm::settingsfile::find (key) != nullptr && vm::settingsfile::find (key)->scope != Field::Scope::preset;
    check (onlyKept && contains (fromLive, "gainDb") && contains (fromLive, "dryKill"), "only profile and wiring rows are kept");

    // A preset without the keys (a fresh vm::Settings, as PresetStore::load starts from) keeps the live values.
    vm::Settings fresh;
    vm::keepProfile (fresh, live);
    check (vm::sameProfileValues (vm::ProfileValues::of (fresh, 0.2f), vm::ProfileValues::of (live, 0.2f)),
           "a preset without profile keys keeps the live values, not the defaults");

    // Random live states: the rule holds for every row.
    std::mt19937 rng (21);
    for (int run = 0; run < 50; ++run)
    {
        const auto a = randomSettings (rng);
        auto b = randomSettings (rng);
        b.harmonyLevelCurve = vm::curve::flat ((float) run * 0.1f);
        b.hiCutCurve = vm::curve::flat (2000.0f + (float) run);
        const auto bBefore = b;
        vm::keepProfile (b, a);
        bool ok = true;
        for (const auto& f : vm::settingsfile::table())
            ok = ok && near (f.get (b), f.scope == Field::Scope::preset ? f.get (bBefore) : f.get (a));
        ok = ok && b.harmonyLevelCurve == a.harmonyLevelCurve && b.hiCutCurve == bBefore.hiCutCurve;
        check (ok, "random run %d: the preset rule keeps exactly the profile and wiring rows", run);
    }
}

void profilesLowestLatency()
{
    using namespace profiletest;

    std::mt19937 rng (7);
    for (int run = 0; run < 100; ++run)
    {
        auto s = randomSettings (rng);
        s.highestNote = 100;
        const auto before = s;
        vm::applyLowestLatency (s);

        check (s.response == vm::Response::Fast && s.bendMode == vm::BendMode::Continuous && near (s.vibratoSmoothing, 0.0)
                   && near (s.dynamicsSmoothingMs, 0.0) && near (s.overlapMs, 0.0) && near (s.releaseMs, 0.0),
               "run %d: Lowest Latenz sets Schnell, Stufenlos and the smoothings, overlap and release to 0", run);
        check (vm::sameProfileValues (vm::ProfileValues::of (s, 0.1f), vm::ProfileValues::of (before, 0.1f)),
               "run %d: Lowest Latenz leaves the 13 profile values as they were", run);

        // Nothing but its six settings changes.
        bool onlyItsOwn = true;
        for (const auto& key : differingRows (s, before))
            onlyItsOwn = onlyItsOwn && (key == "response" || key == "bendMode" || key == "vibratoSmoothing"
                                        || key == "dynamicsSmoothingMs" || key == "overlapMs" || key == "releaseMs");
        check (onlyItsOwn && s.keyRoot == before.keyRoot && s.dryKill == before.dryKill && s.highestNote == 100,
               "run %d: Lowest Latenz changes only its own six settings", run);
    }

    // In particular the guards that 2.0 set stay: a profile with the jump guard on keeps it.
    vm::Settings guarded;
    guarded.jumpGuard = true;
    guarded.octaveAttackGuard = false;
    guarded.octaveAttackMs = 55.0f;
    vm::applyLowestLatency (guarded);
    check (guarded.jumpGuard && ! guarded.octaveAttackGuard && near (guarded.octaveAttackMs, 55.0),
           "the jump guard and the octave guards of the profile stay (2.0 changed them)");
}

void profilesList()
{
    using namespace profiletest;

    vm::ProfileList empty;
    check (empty.empty() && empty.activeId() == 0 && empty.activeProfile() == nullptr && empty.step (0, 1) == 0
               && ! empty.setActive (1) && ! empty.updateActive ({}) && empty.find (0) == nullptr,
           "an empty list has no active profile");

    // The first one becomes active; names are unique, ASCII case-insensitive.
    vm::ProfileList list;
    const int a = list.add ("Meine Geige", {});
    const int b = list.add ("meine geige", {});
    const int c = list.add ("MEINE GEIGE", {});
    check (a == 1 && b == 2 && c == 3 && list.activeId() == a, "ids 1, 2, 3; the first profile is active");
    check (list.find (b) != nullptr && list.find (b)->name == "meine geige 2" && list.find (c)->name == "MEINE GEIGE 3",
           "taken names get \" 2\", \" 3\" (got \"%s\", \"%s\")", list.find (b)->name.c_str(), list.find (c)->name.c_str());
    check (list.uniqueName ("Neu") == "Neu" && list.uniqueName ("meine Geige") == "meine Geige 4", "uniqueName");
    check (list.uniqueName ("Meine Geige", a) == "Meine Geige", "uniqueName ignores the profile being renamed");

    // Rename: onto a taken name -> suffix; to itself -> unchanged; empty -> refused.
    check (list.rename (c, "Meine Geige") && list.find (c)->name == "Meine Geige 3", "rename onto a taken name gets a suffix");
    check (list.rename (a, "Meine Geige") && list.find (a)->name == "Meine Geige", "rename to itself leaves the name");
    check (list.rename (a, "meine GEIGE") && list.find (a)->name == "meine GEIGE", "rename to itself in another case is allowed");
    check (! list.rename (a, "") && list.find (a)->name == "meine GEIGE", "an empty name is refused");
    check (! list.rename (99, "X"), "rename of an unknown id fails");
    check (list.add ("", {}) == 4 && list.find (4)->name == "Profil", "a profile without a name is called \"Profil\"");

    // Step wraps both ways; an unknown start begins at the ends.
    check (list.step (a, 1) == b && list.step (c, 1) == 4 && list.step (4, 1) == a, "step +1 wraps");
    check (list.step (a, -1) == 4 && list.step (b, -1) == a, "step -1 wraps");
    check (list.step (a, 0) == a && list.step (a, 2) == c && list.step (a, -5) == 4, "step by 0, 2 and -5");
    check (list.step (77, 1) == a && list.step (77, -1) == 4, "an unknown start: first or last");

    // setActive
    check (! list.setActive (77) && list.activeId() == a, "an unknown id does not change the active profile");
    check (list.setActive (c) && list.activeProfile() == list.find (c), "setActive");

    // Remove: the active one -> the next; the last in the list -> the one before; others keep the active one.
    check (list.remove (b) == c && list.activeId() == c, "removing another profile keeps the active one");
    check (list.remove (77) == 0 && list.all().size() == 3, "removing an unknown id is refused");
    check (list.remove (c) == 4 && list.activeId() == 4, "removing the active one activates the next");
    check (list.setActive (4) && list.remove (4) == a, "removing the active last one activates the one before");
    check (list.all().size() == 1 && list.remove (a) == 0 && list.all().size() == 1 && list.activeId() == a,
           "the last profile is never removed");

    // Ids are never used again, also after removing the highest.
    check (list.add ("Neu", {}) == 5 && list.nextId() == 6, "ids are not used again (got next id %d)", list.nextId());

    // updateActive: clamped, true once, then false.
    vm::ProfileValues louder;
    louder.inputGainDb = 3.0f;
    check (list.updateActive (louder) && ! list.updateActive (louder), "updateActive: true once, then false");
    louder.inputGainDb = 99.0f;
    check (list.updateActive (louder) && near (list.activeProfile()->values.inputGainDb, 36.0), "updateActive clamps");
    check (list.find (5)->values.inputGainDb < 1.0f, "updateActive changes only the active profile");

    // add clamps as well.
    auto wide = unusual();
    wide.deadZone = 0.5f;
    const int w = list.add ("Weit", wide);
    check (near (list.find (w)->values.deadZone, 0.25), "add clamps the values");

    // restore: duplicate, zero and negative ids get new ones; empty names "Profil"; unknown active -> first.
    vm::ProfileList restored;
    vm::ProfileValues hot;
    hot.gateOffDb = 0.0f;
    restored.restore ({ { 5, "X", {} }, { 5, "Y", {} }, { 0, "", hot }, { -3, "x", {} } }, 9, 2);
    const auto& all = restored.all();
    check (all.size() == 4 && all[0].id == 5 && all[1].id == 6 && all[2].id == 7 && all[3].id == 8,
           "restore: duplicate and invalid ids get new ones, in order");
    check (restored.activeId() == 5 && all[2].name == "Profil" && all[3].name == "x 2" && restored.nextId() == 9,
           "restore: unknown active -> the first, empty name -> \"Profil\", names unique, next id above all");
    check (all[2].values.gateOffDb <= all[2].values.gateDb, "restore clamps the values");

    vm::ProfileList kept;
    kept.restore ({ { 3, "A", {} }, { 8, "B", {} } }, 8, 20);
    check (kept.activeId() == 8 && kept.nextId() == 20 && kept.add ("C", {}) == 20, "restore keeps a valid active id and next id");

    vm::ProfileList none;
    none.restore ({}, 4, 7);
    check (none.empty() && none.activeId() == 0 && none.nextId() == 7, "restore of nothing: empty");

    vm::ProfileList huge;
    huge.restore ({ { 2000000000, "Gross", {} } }, 2000000000, 2100000000);
    check (huge.all().size() == 1 && huge.all()[0].id == 1 && huge.activeId() == 1 && huge.nextId() == 2,
           "restore: ids from disk beyond a billion are replaced (no overflow)");
}

void profilesTableAgrees()
{
    using namespace profiletest;

    // The rows marked profile are exactly kProfileFields[0..16] (2.3: + bleedSuppression; 2.4: + its three options); then the camera's key and the level curve.
    const auto keys = vm::settingsfile::keysOf (Field::Scope::profile);
    check (keys.size() == 17 && vm::kProfileTableFields == 17, "17 profile rows in the table (got %d)", (int) keys.size());
    std::set<std::string> fromTable (keys.begin(), keys.end()), fromProfile;
    for (int i = 0; i < vm::kProfileTableFields; ++i)
        fromProfile.insert (vm::kProfileFields[i].key);
    check (fromTable == fromProfile && fromProfile.size() == 17, "the table's profile rows are kProfileFields[0..16]");
    check (std::string (vm::kProfileFields[vm::kProfileDeadZoneField].key) == "padDeadZone", "after them the camera's padDeadZone");
    check (std::string (vm::kProfileFields[vm::kProfileLevelCurveField].key) == vm::settingsfile::kHarmonyLevelCurve,
           "then the harmony level curve (2.2)");
    int profileCurves = 0;
    for (const auto& c : vm::settingsfile::curves())
        if (c.inProfile)
        {
            ++profileCurves;
            check (std::string (c.key) == vm::settingsfile::kHarmonyLevelCurve, "the profile's curve is the level curve, not %s", c.key);
        }
    check (profileCurves == 1, "one curve belongs to the profile (got %d)", profileCurves);
    for (int i = 0; i < vm::kProfileFieldCount; ++i)
        check (std::strlen (vm::kProfileFields[i].label) > 0, "field %d has a label", i);

    const auto wiring = vm::settingsfile::keysOf (Field::Scope::wiring);
    check (wiring == std::vector<std::string> ({ "dryKill" }), "the wiring is dryKill alone");

    // Setting a profile row via the table and copying through ProfileValues transfers it, and nothing else.
    for (const auto& f : vm::settingsfile::table())
    {
        vm::Settings a;
        f.set (a, otherValue (f));
        vm::Settings b;
        vm::ProfileValues::of (a, 0.06f).applyTo (b);
        const auto moved = differingRows (b, vm::Settings());

        if (f.scope == Field::Scope::profile)
        {
            check (moved.size() == 1 && moved[0] == f.key, "%s goes through ProfileValues, and nothing else", f.key);
            const auto changes = vm::outsideChanges (vm::ProfileValues::of (a, 0.06f), vm::ProfileValues());
            check (changes.size() == 1 && changes[0] == fieldIndex (f.key), "%s: field index and key agree", f.key);
        }
        else
        {
            check (moved.empty(), "%s is not part of the profile", f.key);
        }
    }

    // keepOnPresetLoad copies exactly the rows that are not Scope::preset.
    std::mt19937 rng (3);
    const auto live = randomSettings (rng);
    auto loaded = randomSettings (rng);
    const auto before = loaded;
    vm::keepOnPresetLoad (loaded, live);
    for (const auto& f : vm::settingsfile::table())
        check (near (f.get (loaded), f.scope == Field::Scope::preset ? f.get (before) : f.get (live)),
               "keepOnPresetLoad: %s", f.key);
}

// 2.2: the string count of the "Geigen-Preset", the level per string, and settings of older versions.
void profilesStrings22()
{
    using namespace profiletest;

    // The string count agrees with the calibration's instrument for every lowest note.
    for (int n = vm::kAbsLowestNote; n <= 60; ++n)
        check (vm::stringsForLowestNote (n) == vm::calib::Instrument::fromLowestNote (n).strings,
               "lowest note %d: %d strings, the calibration says %d", n, vm::stringsForLowestNote (n),
               vm::calib::Instrument::fromLowestNote (n).strings);

    const int expected[] = { 55, 48, 41, 34 };   // G3, C3, F2, B-flat 1
    for (int strings = 4; strings <= 7; ++strings)
    {
        const int low = vm::lowestNoteForStrings (strings);
        check (low == expected[strings - 4] && low == vm::calib::Instrument::withStrings (strings).lowest(),
               "%d strings set the lowest note %d", strings, low);
        check (vm::stringsForLowestNote (low) == strings, "%d strings: the lowest note shows %d again", strings,
               vm::stringsForLowestNote (low));
    }
    check (vm::lowestNoteForStrings (3) == 55 && vm::lowestNoteForStrings (9) == 34, "string counts outside 4 .. 7 are clamped");

    // The level curve: sanitised by clamped(), part of sameProfileValues.
    auto v = unusual();
    v.levelCurve = vm::curve::make ({ { 20.0f, -40.0f }, { 60.0f, 30.0f } });
    const auto c = v.clamped();
    check (c.levelCurve.count == 2 && near (c.levelCurve.x[0], vm::curve::kLowNote) && near (c.levelCurve.y[0], -24.0)
               && near (c.levelCurve.y[1], 12.0), "clamped: the level curve inside B-flat 1 .. E6 and -24 .. +12 dB");
    v.levelCurve.count = 0;
    check (v.clamped().levelCurve == vm::curve::defaultLevel(), "clamped: an empty level curve becomes 0 dB everywhere");
    check (vm::ProfileValues().levelCurve == vm::Settings().harmonyLevelCurve, "the profile's level default is the settings default");

    // Settings text of 2.1 (no 2.2 keys): every 2.2 value has its default, i.e. 2.1's behaviour.
    vm::Settings old;
    old.inputGainDb = 7.0f;
    old.lowestNote = 41;
    std::string text = vm::settingsfile::toText (old);
    std::string without;
    std::istringstream lines (text);
    for (std::string line; std::getline (lines, line);)
    {
        const auto key = line.substr (0, line.find ('='));
        if (key != "rootInHarmony" && key != "glissLock" && key != "harmonyTrimDb" && key != "doubleString" && key != "harmonyLevelCurve")
            without += line + "\n";
    }
    vm::Settings fresh;
    check (vm::settingsfile::fromText (without, fresh), "2.1's settings text reads");
    check (fresh.rootInHarmony && ! fresh.glissLock && ! fresh.doubleString && near (fresh.harmonyTrimDb, 0.0)
               && fresh.harmonyLevelCurve == vm::curve::defaultLevel() && near (fresh.inputGainDb, 7.0) && fresh.lowestNote == 41,
           "2.1's settings: the 2.2 values are the defaults, the rest is kept");

    // ...and 2.2's text gives every 2.2 value back.
    vm::Settings now;
    now.rootInHarmony = false;
    now.glissLock = true;
    now.doubleString = true;
    now.harmonyTrimDb = -6.5f;
    now.harmonyLevelCurve = vm::curve::make ({ { 41.0f, -4.0f }, { 55.0f, 1.5f }, { 76.0f, -2.0f } });
    vm::Settings back;
    check (vm::settingsfile::fromText (vm::settingsfile::toText (now), back), "2.2's settings text reads");
    check (! back.rootInHarmony && back.glissLock && back.doubleString && near (back.harmonyTrimDb, -6.5)
               && vm::sameProfileValues (vm::ProfileValues::of (back, 0.06f), vm::ProfileValues::of (now, 0.06f)),
           "2.2's settings text: the switches, the trim and the level per string come back");

    // A profile switch brings the level curve, a preset load does not touch it.
    vm::Settings live;
    unusual().applyTo (live);
    check (live.harmonyLevelCurve == unusual().levelCurve, "applyTo sets the level curve");
    vm::Settings preset;
    preset.harmonyLevelCurve = vm::curve::flat (6.0f);
    vm::keepProfile (preset, live);
    check (preset.harmonyLevelCurve == live.harmonyLevelCurve, "a preset load keeps the profile's level curve");
}
