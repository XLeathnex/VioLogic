// ViolinMIDI core - instrument profiles (see Profiles.h).
#include "Profiles.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace vm
{

const ProfileField kProfileFields[kProfileFieldCount] = {
    { "gainDb",             "Verst\xc3\xa4rkung" },
    { "gateDb",             "In-Schwelle" },
    { "gateOffDb",          "Out-Schwelle" },
    { "octaveAttackGuard",  "Anstreich-Schutz" },
    { "octaveAttackMs",     "Anstreich-Schutz (ms)" },
    { "octaveSustainGuard", "Oktavsprung-Sperre" },
    { "octaveSustainMs",    "Oktavsprung-Sperre (ms)" },
    { "jumpGuard",          "Sprungschutz" },
    { "jumpIntervalSemis",  "Sprungschutz ab" },
    { "jumpWindowMs",       "Sprungschutz-Fenster" },
    { "jumpLockMs",         "Sprungschutz-Sperrzeit" },
    { "bridgeMs",           "\xc3\x9c" "berbr\xc3\xbc" "ckung" },
    { "lowestNote",         "Tiefster Ton" },
    { "bleedSuppression",   "Leersaiten-D\xc3\xa4mpfung" },   // 2.3
    { "bleedStrength",      "Leersaiten-D\xc3\xa4mpfung: St\xc3\xa4rke" },          // 2.4
    { "bleedWindowMs",      "Leersaiten-D\xc3\xa4mpfung: Abklingfenster" },     // 2.4
    { "bleedRetrigger",     "Leersaiten-D\xc3\xa4mpfung: Re-Trigger" },         // 2.4
    { "padDeadZone",        "Kamera-Totzone" },
    { "harmonyLevelCurve",  "Pegel je Saite" }   // 2.2
};

// 2.2: the open strings of calib::Instrument (kOpenNotes), lowest first
namespace { constexpr int kOpenStrings[7] = { 34, 41, 48, 55, 62, 69, 76 }; }

int stringsForLowestNote (int lowestNote) noexcept
{
    return 4 + (lowestNote <= 49 ? 1 : 0) + (lowestNote <= 42 ? 1 : 0) + (lowestNote <= 35 ? 1 : 0);
}

int lowestNoteForStrings (int strings) noexcept
{
    return kOpenStrings[7 - std::min (std::max (strings, 4), 7)];
}

namespace
{
    template <typename T> T clampTo (T v, T lo, T hi) noexcept { return std::min (hi, std::max (lo, v)); }
    bool near (float a, float b) noexcept { return std::abs (a - b) < 1.0e-4f; }

    constexpr int kDeadZoneField = kProfileDeadZoneField;
    constexpr int kMaxId = 1000000000;               // ids from disk above this are treated as invalid
    constexpr const char* kFallbackName = "Profil";  // a profile without a name (from disk)

    /** ASCII lower case; other bytes (UTF-8) stay as they are. */
    std::string lower (const std::string& s)
    {
        std::string out (s);
        for (auto& c : out)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char> (c - 'A' + 'a');
        return out;
    }

    /** Same points, values within 1e-4 (what the settings file stores is rounded). */
    bool sameCurve (const Curve& a, const Curve& b) noexcept
    {
        if (a.count != b.count)
            return false;
        for (int i = 0; i < a.count && i < Curve::kMaxPoints; ++i)
            if (! near (a.x[i], b.x[i]) || ! near (a.y[i], b.y[i]))
                return false;
        return true;
    }

    /** Field i of the two values differs. */
    bool differs (const ProfileValues& a, const ProfileValues& b, int i) noexcept
    {
        switch (i)
        {
            case 0:  return ! near (a.inputGainDb, b.inputGainDb);
            case 1:  return ! near (a.gateDb, b.gateDb);
            case 2:  return ! near (a.gateOffDb, b.gateOffDb);
            case 3:  return a.octaveAttackGuard != b.octaveAttackGuard;
            case 4:  return ! near (a.octaveAttackMs, b.octaveAttackMs);
            case 5:  return a.octaveSustainGuard != b.octaveSustainGuard;
            case 6:  return ! near (a.octaveSustainMs, b.octaveSustainMs);
            case 7:  return a.jumpGuard != b.jumpGuard;
            case 8:  return a.jumpIntervalSemis != b.jumpIntervalSemis;
            case 9:  return ! near (a.jumpWindowMs, b.jumpWindowMs);
            case 10: return ! near (a.jumpLockMs, b.jumpLockMs);
            case 11: return ! near (a.bridgeMs, b.bridgeMs);
            case 12: return a.lowestNote != b.lowestNote;
            case 13: return a.bleedSuppression != b.bleedSuppression;   // 2.3
            case 14: return ! near (a.bleedStrength, b.bleedStrength);   // 2.4
            case 15: return ! near (a.bleedWindowMs, b.bleedWindowMs);
            case 16: return a.bleedRetrigger != b.bleedRetrigger;
            case kProfileDeadZoneField: return ! near (a.deadZone, b.deadZone);
            case kProfileLevelCurveField: return ! sameCurve (a.levelCurve, b.levelCurve);
            default: return false;
        }
    }
}

ProfileValues ProfileValues::of (const Settings& s, float zone) noexcept
{
    ProfileValues v;
    v.inputGainDb = s.inputGainDb;               v.gateDb = s.gateDb;             v.gateOffDb = s.gateOffDb;
    v.octaveAttackGuard = s.octaveAttackGuard;   v.octaveAttackMs = s.octaveAttackMs;
    v.octaveSustainGuard = s.octaveSustainGuard; v.octaveSustainMs = s.octaveSustainMs;
    v.jumpGuard = s.jumpGuard;                   v.jumpIntervalSemis = s.jumpIntervalSemis;
    v.jumpWindowMs = s.jumpWindowMs;             v.jumpLockMs = s.jumpLockMs;     v.bridgeMs = s.bridgeMs;
    v.lowestNote = s.lowestNote;                 v.deadZone = zone;
    v.levelCurve = s.harmonyLevelCurve;
    v.bleedSuppression = s.bleedSuppression;     // 2.3
    v.bleedStrength = s.bleedStrength;           // 2.4
    v.bleedWindowMs = s.bleedWindowMs;
    v.bleedRetrigger = s.bleedRetrigger;
    std::copy (std::begin (s.stringCal), std::end (s.stringCal), std::begin (v.stringCal));   // 2.4
    for (int i = 0; i < kMaxStrings; ++i)
        for (int k = 0; k < tone::kPositions; ++k)
            v.stringTone[i][k] = s.stringTone[i][k];
    return v;
}

void ProfileValues::applyTo (Settings& s) const noexcept
{
    s.inputGainDb = inputGainDb;                 s.gateDb = gateDb;               s.gateOffDb = gateOffDb;
    s.octaveAttackGuard = octaveAttackGuard;     s.octaveAttackMs = octaveAttackMs;
    s.octaveSustainGuard = octaveSustainGuard;   s.octaveSustainMs = octaveSustainMs;
    s.jumpGuard = jumpGuard;                     s.jumpIntervalSemis = jumpIntervalSemis;
    s.jumpWindowMs = jumpWindowMs;               s.jumpLockMs = jumpLockMs;       s.bridgeMs = bridgeMs;
    s.lowestNote = lowestNote;
    s.harmonyLevelCurve = levelCurve;
    s.bleedSuppression = bleedSuppression;       // 2.3
    s.bleedStrength = bleedStrength;             // 2.4
    s.bleedWindowMs = bleedWindowMs;
    s.bleedRetrigger = bleedRetrigger;
    std::copy (std::begin (stringCal), std::end (stringCal), std::begin (s.stringCal));   // 2.4
    for (int i = 0; i < kMaxStrings; ++i)
        for (int k = 0; k < tone::kPositions; ++k)
            s.stringTone[i][k] = stringTone[i][k];
}

ProfileValues ProfileValues::clamped() const noexcept
{
    ProfileValues v (*this);
    v.inputGainDb = clampTo (v.inputGainDb, -12.0f, 36.0f);
    v.gateDb = clampTo (v.gateDb, -70.0f, -20.0f);
    v.gateOffDb = std::min (clampTo (v.gateOffDb, -90.0f, -20.0f), v.gateDb);
    v.octaveAttackMs = clampTo (v.octaveAttackMs, 0.0f, 60.0f);
    v.octaveSustainMs = clampTo (v.octaveSustainMs, 0.0f, 100.0f);
    v.jumpIntervalSemis = clampTo (v.jumpIntervalSemis, 5, 24);
    v.jumpWindowMs = clampTo (v.jumpWindowMs, 10.0f, 200.0f);
    v.jumpLockMs = clampTo (v.jumpLockMs, 20.0f, 150.0f);
    v.bridgeMs = clampTo (v.bridgeMs, 0.0f, 200.0f);
    v.lowestNote = clampTo (v.lowestNote, kAbsLowestNote, 60);
    v.deadZone = clampTo (v.deadZone, kMinDeadZone, kMaxDeadZone);
    v.bleedStrength = std::isfinite (v.bleedStrength) ? clampTo (v.bleedStrength, 0.0f, 1.0f) : 0.75f;      // 2.4
    v.bleedWindowMs = std::isfinite (v.bleedWindowMs) ? clampTo (v.bleedWindowMs, 100.0f, 2500.0f) : 900.0f;
    v.bleedRetrigger = clampTo (v.bleedRetrigger, 0, 2);
    v.levelCurve = curve::sanitised (v.levelCurve, curve::kLevelLowDb, curve::kLevelHighDb, curve::defaultLevel());
    // 2.4: implausible measurements count as not measured
    for (auto& c : v.stringCal)
    {
        if (! (std::isfinite (c.openHz) && c.openHz >= 20.0f && c.openHz <= 2000.0f))
            c.openHz = 0.0f;
        if (! (std::isfinite (c.decayMs) && c.decayMs >= 10.0f && c.decayMs <= 60000.0f))
            c.decayMs = 0.0f;
    }
    for (auto& string : v.stringTone)
        for (auto& p : string)
        {
            bool ok = std::isfinite (p.f0Hz) && p.f0Hz >= 20.0f && p.f0Hz <= 5000.0f && std::isfinite (p.centroidHz)
                   && std::isfinite (p.hfRatioDb);
            for (float h : p.harmonicDb)
                ok = ok && std::isfinite (h);
            if (! ok)
                p = tone::Print();
            else
            {
                p.centroidHz = clampTo (p.centroidHz, 0.0f, 50000.0f);
                p.hfRatioDb = clampTo (p.hfRatioDb, -100.0f, 100.0f);
                for (float& h : p.harmonicDb)
                    h = clampTo (h, tone::kFloorDb, 60.0f);
            }
        }
    return v;
}

bool sameStringData (const ProfileValues& a, const ProfileValues& b) noexcept
{
    for (int i = 0; i < kMaxStrings; ++i)
    {
        if (std::abs (a.stringCal[i].openHz - b.stringCal[i].openHz) >= 1.0e-3f
            || std::abs (a.stringCal[i].decayMs - b.stringCal[i].decayMs) >= 1.0e-3f)
            return false;
        for (int k = 0; k < tone::kPositions; ++k)
            if (! tone::samePrint (a.stringTone[i][k], b.stringTone[i][k]))
                return false;
    }
    return true;
}

bool sameProfileValues (const ProfileValues& a, const ProfileValues& b) noexcept
{
    for (int i = 0; i < kProfileFieldCount; ++i)
        if (differs (a, b, i))
            return false;
    return sameStringData (a, b);   // 2.4
}

std::vector<int> outsideChanges (const ProfileValues& outside, const ProfileValues& profile)
{
    std::vector<int> changed;
    for (int i = 0; i < kProfileFieldCount; ++i)
    {
        if (! differs (outside, profile, i))
            continue;

        // 2.0 clamps the dead zone to its own maximum when it writes the camera settings: no change.
        if (i == kDeadZoneField && near (outside.deadZone, std::min (profile.deadZone, ProfileValues::kLegacyMaxDeadZone)))
            continue;

        changed.push_back (i);
    }
    return changed;
}

void applyLowestLatency (Settings& e) noexcept
{
    // 2.0 also set both octave guards and switched the jump guard off: those belong to the profile now.
    e.response = Response::Fast;
    e.bendMode = BendMode::Continuous;
    e.vibratoSmoothing = 0.0f;
    e.dynamicsSmoothingMs = 0.0f;
    e.overlapMs = 0.0f;
    e.releaseMs = 0.0f;
}

//==============================================================================
const InstrumentProfile* ProfileList::find (int id) const noexcept
{
    if (id <= 0)
        return nullptr;

    for (const auto& p : list)
        if (p.id == id)
            return &p;
    return nullptr;
}

bool ProfileList::setActive (int id) noexcept
{
    if (find (id) == nullptr)
        return false;

    active = id;
    return true;
}

std::string ProfileList::uniqueName (const std::string& wanted, int exceptId) const
{
    const auto taken = [this, exceptId] (const std::string& name)
    {
        const auto key = lower (name);
        for (const auto& p : list)
            if (p.id != exceptId && lower (p.name) == key)
                return true;
        return false;
    };

    if (! taken (wanted))
        return wanted;

    // At most list.size() names can be taken, so one of these is free.
    for (size_t n = 2; n < list.size() + 3; ++n)
        if (auto candidate = wanted + " " + std::to_string (n); ! taken (candidate))
            return candidate;

    return wanted + " " + std::to_string (list.size() + 3);
}

int ProfileList::add (const std::string& name, const ProfileValues& values)
{
    if (counter >= kMaxId)
        return 0;

    InstrumentProfile p;
    p.id = counter++;
    p.name = uniqueName (name.empty() ? std::string (kFallbackName) : name);
    p.values = values.clamped();
    list.push_back (std::move (p));

    if (active == 0)
        active = list.back().id;
    return list.back().id;
}

bool ProfileList::rename (int id, const std::string& name)
{
    if (name.empty())
        return false;

    for (auto& p : list)
        if (p.id == id)
        {
            p.name = uniqueName (name, id);
            return true;
        }
    return false;
}

int ProfileList::remove (int id)
{
    if (list.size() < 2)
        return 0;

    const auto it = std::find_if (list.begin(), list.end(), [id] (const InstrumentProfile& p) { return p.id == id; });
    if (it == list.end())
        return 0;

    const auto index = static_cast<size_t> (it - list.begin());
    list.erase (it);

    if (active == id)
        active = list[std::min (index, list.size() - 1)].id;   // the next one, or the one before the last
    return active;
}

bool ProfileList::updateActive (const ProfileValues& values)
{
    for (auto& p : list)
        if (p.id == active)
        {
            const auto v = values.clamped();
            if (sameProfileValues (p.values, v))
                return false;

            p.values = v;
            return true;
        }
    return false;
}

int ProfileList::step (int fromId, int delta) const noexcept
{
    if (list.empty())
        return 0;

    const auto n = static_cast<long> (list.size());
    long index = -1;
    for (long i = 0; i < n; ++i)
        if (list[static_cast<size_t> (i)].id == fromId)
            index = i;

    // An unknown start: forwards begins at the first, backwards at the last.
    if (index < 0)
        return delta >= 0 ? list.front().id : list.back().id;

    const long moved = ((index + static_cast<long> (delta) % n) % n + n) % n;
    return list[static_cast<size_t> (moved)].id;
}

void ProfileList::restore (std::vector<InstrumentProfile> profiles, int activeId, int nextIdValue)
{
    list.clear();
    active = 0;

    const auto valid = [] (int id) { return id > 0 && id < kMaxId; };

    counter = valid (nextIdValue) ? nextIdValue : 1;
    for (const auto& p : profiles)
        if (valid (p.id))
            counter = std::max (counter, p.id + 1);

    for (auto& p : profiles)
    {
        if (! valid (p.id) || find (p.id) != nullptr)
        {
            if (counter >= kMaxId)
                continue;
            p.id = counter++;   // a copied entry with the same id gets its own
        }

        p.name = uniqueName (p.name.empty() ? std::string (kFallbackName) : p.name);
        p.values = p.values.clamped();
        list.push_back (std::move (p));
    }

    active = find (activeId) != nullptr ? activeId : (list.empty() ? 0 : list.front().id);
}

} // namespace vm
