#include "SettingsText.h"

#include "Scale.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <type_traits>

namespace vm
{
namespace settingsfile
{

namespace
{
    using E = Settings;

    /** Rounds as juce::roundToInt did in 2.0: to the nearest, a half to the even one. */
    int whole (double v) noexcept   { return static_cast<int> (std::lrint (v)); }

    Field flag (const char* key, bool E::* member)
    {
        Field f;
        f.key = key;
        f.type = Field::Type::Flag;
        f.get = [member] (const E& e) { return e.*member ? 1.0 : 0.0; };
        f.set = [member] (E& e, double v) { e.*member = v >= 0.5; };
        return f;
    }

    Field whole (const char* key, int E::* member, int low, int high)
    {
        Field f;
        f.key = key;
        f.type = Field::Type::Whole;
        f.low = low;
        f.high = high;
        f.get = [member] (const E& e) { return static_cast<double> (e.*member); };
        f.set = [member] (E& e, double v) { e.*member = whole (v); };
        return f;
    }

    template <typename Enum>
    Field choice (const char* key, Enum E::* member, int count)
    {
        Field f;
        f.key = key;
        f.type = Field::Type::Whole;
        f.high = count - 1;
        f.get = [member] (const E& e) { return static_cast<double> (static_cast<int> (e.*member)); };
        f.set = [member] (E& e, double v) { e.*member = static_cast<Enum> (whole (v)); };
        return f;
    }

    Field number (const char* key, float E::* member, double low, double high)
    {
        Field f;
        f.key = key;
        f.low = low;
        f.high = high;
        f.get = [member] (const E& e) { return static_cast<double> (e.*member); };
        f.set = [member] (E& e, double v) { e.*member = static_cast<float> (v); };
        return f;
    }

    // The string literals stay valid throughout the life of the table.
    template <typename T>
    Field companion (const char* key, T (E::*member)[scale::kMaxVoices], int index, double low, double high)
    {
        Field f;
        f.key = key;
        f.low = low;
        f.high = high;
        f.get = [member, index] (const E& e) { return static_cast<double> ((e.*member)[index]); };
        if constexpr (std::is_same_v<T, bool>)
        {
            f.type = Field::Type::Flag;
            f.set = [member, index] (E& e, double v) { (e.*member)[index] = v >= 0.5; };
        }
        else
            f.set = [member, index] (E& e, double v) { (e.*member)[index] = static_cast<T> (v); };
        return f;
    }

    // Stable keys for the independently addressable slot settings. A raw
    // knob can mean e.g. dB in one effect and Hz in another. The active
    // descriptor constrains its physical range at the API boundary.
    std::vector<Field> withRack (std::vector<Field> fields)
    {
        static constexpr const char* keys[4][15] = {
            { "fx2Type", "fx2Id", "fx2Enabled", "fx2AS", "fx2AH", "fx2MS", "fx2MH", "fx2Mix", "fx2P1", "fx2P2", "fx2P3", "fx2P4", "fx2P5", "fx2P6", "fx2P7" },
            { "fx3Type", "fx3Id", "fx3Enabled", "fx3AS", "fx3AH", "fx3MS", "fx3MH", "fx3Mix", "fx3P1", "fx3P2", "fx3P3", "fx3P4", "fx3P5", "fx3P6", "fx3P7" },
            { "fx4Type", "fx4Id", "fx4Enabled", "fx4AS", "fx4AH", "fx4MS", "fx4MH", "fx4Mix", "fx4P1", "fx4P2", "fx4P3", "fx4P4", "fx4P5", "fx4P6", "fx4P7" },
            { "fx5Type", "fx5Id", "fx5Enabled", "fx5AS", "fx5AH", "fx5MS", "fx5MH", "fx5Mix", "fx5P1", "fx5P2", "fx5P3", "fx5P4", "fx5P5", "fx5P6", "fx5P7" },
        };
        fields.push_back (flag ("rackEnabled", &E::rackEnabled));
        for (int i = 0; i < 4; ++i)
        {
            const auto add = [&] (int key, Field::Type type, double lo, double hi, auto get, auto set)
            {
                Field f;
                f.key = keys[i][key];
                f.type = type;
                f.low = lo;
                f.high = hi;
                f.get = [=] (const E& e) { return (double) get (e.rack[i]); };
                f.set = [=] (E& e, double v) { set (e.rack[i], v); };
                fields.push_back (f);
            };
            add (0, Field::Type::Whole, 0, (int) FxType::Count - 1,
                 [] (const FxSlot& t) { return (int) t.type; }, [] (FxSlot& t, double v) { t.type = (FxType) whole (v); });
            add (1, Field::Type::Whole, 0, 3,
                 [] (const FxSlot& t) { return t.id; }, [] (FxSlot& t, double v) { t.id = (uint8_t) whole (v); });
            constexpr bool FxSlot::* flags[] { &FxSlot::enabled, &FxSlot::as, &FxSlot::ah, &FxSlot::ms, &FxSlot::mh };
            int key = 2;
            for (auto m : flags)
                add (key++, Field::Type::Flag, 0, 1, [m] (const FxSlot& t) { return t.*m; },
                     [m] (FxSlot& t, double v) { t.*m = v >= 0.5; });
            add (7, Field::Type::Number, 0, 1, [] (const FxSlot& t) { return t.mix; },
                 [] (FxSlot& t, double v) { t.mix = (float) v; });
            for (int p = 0; p < 7; ++p)
                add (8 + p, Field::Type::Number, -120, 20000, [p] (const FxSlot& t) { return t.params[p]; },
                     [p] (FxSlot& t, double v) { t.params[p] = (float) v; });
        }
        return fields;
    }

