// ViolinMIDI core - chords from a keyboard (see Chord.h).
#include "Chord.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace vm
{
namespace chord
{

namespace
{
    using S = ScaleType;

    template <typename... T>
    constexpr uint16_t iv (T... intervals) noexcept
    {
        return static_cast<uint16_t> ((0u | ... | (1u << intervals)));
    }

    constexpr uint16_t kAll = 0x0FFF;

    inline uint16_t andNot (uint16_t a, uint16_t b) noexcept
    {
        return static_cast<uint16_t> (a & ~b & kAll);
    }

    inline bool has (uint16_t mask, int pitchClass) noexcept
    {
        return (mask & pcBit (pitchClass)) != 0;
    }

    // The table of 4.1. Symbols in UTF-8: flat U+266D, sharp U+266F, degree U+00B0.
    constexpr QualityInfo kQualities[kQualityCount] = {
        { "",                         iv (0, 4, 7),     iv (7), iv (2, 6, 9),          true,  true,
          { S::Ionian, S::Mixolydian, S::Lydian, S::Mixolydian13, S::PhrygianDominant, S::LydianDominant }, 6, 1 },
        { "m",                        iv (0, 3, 7),     iv (7), iv (2, 5, 9),          false, false,
          { S::Aeolian, S::Dorian, S::Phrygian, S::MelodicMinor, S::HarmonicMinor }, 5, 1 },
        { "7",                        iv (0, 4, 7, 10), iv (7), iv (1, 2, 3, 6, 8, 9), true,  true,
          { S::Mixolydian, S::Mixolydian13, S::PhrygianDominant, S::LydianDominant, S::Altered }, 5, 1 },
        { "m7",                       iv (0, 3, 7, 10), iv (7), iv (2, 5, 9),          false, false,
          { S::Dorian, S::Aeolian, S::Phrygian }, 3, 1 },
        { "maj7",                     iv (0, 4, 7, 11), iv (7), iv (2, 6, 9),          false, false,
          { S::Ionian, S::Lydian }, 2, 1 },
        { "sus4",                     iv (0, 5, 7),     0,      iv (2, 9),             true,  false,
          { S::Mixolydian, S::Ionian, S::Dorian, S::Aeolian, S::Phrygian }, 5, 1 },
        { "sus2",                     iv (0, 2, 7),     0,      iv (5, 9),             true,  false,
          { S::Ionian, S::Mixolydian, S::Dorian, S::Aeolian, S::Lydian }, 5, 1 },
        { "5",                        iv (0, 7),        0,      iv (2, 5),             true,  false,
          { S::Ionian, S::Mixolydian, S::Dorian, S::Aeolian, S::Phrygian, S::Lydian }, 6, 1 },
        { "\xc2\xb0",                 iv (0, 3, 6),     0,      iv (2, 5, 8),          true,  false,
          { S::AlteredDim, S::Locrian, S::Locrian6, S::Locrian2 }, 4, 1 },
        { "+",                        iv (0, 4, 8),     0,      iv (2, 6),             true,  true,
          { S::Ionian5, S::LydianAug }, 2, 3 },
        { "m7\xe2\x99\xad" "5",       iv (0, 3, 6, 10), 0,      iv (2, 5, 8),          false, false,
          { S::Locrian, S::Locrian2 }, 2, 1 },
        { "\xc2\xb0" "7",             iv (0, 3, 6, 9),  0,      iv (2, 5, 8, 11),      true,  false,
          { S::AlteredDim, S::Locrian6 }, 2, 4 },
        { "6",                        iv (0, 4, 7, 9),  iv (7), iv (2, 6),             false, false,
          { S::Ionian, S::Mixolydian, S::Lydian }, 3, 1 },
        { "m6",                       iv (0, 3, 7, 9),  iv (7), iv (2, 5),             false, false,
          { S::Dorian, S::MelodicMinor }, 2, 1 },
        { "m(maj7)",                  iv (0, 3, 7, 11), iv (7), iv (2, 5, 9),          false, false,
          { S::MelodicMinor, S::HarmonicMinor }, 2, 1 },
        { "7sus4",                    iv (0, 5, 7, 10), iv (7), iv (2, 9),             true,  true,
          { S::Mixolydian, S::Dorian, S::Aeolian, S::Phrygian }, 4, 1 },
        { "7\xe2\x99\xaf" "5",        iv (0, 4, 8, 10), 0,      iv (1, 2, 3, 6),       true,  true,
          { S::Mixolydian13, S::PhrygianDominant, S::Altered }, 3, 1 },
        { "maj7\xe2\x99\xaf" "5",     iv (0, 4, 8, 11), 0,      iv (2, 6),             false, false,
          { S::LydianAug, S::Ionian5 }, 2, 1 },
    };

    // The 21 chord scales: steps and German names (natural sign U+266E, umlauts in UTF-8).
    constexpr ScaleInfo kScaleInfos[kScaleTypeCount] = {
        { { 0, 2, 4, 5, 7, 9, 11 }, "Ionisch" },
        { { 0, 2, 3, 5, 7, 9, 10 }, "Dorisch" },
        { { 0, 1, 3, 5, 7, 8, 10 }, "Phrygisch" },
        { { 0, 2, 4, 6, 7, 9, 11 }, "Lydisch" },
        { { 0, 2, 4, 5, 7, 9, 10 }, "Mixolydisch" },
        { { 0, 2, 3, 5, 7, 8, 10 }, "\xc3\x84olisch" },
        { { 0, 1, 3, 5, 6, 8, 10 }, "Lokrisch" },
        { { 0, 2, 3, 5, 7, 8, 11 }, "Harmonisch Moll" },
        { { 0, 1, 3, 5, 6, 9, 10 }, "Lokrisch \xe2\x99\xae" "6" },
        { { 0, 2, 4, 5, 8, 9, 11 }, "Ionisch \xe2\x99\xaf" "5" },
        { { 0, 2, 3, 6, 7, 9, 10 }, "Dorisch \xe2\x99\xaf" "4" },
        { { 0, 1, 4, 5, 7, 8, 10 }, "Phrygisch Dominant" },
        { { 0, 3, 4, 6, 7, 9, 11 }, "Lydisch \xe2\x99\xaf" "2" },
        { { 0, 1, 3, 4, 6, 8, 9 },  "Alteriert \xe2\x99\xad\xe2\x99\xad" "7" },
        { { 0, 2, 3, 5, 7, 9, 11 }, "Melodisch Moll" },
        { { 0, 1, 3, 5, 7, 9, 10 }, "Dorisch \xe2\x99\xad" "2" },
        { { 0, 2, 4, 6, 8, 9, 11 }, "Lydisch \xc3\xbc" "berm\xc3\xa4\xc3\x9fig" },
        { { 0, 2, 4, 6, 7, 9, 10 }, "Lydisch Dominant" },
        { { 0, 2, 4, 5, 7, 8, 10 }, "Mixolydisch \xe2\x99\xad" "13" },
        { { 0, 2, 3, 5, 6, 8, 10 }, "Lokrisch \xe2\x99\xae" "2" },
        { { 0, 1, 3, 4, 6, 8, 10 }, "Alteriert" },
    };

    // Recognition scores (4.2) in units of 0.05, so that ties and thresholds are exact.
    constexpr int kUnitsPerPoint = 20;
    constexpr int kRootUnits = 60, kToneUnits = 40, kMissUnits = 40, kMissOptUnits = 10;
    constexpr int kTensionUnits = 10, kForeignUnits = 50, kBassUnits = 20, kDiatonicUnits = 10;
    constexpr int kSameUnits = 12;   // + rank: -1 per index of the quality

    constexpr int kMajorSteps[7] = { 0, 2, 4, 5, 7, 9, 11 };

    // Key context (4.4).
    constexpr float kFitTonic = 1.5f, kFitDominant = 1.25f, kFitInside = 1.0f;
    constexpr float kFitSecondaryVi = 1.0f, kFitSecondary = 0.5f, kFitLeading = 0.5f;
    constexpr float kOutWeak = 0.25f, kOutStrong = 0.5f;

    // Chord scales (4.3): Mixolydisch b13 and Phrygisch Dominant are for dominants of minor chords.
    constexpr int kMinorDominantPenalty = 2;

    // Pentatonic (4.5): fill order, in semitones above the chord root.
    constexpr int kFillMinor[7] = { 5, 10, 11, 2, 1, 9, 8 };
    constexpr int kFillOther[8] = { 2, 1, 9, 8, 5, 6, 10, 11 };

    // Voices (4.6): how far a voice is moved to the nearest fitting note.
    constexpr int kSnapReach = 6;

    const QualityInfo& infoFor (Quality q) noexcept
    {
        const int i = static_cast<int> (q);
        return kQualities[i >= 0 && i < kQualityCount ? i : 0];
    }

    bool isTonicQuality (Quality q) noexcept
    {
        return q == Quality::Major || q == Quality::Maj7 || q == Quality::Maj6 || q == Quality::Power
            || q == Quality::Sus2 || q == Quality::Sus4;
    }

    bool isDominantQuality (Quality q) noexcept
    {
        return q == Quality::Major || q == Quality::Dom7 || q == Quality::Dom7Sus4 || q == Quality::Sus4;
    }

    bool minorTriadIn (uint16_t collectionMask, int root) noexcept
    {
        return has (collectionMask, root) && has (collectionMask, root + 3) && has (collectionMask, root + 7);
    }

    uint16_t stepsMask (const int8_t (&steps)[7], int root) noexcept
    {
        uint16_t m = 0;
        for (int s : steps)
            m = static_cast<uint16_t> (m | pcBit (root + s));
        return m;
    }

    void copySteps (int8_t (&to)[7], const int8_t (&from)[7]) noexcept
    {
        for (int i = 0; i < 7; ++i)
            to[i] = from[i];
    }

    ScaleType typeOfParent (int parent) noexcept
    {
        // scale::kScales parents: the seven church modes, harmonic minor, melodic minor, Phrygian dominant
        if (parent >= 0 && parent <= 6)
            return static_cast<ScaleType> (parent);
        if (parent == 7)
            return ScaleType::HarmonicMinor;
        if (parent == 8)
            return ScaleType::MelodicMinor;
        if (parent == 9)
            return ScaleType::PhrygianDominant;
        return ScaleType::Ionian;
    }

    const char* const kSharpNames[12] = { "C", "C\xe2\x99\xaf", "D", "D\xe2\x99\xaf", "E", "F",
                                          "F\xe2\x99\xaf", "G", "G\xe2\x99\xaf", "A", "A\xe2\x99\xaf", "B" };
    const char* const kFlatNames[12]  = { "C", "D\xe2\x99\xad", "D", "E\xe2\x99\xad", "E", "F",
                                          "G\xe2\x99\xad", "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B" };

    const char* pcName (int pitchClass, bool flats) noexcept
    {
        return (flats ? kFlatNames : kSharpNames)[scale::pitchClass (pitchClass)];
    }
}

//==============================================================================
const QualityInfo& qualityInfo (Quality q) noexcept
{
    return infoFor (q);
}

const ScaleInfo& scaleInfo (ScaleType t) noexcept
{
    const int i = static_cast<int> (t);
    return kScaleInfos[i >= 0 && i < kScaleTypeCount ? i : 0];
}

uint16_t scaleMask (ScaleType t, int root) noexcept
{
    return stepsMask (scaleInfo (t).steps, root);
}

uint16_t transpose (uint16_t mask, int semitones) noexcept
{
    const unsigned m = mask & kAll;
    const int s = scale::pitchClass (semitones);
    if (s == 0)
        return static_cast<uint16_t> (m);
    return static_cast<uint16_t> (((m << s) | (m >> (12 - s))) & kAll);
}

int count (uint16_t mask) noexcept
{
    int n = 0;
    for (unsigned m = mask & kAll; m != 0; m &= m - 1)
        ++n;
    return n;
}

//==============================================================================
Chord recognise (uint16_t pitchClasses, int bassPitchClass, uint16_t context, const Chord& current) noexcept
{
    const uint16_t pcs = static_cast<uint16_t> (pitchClasses & kAll);
    const int bass = bassPitchClass >= 0 ? scale::pitchClass (bassPitchClass) : -1;

    Chord result;
    result.bass = static_cast<int8_t> (bass);
    result.played = pcs;

    const int notes = count (pcs);
    if (notes == 0)
        return result;

    int bestUnits = INT_MIN, bestRoot = -1, bestQuality = 0;
    const int start = bass >= 0 ? bass : 0;

    for (int i = 0; i < 12; ++i)
    {
        const int r = (start + i) % 12;
        if (! has (pcs, r))
            continue;   // no rootless chords

        for (int qi = 0; qi < kQualityCount; ++qi)
        {
            const QualityInfo& q = kQualities[qi];
            const uint16_t tones = transpose (q.tones, r);
            const uint16_t optional = transpose (q.optional, r);
            const uint16_t tensions = transpose (q.tensions, r);

            int units = kRootUnits;
            for (int t = 1; t < 12; ++t)
            {
                if (! has (tones, r + t))
                    continue;
                if (has (pcs, r + t))
                    units += kToneUnits;
                else
                    units -= has (optional, r + t) ? kMissOptUnits : kMissUnits;
            }

            const uint16_t extra = andNot (pcs, tones);
            units -= kTensionUnits * count (static_cast<uint16_t> (extra & tensions))
                   + kForeignUnits * count (andNot (extra, tensions));

            if (r == bass)
                units += kBassUnits;
            if (context != 0 && andNot (tones, context) == 0)
                units += kDiatonicUnits;
            if (current.valid() && current.root == r && current.quality == static_cast<Quality> (qi))
                units += kSameUnits;
            units -= qi;

            if (units > bestUnits)
            {
                bestUnits = units;
                bestRoot = r;
                bestQuality = qi;
            }
        }
    }

    result.score = static_cast<float> (bestUnits) / static_cast<float> (kUnitsPerPoint);
    const float threshold = notes >= 3 ? kMinScore : kMinScoreDyad;
    if (bestRoot < 0 || bestUnits < static_cast<int> (std::lround (threshold * static_cast<float> (kUnitsPerPoint))))
        return result;

    result.root = static_cast<int8_t> (bestRoot);
    result.quality = static_cast<Quality> (bestQuality);
    result.tones = transpose (kQualities[bestQuality].tones, bestRoot);
    return result;
}

//==============================================================================
uint16_t collection (int tonic) noexcept
{
    uint16_t m = 0;
    for (int s : kMajorSteps)
        m = static_cast<uint16_t> (m | pcBit (tonic + s));
    return m;
}

int homeCollection (int keyRoot, int scaleMode) noexcept
{
    const int parent = scale::kScales[scale::clampMode (scaleMode)].parent;
    int offset = 0;
    if (parent >= 0 && parent <= 6)
        offset = kMajorSteps[parent];
    else if (parent == 7 || parent == 8)
        offset = kMajorSteps[5];        // harmonic and melodic minor: as Aeolian
    else if (parent == 9)
        offset = 9 - 5;                 // Phrygian dominant: the harmonic minor a fifth below
    return scale::pitchClass (keyRoot - offset);
}

float contextFit (const Chord& c, int tonic) noexcept
{
    if (! c.valid())
        return 0.0f;

    const QualityInfo& q = infoFor (c.quality);
    const uint16_t coll = collection (tonic);
    const uint16_t tones = c.tones != 0 ? c.tones : transpose (q.tones, c.root);
    const int degree = scale::pitchClass (c.root - tonic);

    if (andNot (tones, coll) == 0)
    {
        if (degree == 0 && isTonicQuality (c.quality))
            return kFitTonic;
        if (degree == 7 && isDominantQuality (c.quality))
            return kFitDominant;
        return kFitInside;
    }

    if (q.dominantType)
    {
        const int target = c.root + 5;   // the chord a dominant resolves to
        if (has (coll, target) && has (coll, target + 7))
            return scale::pitchClass (target - tonic) == 9 ? kFitSecondaryVi : kFitSecondary;
    }

    if (c.quality == Quality::Dim || c.quality == Quality::Dim7)
    {
        const int target = c.root + 1;   // a leading-tone chord
        if (has (coll, target) && has (coll, target + 7))
            return kFitLeading;
    }

    return -(q.weak ? kOutWeak : kOutStrong) * static_cast<float> (count (andNot (tones, coll)));
}

void KeyContext::seed (int home) noexcept
{
    for (float& s : scores)
        s = 0.0f;
    key = scale::pitchClass (home);
    scores[key] = kSeedScore;
}

bool KeyContext::update (const Chord& c) noexcept
{
    if (! c.valid())
        return false;

    for (int t = 0; t < 12; ++t)
        scores[t] = kDecay * scores[t] + contextFit (c, t);

    int best = key;   // a tie keeps the key in force
    for (int t = 0; t < 12; ++t)
        if (scores[t] > scores[best])
            best = t;

    if (best != key && scores[best] >= scores[key] + kSwitchMargin)
    {
        key = best;
        return true;
    }
    return false;
}

//==============================================================================
uint16_t pentatonic (const Chord& c, const int8_t (&steps)[7], int scaleRoot) noexcept
{
    const uint16_t inScale = stepsMask (steps, scaleRoot);
    if (! c.valid())
        return inScale;

    const QualityInfo& q = infoFor (c.quality);
    const int root = c.root;
    uint16_t set = 0;

    if (c.quality == Quality::Dim7)
    {
        set = transpose (q.tones, root);
    }
    else
    {
        // root, third (or the sus note) and fifth: the first three of these tones of the chord
        int taken = 0;
        for (int t = 0; t < 12 && taken < 3; ++t)
        {
            const bool core = t == 0 || t == 2 || t == 3 || t == 4 || t == 5 || t == 6 || t == 7 || t == 8;
            if (core && has (q.tones, t))
            {
                set = static_cast<uint16_t> (set | pcBit (root + t));
                ++taken;
            }
        }

        if (c.quality == Quality::Power)
            for (int t : { 4, 3 })
                if (has (inScale, root + t))
                {
                    set = static_cast<uint16_t> (set | pcBit (root + t));
                    break;
                }
    }

    const bool minorThird = has (q.tones, 3);
    const int* order = minorThird ? kFillMinor : kFillOther;
    const int orderCount = minorThird ? 7 : 8;

    for (int i = 0; i < orderCount && count (set) < 5; ++i)
    {
        const int p = root + order[i];
        if (! has (inScale, p) || has (set, p))
            continue;
        if (has (set, p - 1) || has (set, p + 1))
            continue;   // no semitone against what is already there
        set = static_cast<uint16_t> (set | pcBit (p));
    }
    return set;
}

Context scaleFor (const Chord& c, int keyTonic) noexcept
{
    if (! c.valid())
        return keyOnly (keyTonic);

    const QualityInfo& q = infoFor (c.quality);
    const uint16_t ctxMask = collection (keyTonic);
    const uint16_t tones = c.tones != 0 ? c.tones : transpose (q.tones, c.root);
    const uint16_t need = static_cast<uint16_t> (tones | (c.played & transpose (q.tensions, c.root)));
    const int step = q.rotations > 1 ? 12 / q.rotations : 12;

    bool found = false;
    int bestCost = INT_MAX, bestRoot = c.root;
    ScaleType bestType = q.candidateCount > 0 ? q.candidates[0] : ScaleType::Ionian;

    // Pass 1: every held note of the chord fits; pass 2: the chord tones fit.
    for (const uint16_t wanted : { need, tones })
    {
        for (int rot = 0; rot < std::max (1, q.rotations); ++rot)
        {
            const int r = scale::pitchClass (c.root + rot * step);
            for (int i = 0; i < q.candidateCount; ++i)
            {
                const ScaleType type = q.candidates[i];
                const uint16_t sm = scaleMask (type, r);
                if (andNot (wanted, sm) != 0)
                    continue;

                int cost = count (static_cast<uint16_t> (sm ^ ctxMask)) / 2;   // altered degrees against the key
                if ((type == ScaleType::Mixolydian13 || type == ScaleType::PhrygianDominant) && q.dominantType
                    && ! minorTriadIn (ctxMask, c.root + 5))
                    cost += kMinorDominantPenalty;

                if (cost < bestCost)
                {
                    bestCost = cost;
                    bestRoot = r;
                    bestType = type;
                    found = true;
                }
            }
        }
        if (found)
            break;
    }

    // Pass 3: any of the 21 scales on the root, as much of the chord as possible, then closest to the key.
    if (! found)
    {
        int bestContained = -1;
        for (int t = 0; t < kScaleTypeCount; ++t)
        {
            const uint16_t sm = scaleMask (static_cast<ScaleType> (t), c.root);
            const int contained = count (static_cast<uint16_t> (sm & need));
            const int cost = count (static_cast<uint16_t> (sm ^ ctxMask)) / 2;
            if (contained > bestContained || (contained == bestContained && cost < bestCost))
            {
                bestContained = contained;
                bestCost = cost;
                bestRoot = c.root;
                bestType = static_cast<ScaleType> (t);
            }
        }
    }

    Context ctx;
    ctx.chord = c;
    ctx.chord.tones = tones;
    ctx.chordMask = tones;
    ctx.scaleRoot = static_cast<int8_t> (bestRoot);
    ctx.scaleType = bestType;
    copySteps (ctx.scaleSteps, scaleInfo (bestType).steps);
    ctx.scaleMask = scaleMask (bestType, bestRoot);
    ctx.pentaMask = pentatonic (ctx.chord, ctx.scaleSteps, bestRoot);
    ctx.keyTonic = static_cast<int8_t> (scale::pitchClass (keyTonic));
    return ctx;
}

Context startKey (int keyRoot, int scaleMode) noexcept
{
    const int mode = scale::clampMode (scaleMode);
    const int root = scale::pitchClass (keyRoot);
    const ScaleType type = typeOfParent (scale::kScales[mode].parent);

    Context ctx;
    ctx.scaleRoot = static_cast<int8_t> (root);
    ctx.scaleType = type;
    copySteps (ctx.scaleSteps, scaleInfo (type).steps);
    ctx.scaleMask = scaleMask (type, root);
    ctx.pentaMask = static_cast<uint16_t> (scale::mask (root, mode, true) & kAll);
    ctx.keyTonic = static_cast<int8_t> (homeCollection (root, mode));
    return ctx;
}

Context keyOnly (int keyTonic) noexcept
{
    const int tonic = scale::pitchClass (keyTonic);

    Context ctx;
    ctx.scaleRoot = static_cast<int8_t> (tonic);
    ctx.scaleType = ScaleType::Ionian;
    copySteps (ctx.scaleSteps, scaleInfo (ScaleType::Ionian).steps);
    ctx.scaleMask = collection (tonic);
    ctx.pentaMask = static_cast<uint16_t> (scale::mask (tonic, 0, true) & kAll);
    ctx.keyTonic = static_cast<int8_t> (tonic);
    return ctx;
}

//==============================================================================
scale::Voices voices (int note, const Context& ctx, uint64_t voicingMask, ChordMode mode, bool chordTargets,
                      bool withoutPlayedNote) noexcept
{
    scale::Voices result;
    if (note < 0 || note > 127)
        return result;

    uint16_t target = ctx.scaleMask;
    if (mode == ChordMode::Pentatonic)
        target = ctx.pentaMask;
    else if (mode != ChordMode::Diatonic && chordTargets && ctx.chordMask != 0)
        target = ctx.chordMask;

    const auto inResult = [&result] (int x) {
        for (int k = 0; k < result.count; ++k)
            if (result.notes[k] == x)
                return true;
        return false;
    };

    // A voice may move to x if x fits, is free and stays on its side of the played note.
    const auto ok = [&] (int x, int d, uint16_t mask) {
        return x >= 0 && x <= 127 && has (mask, x) && x != note && ! inResult (x) && (d > 0 ? x > note : x < note);
    };

    const auto snap = [&] (int base, int d, uint16_t mask) {
        if (ok (base, d, mask))
            return base;
        for (int k = 1; k <= kSnapReach; ++k)
        {
            const int lo = base - k, hi = base + k;
            const bool loOk = ok (lo, d, mask), hiOk = ok (hi, d, mask);
            if (loOk && hiOk)
                return std::abs ((lo - note) - d) <= std::abs ((hi - note) - d) ? lo : hi;
            if (loOk)
                return lo;
            if (hiOk)
                return hi;
        }
        return -1;
    };

    const uint64_t cleaned = scale::cleanFreeMask (voicingMask);
    for (int i = 0; i < scale::kMaskCells && result.count < scale::kMaxVoices; ++i)
    {
        if (((cleaned >> i) & 1ull) == 0)
            continue;

        const int d = i - scale::kMaskOffset;
        int v = -1;
        if (d == 0)
            v = note;
        else if (d % 12 == 0)
            v = note + d;            // octave voices never move
        else
        {
            const int base = note + scale::templateIntervalIn (note, ctx.scaleRoot, ctx.scaleSteps, d);
            v = snap (base, d, target);
            if (v < 0)
                v = snap (base, d, ctx.scaleMask);
            if (v < 0)
                continue;
        }

        if (v < 0 || v > 127 || (withoutPlayedNote && v == note) || inResult (v))
            continue;
        result.notes[result.count++] = v;
    }

    std::sort (result.notes, result.notes + result.count);
    return result;
}

//==============================================================================
std::string symbol (const Chord& c, bool flats)
{
    if (! c.valid())
        return {};

    std::string s = pcName (c.root, flats);
    s += infoFor (c.quality).symbol;
    if (c.bass >= 0 && c.bass != c.root)
    {
        s += "/";
        s += pcName (c.bass, flats);
    }
    return s;
}

const char* scaleName (ScaleType t) noexcept
{
    return scaleInfo (t).name;
}

std::string keyName (int tonic, bool flats)
{
    std::string major = pcName (tonic, flats);
    std::string minor = pcName (tonic + 9, flats);
    if (! minor.empty())
        minor[0] = static_cast<char> (minor[0] - 'A' + 'a');
    return major + "-Dur / " + minor + "-Moll";
}

bool usesFlats (int keyTonic) noexcept
{
    const int t = scale::pitchClass (keyTonic);
    return t == 5 || t == 10 || t == 3 || t == 8 || t == 1 || t == 6;
}

} // namespace chord
} // namespace vm