    Field inProfile (Field f)   { f.scope = Field::Scope::profile; return f; }
    Field inWiring (Field f)    { f.scope = Field::Scope::wiring; return f; }

    std::string trim (const std::string& s)
    {
        const auto first = s.find_first_not_of (" \t\r");
        if (first == std::string::npos)
            return {};
        const auto last = s.find_last_not_of (" \t\r");
        return s.substr (first, last - first + 1);
    }

    std::vector<std::string> tokens (const std::string& s)
    {
        std::vector<std::string> list;
        std::istringstream in (s);
        std::string token;
        while (in >> token)
            list.push_back (token);
        return list;
    }

    /** A number in the C locale; the whole text must be the number. */
    template <typename Number>
    bool parse (const std::string& text, Number& value)
    {
        std::istringstream in (text);
        in.imbue (std::locale::classic());
        Number v {};
        if (! (in >> v))
            return false;
        in >> std::ws;
        if (! in.eof())
            return false;
        value = v;
        return true;
    }

    std::string fixed (double v, int places)
    {
        std::ostringstream out;
        out.imbue (std::locale::classic());
        out << std::fixed << std::setprecision (places) << v;
        return out.str();
    }

    std::string significant (double v)
    {
        std::ostringstream out;
        out.imbue (std::locale::classic());
        out << std::setprecision (9) << v;
        return out.str();
    }
}

//==============================================================================
const std::vector<Field>& table()
{
    static const std::vector<Field> list = withRack ({
        // since 1.0
        choice ("bendMode",      &E::bendMode, 3),
        number ("bendRange",     &E::bendRangeSemis, 0.1, 96.0),
        choice ("dynamics",      &E::dynamics, 3),
        choice ("response",      &E::response, 4),   // 2.3: 3 = "Ganz sicher"
        inProfile (whole  ("lowestNote",    &E::lowestNote, kAbsLowestNote, 60)),
        inProfile (number ("gainDb",        &E::inputGainDb, -12.0, 36.0)),
        inProfile (number ("gateDb",        &E::gateDb, -70.0, -20.0)),
        whole  ("fixedVelocity", &E::fixedVelocity, 1, 127),
        number ("a4Hz",          &E::a4Hz, 430.0, 450.0),
        whole  ("midiChannel",   &E::midiChannel, 1, 16),
        // since 1.3
        number ("vibratoSmoothing", &E::vibratoSmoothing, 0.0, 1.0),
        flag   ("keyFilter",     &E::keyFilter),
        whole  ("keyRoot",       &E::keyRoot, 0, 11),
        whole  ("scaleMode",     &E::scaleMode, 0, scale::kScaleCount - 1),
        flag   ("pentatonic",    &E::pentatonic),
        flag   ("pentaSustain",  &E::pentaSustain),
        flag   ("triad",         &E::triad),
        whole  ("triadChannel",  &E::triadChannel, 1, 16),
        // since 1.4
        inProfile (number ("gateOffDb",     &E::gateOffDb, -90.0, -20.0)),
        inProfile (flag   ("octaveAttackGuard",  &E::octaveAttackGuard)),
        inProfile (number ("octaveAttackMs",     &E::octaveAttackMs, 0.0, 60.0)),
        inProfile (flag   ("octaveSustainGuard", &E::octaveSustainGuard)),
        inProfile (number ("octaveSustainMs",    &E::octaveSustainMs, 0.0, 100.0)),
        choice ("articulation",  &E::articulation, 3),
        choice ("dynamicsTarget", &E::dynamicsTarget, 4),
        number ("dynamicsSmoothingMs", &E::dynamicsSmoothingMs, 0.0, 150.0),
        whole  ("voicing",       &E::voicing, 0, scale::kVoicingCount - 1),
        choice ("harmonyMode",   &E::harmonyMode, 2),
        flag   ("mpe",           &E::mpe),
        // since 1.5
        inProfile (flag   ("jumpGuard",     &E::jumpGuard)),
        inProfile (whole  ("jumpIntervalSemis", &E::jumpIntervalSemis, 5, 24)),
        inProfile (number ("jumpWindowMs",  &E::jumpWindowMs, 10.0, 200.0)),
        inProfile (number ("jumpLockMs",    &E::jumpLockMs, 20.0, 150.0)),
        inProfile (number ("bridgeMs",      &E::bridgeMs, 0.0, 200.0)),
        number ("harmonyOffset", &E::harmonyOffset, -0.5, 0.0),
        flag   ("audioHarmony",  &E::audioHarmony),
        number ("vibratoCoupling", &E::vibratoCoupling, 0.0, 1.0),
        number ("stereoSpread",  &E::stereoSpread, 0.0, 1.0),
        number ("harmonyGainDb", &E::harmonyGainDb, -60.0, 6.0),
        inWiring (flag ("dryKill", &E::dryKill)),
        // since 2.0 (1.5 wrote "bodyKeep", "humanize" and "hiCutHz", now the two
        // curves and "ensemble"; the old keys stay in the file for 1.5)
        flag   ("dropVoicing",   &E::dropVoicing),
        number ("ensemble",      &E::ensemble, 0.0, 1.0),
        flag   ("voicingEdited", &E::voicingEdited),
        // since 2.1 (unknown to 2.0, which keeps the fixed key and its own filters)
        choice ("harmonySource", &E::harmonySource, 3),   // 2.4: 2 = Auto-Scale (2.3 reads it as 1, Externe Chords)
        choice ("chordMode",     &E::chordMode, 4),
        flag   ("pentaFilter",   &E::pentaFilter),
        number ("hybridLockMs",  &E::hybridLockMs, 150.0, 1000.0),
        // since 2.2 (unknown to 2.1; missing in older files: the defaults, i.e. as before)
        flag   ("rootInHarmony", &E::rootInHarmony),
        flag   ("glissLock",     &E::glissLock),
        number ("harmonyTrimDb", &E::harmonyTrimDb, -24.0, 12.0),
        flag   ("midiMain",      &E::midiMain),      // 2.2: MIDI outputs
        flag   ("midiHarmony",   &E::midiHarmony),
        // since 2.3
        inProfile (flag ("bleedSuppression", &E::bleedSuppression)),   // 2.3: "Leersaiten-D\xc3\xa4mpfung", Geigen-Preset
        number ("harmonyPitchSmoothing", &E::harmonyPitchSmoothing, 0.0, 1.0),  // 2.3: Tonhöhen-Glättung (missing: 0, as 2.2)
        // since 2.4: the open-string suppression's options, Geigen-Preset like the switch (missing: the defaults)
        inProfile (number ("bleedStrength",  &E::bleedStrength, 0.0, 1.0)),
        inProfile (number ("bleedWindowMs",  &E::bleedWindowMs, 100.0, 2500.0)),
        inProfile (whole  ("bleedRetrigger", &E::bleedRetrigger, 0, 2)),
        // since 2.4 (S): Auto-Scale, per Sound-Preset (missing: the defaults); "Lock Scale" is not stored
        number ("autoScaleConfidence", &E::autoScaleConfidence, 0.3, 0.95),
        whole  ("autoScaleNotes", &E::autoScaleNotes, 8, 16),
        // since 2.4 (missing in older files: the defaults of Types.h)
        number ("piezoTame",     &E::piezoTame, 0.0, 1.0),       // 2.4: "Piezo Harshness Tame", Sound-Preset
        number ("lowPresenceDb", &E::lowPresenceDb, 0.0, 6.0),   // 2.4: "Low-String Presence", Sound-Preset
        // since 2.6: button mode and wet-only filter
        flag   ("freezeStepMode", &E::freezeStepMode),
        flag   ("artifactGate", &E::artifactGate),
        flag   ("artifactRumble", &E::artifactRumble),
        number ("artifactStrength", &E::artifactStrength, 0.0, 1.0),
        number ("artifactThreshold", &E::artifactThreshold, 0.0, 1.0),
        // since 2.6: Hall and Crazy-Grains, Sound-Preset
        flag   ("hallEnabled",    &E::hallEnabled),
        number ("hallDecaySec",   &E::hallDecaySec, 0.5, 8.0),
        number ("hallMix",        &E::hallMix, 0.0, 1.0),
        number ("hallPreDelayMs", &E::hallPreDelayMs, 0.0, 100.0),
        number ("hallHighCutHz",  &E::hallHighCutHz, 1000.0, 16000.0),
        number ("hallDiffusion",  &E::hallDiffusion, 0.0, 1.0),
        number ("hallLowCutHz",   &E::hallLowCutHz, 100.0, 300.0),
        number ("hallDucking",    &E::hallDucking, 0.0, 1.0),
        flag   ("crazyGrains",    &E::crazyGrains),
        whole  ("grainMode",      &E::grainMode, 0, 4),
        number ("grainTimeMs",    &E::grainTimeMs, 15.0, 500.0),
        number ("grainRepeat",    &E::grainRepeat, 0.0, 1.0),
        number ("grainMix",       &E::grainMix, 0.0, 1.0),
        number ("grainSpace",     &E::grainSpace, 0.0, 1.0),
        number ("grainActivity",  &E::grainActivity, 0.0, 1.0),
        flag   ("grainOctaves",   &E::grainOctaves),
        flag   ("mpeLower",      &E::mpeLower),                   // 2.6: per-note allocation for melody and harmony
        flag   ("mpeTimbre",     &E::mpeTimbre),                  // 2.6: optional Y axis of the Lower Zone
        // 2.7: routing, grain ducking and the Step window belong to the sound
        flag   ("fxAudioSolo",      &E::fxAudioSolo),
        flag   ("fxAudioHarmony",   &E::fxAudioHarmony),
        flag   ("fxMidiSolo",       &E::fxMidiSolo),
        flag   ("fxMidiHarmony",    &E::fxMidiHarmony),
        number ("grainDucking",     &E::grainDucking, 0.0, 1.0),
        number ("freezeGraceMs",    &E::freezeGraceMs, 0.0, 300.0),
        flag   ("freezeSoloStepMode", &E::freezeSoloStepMode),
        number ("freezeSoloGraceMs", &E::freezeSoloGraceMs, 0.0, 300.0),
        // 2.6: Smart Voicing
        flag   ("smartVoicing",     &E::smartVoicing),
        choice ("smartChord",       &E::smartChord, static_cast<int> (SmartChord::Count)),
        // 0 and 1 still mean root and top, matching the original boolean.
        choice ("smartMelodyTop",   &E::smartRole, static_cast<int> (SmartRole::Count)),
        flag   ("smartLeading",     &E::smartLeading),
        flag   ("smartDrop2",       &E::smartDrop2),
        flag   ("smartDynamics",    &E::smartDynamics),
        number ("smartThresholdDb", &E::smartThresholdDb, -60.0, 0.0),
        flag   ("smartSus2",        &E::smartSus2),
        flag   ("smartSus4",        &E::smartSus4),
        flag   ("smartSeventh",     &E::smartSeventh),
        flag   ("smartNinth",       &E::smartNinth),
        flag   ("smartAdd9",        &E::smartAdd9),
        whole  ("smartColour",      &E::smartColour, 0, 100),
        whole  ("smartLow",         &E::smartLow, 0, 127),
        whole  ("smartHigh",        &E::smartHigh, 0, 127),
        flag   ("smartBass",        &E::smartBass),
        // 3.0: the monitor explicitly chosen for the preset, the fixed
        // Audio Harmonizer and the ten independently mixable voices.
        flag   ("audioSolo",        &E::audioSolo),
        flag   ("soloExplicit",     &E::soloExplicit),
        flag   ("slot1AS",          &E::slot1AS),
        flag   ("slot1AH",          &E::slot1AH),
        flag   ("harmonizerB",      &E::harmonizerB),
        number ("slot1Mix",         &E::slot1Mix, 0, 1),
        companion ("voiceGainDb1", &E::voiceGainDb, 0, -60, 6),
        companion ("voicePan1", &E::voicePan, 0, -1, 1),
        companion ("voiceMute1", &E::voiceMute, 0, 0, 1),
        companion ("voiceGainDb2", &E::voiceGainDb, 1, -60, 6),
        companion ("voicePan2", &E::voicePan, 1, -1, 1),
        companion ("voiceMute2", &E::voiceMute, 1, 0, 1),
        companion ("voiceGainDb3", &E::voiceGainDb, 2, -60, 6),
        companion ("voicePan3", &E::voicePan, 2, -1, 1),
        companion ("voiceMute3", &E::voiceMute, 2, 0, 1),
        companion ("voiceGainDb4", &E::voiceGainDb, 3, -60, 6),
        companion ("voicePan4", &E::voicePan, 3, -1, 1),
        companion ("voiceMute4", &E::voiceMute, 3, 0, 1),
        companion ("voiceGainDb5", &E::voiceGainDb, 4, -60, 6),
        companion ("voicePan5", &E::voicePan, 4, -1, 1),
        companion ("voiceMute5", &E::voiceMute, 4, 0, 1),
        companion ("voiceGainDb6", &E::voiceGainDb, 5, -60, 6),
        companion ("voicePan6", &E::voicePan, 5, -1, 1),
        companion ("voiceMute6", &E::voiceMute, 5, 0, 1),
        companion ("voiceGainDb7", &E::voiceGainDb, 6, -60, 6),
        companion ("voicePan7", &E::voicePan, 6, -1, 1),
        companion ("voiceMute7", &E::voiceMute, 6, 0, 1),
        companion ("voiceGainDb8", &E::voiceGainDb, 7, -60, 6),
        companion ("voicePan8", &E::voicePan, 7, -1, 1),
        companion ("voiceMute8", &E::voiceMute, 7, 0, 1),
        companion ("voiceGainDb9", &E::voiceGainDb, 8, -60, 6),
        companion ("voicePan9", &E::voicePan, 8, -1, 1),
        companion ("voiceMute9", &E::voiceMute, 8, 0, 1),
        companion ("voiceGainDb10", &E::voiceGainDb, 9, -60, 6),
        companion ("voicePan10", &E::voicePan, 9, -1, 1),
        companion ("voiceMute10", &E::voiceMute, 9, 0, 1),
        flag ("preHighPass", &E::preHighPass),
        flag ("preLowPass", &E::preLowPass),
        flag ("preNotch", &E::preNotch),
        number ("preHighHz", &E::preHighHz, 20, 200),
        number ("preLowHz", &E::preLowHz, 1500, 18000),
        number ("preNotchHz", &E::preNotchHz, 40, 120),
        number ("preNotchQ", &E::preNotchQ, 2, 40),
        flag   ("slot1Enabled", &E::slot1Enabled),
        flag   ("splitChordChannels", &E::splitChordChannels),
        flag   ("audioChordsWithSolo", &E::audioChordsWithSolo),
        number ("audioChordsOffset", &E::audioChordsOffset, -0.5, 0),
        flag   ("formantEnabled", &E::formantEnabled),
        flag   ("hiCutEnabled", &E::hiCutEnabled),
        flag   ("levelCurveEnabled", &E::levelCurveEnabled),
    });
    return list;
}

const Field* find (const std::string& key)
{
    for (const Field& f : table())
        if (key == f.key)
            return &f;
    return nullptr;
}

std::vector<std::string> keysOf (Field::Scope scope)
{
    std::vector<std::string> keys;
    for (const Field& f : table())
        if (f.scope == scope)
            keys.emplace_back (f.key);
    return keys;
}

const std::vector<CurveField>& curves()
{
    static const std::vector<CurveField> list = {
        { kFormantCurve, &E::formantCurve, curve::kFormantLow, curve::kFormantHigh, &curve::defaultFormant },
        { kHiCutCurve,   &E::hiCutCurve,   curve::kHiCutLowHz, curve::kHiCutHighHz, &curve::defaultHiCut },
        { kHarmonyLevelCurve, &E::harmonyLevelCurve, curve::kLevelLowDb, curve::kLevelHighDb, &curve::defaultLevel, true }   // 2.2: profile
    };
    return list;
}

//==============================================================================
std::vector<int> voiceList (uint64_t mask)
{
    std::vector<int> list;
    for (int i = 0; i < 49; ++i)
        if ((mask >> i) & 1ull)
            list.push_back (i - 24);
    return list;
}

uint64_t voiceMask (const std::vector<int>& semitones)
{
    uint64_t mask = 0;
    for (int s : semitones)
        if (s >= -24 && s <= 24)
            mask |= 1ull << (s + 24);
    return scale::cleanFreeMask (mask);
}

std::string voicesText (uint64_t mask)
{
    std::string text;
    for (int s : voiceList (mask))
        text += (text.empty() ? "" : " ") + std::to_string (s);
    return text;
}

uint64_t voicesFromText (const std::string& text)
{
    std::vector<int> semitones;
    for (const auto& token : tokens (text))
    {
        int s = 0;
        if (parse (token, s))
            semitones.push_back (s);
    }
    return voiceMask (semitones);
}

std::string curveText (const Curve& c)
{
    std::string text;
    for (int i = 0; i < c.count; ++i)
        text += (i == 0 ? "" : " ") + fixed (c.x[i], 2) + ":" + fixed (c.y[i], 4);
    return text;
}

Curve curveFromText (const std::string& text, const CurveField& f)
{
    Curve c;
    for (const auto& token : tokens (text))
    {
        const auto colon = token.find (':');
        float x = 0.0f, y = 0.0f;
        if (c.count >= Curve::kMaxPoints || colon == std::string::npos
            || ! parse (token.substr (0, colon), x) || ! parse (token.substr (colon + 1), y))
            continue;
        c.x[c.count] = x;
        c.y[c.count] = y;
        ++c.count;
    }
    return curve::sanitised (c, f.low, f.high, f.fallback());
}

//==============================================================================
void tidy (Settings& e)
{
    if (e.smartLow > e.smartHigh)
        std::swap (e.smartLow, e.smartHigh);
    // A 2.6 sound selected a single extension. It is now one permission.
    e.smartSus2    |= e.smartChord == SmartChord::Sus2;
    e.smartSus4    |= e.smartChord == SmartChord::Sus4;
    e.smartSeventh |= e.smartChord == SmartChord::Seventh;
    e.smartNinth   |= e.smartChord == SmartChord::Ninth;
    e.smartAdd9    |= e.smartChord == SmartChord::Add9;
    if (e.smartChord != SmartChord::Power)
        e.smartChord = SmartChord::Triad;
    e.voicing = scale::clampVoicing (e.voicing);
    e.freeVoicing = scale::cleanFreeMask (e.freeVoicing);
    // Edited voices without the flag (or data from before 2.0): the preset's own.
    e.voicingVoices = e.voicingEdited ? scale::cleanFreeMask (e.voicingVoices) : scale::presetMask (e.voicing);
    for (const auto& f : curves())
        e.*(f.member) = curve::sanitised (e.*(f.member), f.low, f.high, f.fallback());

    e.gateOffDb = std::min (e.gateOffDb, e.gateDb);
    e.highestNote = Settings().highestNote;

    // Until 1.3 "only the pentatonic" was a switch next to the church modes.
    // The pentatonic scales are in the list of scales now.
    if (e.pentatonic)
    {
        e.scaleMode = scale::usesMajorPentatonic (e.scaleMode) ? 10 : 11;
        e.pentatonic = false;
    }
}

void migrateHold (bool writtenBefore21, Settings& e) noexcept
{
    // 2.0 held the last valid note only with a scale of fewer than seven notes.
    if (writtenBefore21 && e.pentaSustain && scale::noteCount (e.scaleMode) >= 7)
        e.pentaSustain = false;
}

//==============================================================================
std::string toText (const Settings& e)
{
    std::string text = "# VioLogic engine settings\n";

    for (const Field& f : table())
    {
        const double v = f.get (e);
        text += f.key;
        text += '=';
        if (f.type == Field::Type::Flag)        text += v >= 0.5 ? "1" : "0";
        else if (f.type == Field::Type::Whole)  text += std::to_string (whole (v));
        else                                    text += significant (v);
        text += '\n';
    }

    text += std::string (kFreeVoicing) + "=" + voicesText (e.freeVoicing) + "\n";
    text += std::string (kVoicingVoices) + "=" + voicesText (e.voicingVoices) + "\n";
    text += std::string (kVoicingVoicesOf) + "=" + std::to_string (e.voicing) + "\n";
    for (const auto& f : curves())
        text += std::string (f.key) + "=" + curveText (e.*(f.member)) + "\n";
    text += std::string (kStringCal) + "=" + stringCalText (e) + "\n";     // 2.4
    text += std::string (kStringTone) + "=" + stringToneText (e) + "\n";
    return text;
}

// 2.4: the calibration's string data
std::string stringCalText (const Settings& e)
{
    std::string text;
    for (int i = 0; i < kMaxStrings; ++i)
        text += (i > 0 ? " " : "") + fixed (e.stringCal[i].openHz, 3) + ":" + fixed (e.stringCal[i].decayMs, 1);
    return text;
}

std::string stringToneText (const Settings& e)
{
    std::string text;
    for (int i = 0; i < kMaxStrings; ++i)
        for (int k = 0; k < tone::kPositions; ++k)
        {
            const tone::Print& p = e.stringTone[i][k];
            if (! p.measured())
                continue;
            if (! text.empty())
                text += ' ';
            text += std::to_string (i) + "/" + std::to_string (k) + ":" + fixed (p.f0Hz, 3) + "," + fixed (p.centroidHz, 3)
                  + "," + fixed (p.hfRatioDb, 3);
            for (float h : p.harmonicDb)
                text += "," + fixed (h, 3);
        }
    return text;
}

bool stringCalFromText (const std::string& value, Settings& into)
{
    bool ok = true;
    const auto list = tokens (value);
    for (size_t i = 0; i < list.size() && i < (size_t) kMaxStrings; ++i)
    {
        const auto colon = list[i].find (':');
        float hz = 0.0f, ms = 0.0f;
        if (colon == std::string::npos || ! parse (list[i].substr (0, colon), hz) || ! parse (list[i].substr (colon + 1), ms)
            || ! std::isfinite (hz) || ! std::isfinite (ms))
        {
            ok = false;
            continue;
        }
        into.stringCal[i].openHz = hz >= 20.0f && hz <= 2000.0f ? hz : 0.0f;
        into.stringCal[i].decayMs = ms >= 10.0f && ms <= 60000.0f ? ms : 0.0f;
    }
    return ok;
}

bool stringToneFromText (const std::string& value, Settings& into)
{
    bool ok = true;
    for (auto& string : into.stringTone)   // the line is the whole set: a print not in it is not measured
        for (auto& p : string)
            p = tone::Print();
    for (const auto& item : tokens (value))
    {
        const auto slash = item.find ('/'), colon = item.find (':');
        int string = -1, position = -1;
        if (slash == std::string::npos || colon == std::string::npos || colon < slash
            || ! parse (item.substr (0, slash), string) || ! parse (item.substr (slash + 1, colon - slash - 1), position)
            || string < 0 || string >= kMaxStrings || position < 0 || position >= tone::kPositions)
        {
            ok = false;
            continue;
        }
        std::vector<float> v;
        std::string rest = item.substr (colon + 1);
        for (size_t start = 0; start <= rest.size();)
        {
            const auto comma = rest.find (',', start);
            const auto part = rest.substr (start, comma == std::string::npos ? std::string::npos : comma - start);
            float f = 0.0f;
            if (! parse (part, f) || ! std::isfinite (f))
                break;
            v.push_back (f);
            if (comma == std::string::npos)
                break;
            start = comma + 1;
        }
        if (v.size() != (size_t) (3 + tone::kHarmonics - 1) || ! (v[0] >= 20.0f && v[0] <= 5000.0f))
        {
            ok = false;
            continue;
        }
        tone::Print p;
        p.f0Hz = v[0];
        p.centroidHz = std::clamp (v[1], 0.0f, 50000.0f);
        p.hfRatioDb = std::clamp (v[2], -100.0f, 100.0f);
        for (int h = 0; h < tone::kHarmonics - 1; ++h)
            p.harmonicDb[h] = std::clamp (v[(size_t) (3 + h)], tone::kFloorDb, 60.0f);
        into.stringTone[string][position] = p;
    }
    return ok;
}

bool fromText (const std::string& text, Settings& into, std::vector<std::string>* unknown)
{
    bool ok = true, hasVoices = false, hasGateOff = false, hasSource = false;
    bool hasSpace = false, hasRouting = false, has31 = false, hasRumble = false;
    int voicesOf = -1;   // missing: the voices belong to no voicing (1.5 knows neither key)

    std::istringstream lines (text);
    std::string line;
    while (std::getline (lines, line))
    {
        line = trim (line);
        if (line.empty() || line[0] == '#')
            continue;

        const auto equals = line.find ('=');
        if (equals == std::string::npos)
        {
            ok = false;
            continue;
        }

        const auto key = trim (line.substr (0, equals));
        const auto value = trim (line.substr (equals + 1));

        if (const Field* f = find (key))
        {
            double v = 0.0;
            if (f->type == Field::Type::Flag && (value == "true" || value == "false"))
                v = value == "true" ? 1.0 : 0.0;
            else if (! parse (value, v) || ! std::isfinite (v))
            {
                ok = false;
                continue;
            }

            // A flag as the settings file reads it: a whole number other than 0 is on.
            f->set (into, f->type == Field::Type::Flag ? (std::abs (v) >= 1.0 ? 1.0 : 0.0) : std::clamp (v, f->low, f->high));
            hasSpace |= key == "grainSpace";
            hasRouting |= key == "fxAudioSolo";
            has31 |= key == "splitChordChannels";
            hasRumble |= key == "artifactRumble";
            hasGateOff = hasGateOff || key == "gateOffDb";
            hasSource = hasSource || key == "harmonySource";
        }
        else if (key == kFreeVoicing)
        {
            into.freeVoicing = voicesFromText (value);
        }
        else if (key == kVoicingVoices)
        {
            into.voicingVoices = voicesFromText (value);
            hasVoices = true;
        }
        else if (key == kVoicingVoicesOf)
        {
            if (! parse (value, voicesOf))
                ok = false;
        }
        else if (key == kStringCal)   // 2.4
        {
            if (! stringCalFromText (value, into))
                ok = false;
        }
        else if (key == kStringTone)
        {
            if (! stringToneFromText (value, into))
                ok = false;
        }
        else
        {
            const auto curve = std::find_if (curves().begin(), curves().end(), [&key] (const CurveField& c) { return key == c.key; });
            if (curve != curves().end())
                into.*(curve->member) = curveFromText (value, *curve);
            else if (unknown != nullptr)
                unknown->push_back (key);
        }
    }

    // The rules of the settings file for data of older versions (app/SettingsFields.cpp, load()).
    if (hasRumble && ! has31 && ! into.artifactGate)
        into.artifactRumble = false;
    if (hasSpace && ! hasRouting)
        into.grainSpace *= 0.30f;   // 2.6 full send is now the lower 30% of Space
    if (! hasVoices)
        into.voicingEdited = false;
    if (into.voicingEdited && voicesOf != into.voicing)
        into.voicingEdited = false;
    if (! hasGateOff)
        into.gateOffDb = into.gateDb - 6.0f;   // until 1.3 a note ended 6 dB below the one threshold there was

    tidy (into);
    migrateHold (! hasSource, into);
    return ok;
}

} // namespace settingsfile

//==============================================================================
void keepOnPresetLoad (Settings& loaded, const Settings& live)
{
    for (const auto& f : settingsfile::table())
        if (f.scope != settingsfile::Field::Scope::preset)
            f.set (loaded, f.get (live));

    // 2.2: the profile's curve (the harmony level per string) stays as well
    for (const auto& c : settingsfile::curves())
        if (c.inProfile)
            loaded.*(c.member) = live.*(c.member);

    // 2.4: what the calibration measured per string belongs to the Geigen-Preset
    for (int i = 0; i < kMaxStrings; ++i)
    {
        loaded.stringCal[i] = live.stringCal[i];
        for (int k = 0; k < tone::kPositions; ++k)
            loaded.stringTone[i][k] = live.stringTone[i][k];
    }
}

} // namespace vm
