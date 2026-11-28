// ViolinMIDI - tests for the chords of 2.1 (core/Chord.h, core/ChordTracker.h):
// the tables, recognition, chord scales and the key context, the pentatonic and
// the voices, and the chord keyboard driven hop by hop at 750 hops/s.
//
// Expected values come from the design (chords.md 4.x, 5, 9) and its prototype
// (design21/scratch-chords, final parameters), not from the implementation.
//
// Included by test_main.cpp inside its anonymous namespace (it uses check());
// Chord.h and ChordTracker.h are included at its top.
#pragma once

using vm::chord::Quality;
using vm::chord::ScaleType;

//==============================================================================
// Helpers. Pitch classes: C = 0 .. B = 11.
enum CtPc { cC = 0, cDb = 1, cD = 2, cEb = 3, cE = 4, cF = 5, cGb = 6, cG = 7, cAb = 8, cA = 9, cBb = 10, cB = 11 };

inline uint16_t ctMask (std::initializer_list<int> notes)
{
    unsigned m = 0;
    for (int n : notes)
        m |= 1u << (((n % 12) + 12) % 12);
    return (uint16_t) m;
}

/** Recognises the notes; the first one is the bass. */
inline vm::chord::Chord ctRec (std::initializer_list<int> notes, uint16_t context = vm::chord::collection (0),
                               const vm::chord::Chord& current = vm::chord::Chord())
{
    return vm::chord::recognise (ctMask (notes), *notes.begin(), context, current);
}

const char* const kCtNames[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
const char* const kCtQuality[18] = { "", "m", "7", "m7", "maj7", "sus4", "sus2", "5", "dim", "aug", "m7b5", "dim7",
                                     "6", "m6", "mMaj7", "7sus4", "7#5", "maj7#5" };
const char* const kCtScale[21] = { "Ionisch", "Dorisch", "Phrygisch", "Lydisch", "Mixolydisch", "Aeolisch", "Lokrisch",
                                   "Harmonisch Moll", "Lokrisch nat6", "Ionisch #5", "Dorisch #4", "Phrygisch Dominant",
                                   "Lydisch #2", "Alteriert bb7", "Melodisch Moll", "Dorisch b2", "Lydisch uebermaessig",
                                   "Lydisch Dominant", "Mixolydisch b13", "Lokrisch nat2", "Alteriert" };

/** The prototype's way of naming a chord (ASCII, flats): "Am7/C", "-" if not valid. */
inline std::string ctName (const vm::chord::Chord& c)
{
    if (! c.valid())
        return "-";
    std::string s = std::string (kCtNames[c.root]) + kCtQuality[(int) c.quality];
    if (c.bass >= 0 && c.bass != c.root)
        s += std::string ("/") + kCtNames[c.bass];
    return s;
}

inline std::string ctScale (const vm::chord::Context& x)
{
    return std::string (kCtNames[x.scaleRoot]) + " " + kCtScale[(int) x.scaleType];
}

/** Exact float equality, written so that strict warnings (-Wfloat-equal) stay quiet. */
inline bool ctExact (float a, float b) { return ! (a < b) && ! (b < a); }

inline std::string ctMaskText (unsigned m)
{
    std::string s;
    for (int i = 0; i < 12; ++i)
        if ((m >> i) & 1u)
            s += (s.empty() ? "" : " ") + std::string (kCtNames[i]);
    return s.empty() ? "(none)" : s;
}

/** The 2.0 body of scale::templateInterval, kept here to guard the refactor onto templateIntervalIn. */
inline int ctTemplateInterval20 (int note, int root, int mode, int semitones)
{
    const vm::scale::ScaleDef& s = vm::scale::kScales[vm::scale::kScales[vm::scale::clampMode (mode)].parent];
    const int relative = vm::scale::pitchClass (note - root);
    int index = -1;
    for (int i = 0; i < 7 && index < 0; ++i)
        if (s.steps[i] == relative)
            index = i;
    if (index < 0)
        return semitones;
    const int octaves = vm::scale::floorDiv (semitones, 12);
    const int within = semitones - 12 * octaves;
    const int target = index + vm::scale::kStepOfSemitone[within] + 7 * octaves;
    const int targetOctaves = vm::scale::floorDiv (target, 7);
    return s.steps[target - 7 * targetOctaves] + 12 * targetOctaves - relative;
}

/** A recognised chord with its scale in the key of `keyTonic`, as the tracker commits it. */
inline vm::chord::Context ctChordContext (std::initializer_list<int> notes, int keyTonic = 0)
{
    const vm::chord::Chord c = ctRec (notes, vm::chord::collection (keyTonic));
    vm::chord::Context x = vm::chord::scaleFor (c, keyTonic);
    x.active = x.hasChord = c.valid();
    return x;
}

inline std::string ctVoices (const vm::scale::Voices& v)
{
    std::string s;
    for (int i = 0; i < v.count; ++i)
        s += (i ? " " : "") + std::to_string (v.notes[i]);
    return s;
}

//==============================================================================
// 9.1 Tables and helpers
void chordTables()
{
    namespace ch = vm::chord;
    check (ch::kQualityCount == 18 && ch::kScaleTypeCount == 21, "18 qualities, 21 chord scales");

    // --- the 21 scales are the seven modes of major, harmonic minor and melodic minor
    const int families[3][7] = { { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 3, 5, 7, 9, 11 } };
    std::set<std::string> names;
    for (int f = 0; f < 3; ++f)
    {
        for (int k = 0; k < 7; ++k)
        {
            const ScaleType t = (ScaleType) (f * 7 + k);
            const ch::ScaleInfo& info = ch::scaleInfo (t);
            bool ok = info.steps[0] == 0;
            for (int i = 0; i < 7; ++i)
            {
                const int expected = (families[f][(k + i) % 7] - families[f][k] + 12) % 12;
                ok = ok && info.steps[i] == expected && (i == 0 || info.steps[i] > info.steps[i - 1]);
            }
            check (ok, "scale %d (%s): steps are not mode %d of family %d", f * 7 + k, kCtScale[f * 7 + k], k + 1, f);
            check (info.name != nullptr && std::strlen (info.name) > 0, "scale %d has no name", f * 7 + k);
            names.insert (info.name);
            check (std::string (ch::scaleName (t)) == info.name, "scaleName (%d) differs from scaleInfo", f * 7 + k);

            for (int root = 0; root < 12; ++root)
            {
                const uint16_t m = ch::scaleMask (t, root);
                unsigned expected = 0;
                for (int i = 0; i < 7; ++i)
                    expected |= 1u << ((root + families[f][(k + i) % 7] - families[f][k] + 24) % 12);
                check (m == expected, "scaleMask (%s, %s) = %s, expected %s", kCtScale[f * 7 + k], kCtNames[root],
                       ctMaskText (m).c_str(), ctMaskText (expected).c_str());
            }
        }
    }
    check (names.size() == 21, "the 21 scale names are not all different (%d distinct)", (int) names.size());
    check (std::string (ch::scaleName (ScaleType::Aeolian)) == "\xc3\x84olisch", "Aeolian is called \"%s\"", ch::scaleName (ScaleType::Aeolian));
    check (std::string (ch::scaleName (ScaleType::PhrygianDominant)) == "Phrygisch Dominant", "Phrygian dominant name");
    check (std::string (ch::scaleName (ScaleType::Locrian6)) == "Lokrisch \xe2\x99\xae" "6", "Locrian 6 name");
    check (std::string (ch::scaleName (ScaleType::Mixolydian13)) == "Mixolydisch \xe2\x99\xad" "13", "Mixolydian b13 name");
    check (std::string (ch::scaleName (ScaleType::LydianAug)) == "Lydisch \xc3\xbc" "berm\xc3\xa4\xc3\x9f" "ig", "Lydian augmented name");

    // --- the qualities: the table of chords.md 4.1
    struct Q { Quality q; const char* symbol; std::initializer_list<int> tones; bool weak; bool dominant; int rotations;
               std::initializer_list<ScaleType> candidates; };
    const Q table[] = {
        { Quality::Major,    "",                 { 0, 4, 7 },     true,  true,  1, { ScaleType::Ionian, ScaleType::Mixolydian, ScaleType::Lydian, ScaleType::Mixolydian13, ScaleType::PhrygianDominant, ScaleType::LydianDominant } },
        { Quality::Minor,    "m",                { 0, 3, 7 },     false, false, 1, { ScaleType::Aeolian, ScaleType::Dorian, ScaleType::Phrygian, ScaleType::MelodicMinor, ScaleType::HarmonicMinor } },
        { Quality::Dom7,     "7",                { 0, 4, 7, 10 }, true,  true,  1, { ScaleType::Mixolydian, ScaleType::Mixolydian13, ScaleType::PhrygianDominant, ScaleType::LydianDominant, ScaleType::Altered } },
        { Quality::Min7,     "m7",               { 0, 3, 7, 10 }, false, false, 1, { ScaleType::Dorian, ScaleType::Aeolian, ScaleType::Phrygian } },
        { Quality::Maj7,     "maj7",             { 0, 4, 7, 11 }, false, false, 1, { ScaleType::Ionian, ScaleType::Lydian } },
        { Quality::Sus4,     "sus4",             { 0, 5, 7 },     true,  false, 1, { ScaleType::Mixolydian, ScaleType::Ionian, ScaleType::Dorian, ScaleType::Aeolian, ScaleType::Phrygian } },
        { Quality::Sus2,     "sus2",             { 0, 2, 7 },     true,  false, 1, { ScaleType::Ionian, ScaleType::Mixolydian, ScaleType::Dorian, ScaleType::Aeolian, ScaleType::Lydian } },
        { Quality::Power,    "5",                { 0, 7 },        true,  false, 1, { ScaleType::Ionian, ScaleType::Mixolydian, ScaleType::Dorian, ScaleType::Aeolian, ScaleType::Phrygian, ScaleType::Lydian } },
        { Quality::Dim,      "\xc2\xb0",         { 0, 3, 6 },     true,  false, 1, { ScaleType::AlteredDim, ScaleType::Locrian, ScaleType::Locrian6, ScaleType::Locrian2 } },
        { Quality::Aug,      "+",                { 0, 4, 8 },     true,  true,  3, { ScaleType::Ionian5, ScaleType::LydianAug } },
        { Quality::HalfDim,  "m7\xe2\x99\xad" "5", { 0, 3, 6, 10 }, false, false, 1, { ScaleType::Locrian, ScaleType::Locrian2 } },
        { Quality::Dim7,     "\xc2\xb0" "7",     { 0, 3, 6, 9 },  true,  false, 4, { ScaleType::AlteredDim, ScaleType::Locrian6 } },
        { Quality::Maj6,     "6",                { 0, 4, 7, 9 },  false, false, 1, { ScaleType::Ionian, ScaleType::Mixolydian, ScaleType::Lydian } },
        { Quality::Min6,     "m6",               { 0, 3, 7, 9 },  false, false, 1, { ScaleType::Dorian, ScaleType::MelodicMinor } },
        { Quality::MinMaj7,  "m(maj7)",          { 0, 3, 7, 11 }, false, false, 1, { ScaleType::MelodicMinor, ScaleType::HarmonicMinor } },
        { Quality::Dom7Sus4, "7sus4",            { 0, 5, 7, 10 }, true,  true,  1, { ScaleType::Mixolydian, ScaleType::Dorian, ScaleType::Aeolian, ScaleType::Phrygian } },
        { Quality::Aug7,     "7\xe2\x99\xaf" "5", { 0, 4, 8, 10 }, true,  true,  1, { ScaleType::Mixolydian13, ScaleType::PhrygianDominant, ScaleType::Altered } },
        { Quality::AugMaj7,  "maj7\xe2\x99\xaf" "5", { 0, 4, 8, 11 }, false, false, 1, { ScaleType::LydianAug, ScaleType::Ionian5 } },
    };
    for (int i = 0; i < 18; ++i)
    {
        const Q& e = table[i];
        const ch::QualityInfo& info = ch::qualityInfo (e.q);
        check ((int) e.q == i, "quality table order");
        check (std::string (info.symbol) == e.symbol, "quality %s: symbol \"%s\", expected \"%s\"", kCtQuality[i], info.symbol, e.symbol);
        check (info.tones == ctMask (e.tones), "quality %s: tones %s", kCtQuality[i], ctMaskText (info.tones).c_str());
        check (info.weak == e.weak, "quality %s: weak %d", kCtQuality[i], (int) info.weak);
        check (info.dominantType == e.dominant, "quality %s: dominant type %d", kCtQuality[i], (int) info.dominantType);
        check (info.rotations == e.rotations, "quality %s: rotations %d, expected %d", kCtQuality[i], info.rotations, e.rotations);
        check (info.candidateCount == (int) e.candidates.size(), "quality %s: %d candidates, expected %d", kCtQuality[i],
               info.candidateCount, (int) e.candidates.size());
        int k = 0;
        for (ScaleType t : e.candidates)
        {
            if (k < info.candidateCount)
                check (info.candidates[k] == t, "quality %s: candidate %d is %s, expected %s", kCtQuality[i], k,
                       kCtScale[(int) info.candidates[k]], kCtScale[(int) t]);
            ++k;
        }
        // the first candidate holds every chord tone, so pass 2 of the scale choice always succeeds and the chord
        // scale always holds the chord tones; the others hold all but the optional fifth (Dom7's Alteriert has none)
        check ((ch::scaleMask (info.candidates[0], 0) & info.tones) == info.tones, "quality %s: the first candidate lacks a chord tone", kCtQuality[i]);
        for (int c = 0; c < info.candidateCount; ++c)
        {
            const uint16_t needed = (uint16_t) (info.tones & ~info.optional);
            check ((ch::scaleMask (info.candidates[c], 0) & needed) == needed, "quality %s: candidate %s lacks a chord tone",
                   kCtQuality[i], kCtScale[(int) info.candidates[c]]);
        }
        check ((info.tensions & info.tones) == 0 && (info.optional & ~info.tones) == 0, "quality %s: tensions or optional overlap wrongly", kCtQuality[i]);
    }

    // --- masks
    check (ch::pcBit (0) == 1 && ch::pcBit (13) == 2 && ch::pcBit (-1) == 0x800, "pcBit wraps around the octave");
    check (ch::transpose (ctMask ({ cC, cE, cG }), 2) == ctMask ({ cD, cGb, cA }), "transpose C major by 2");
    check (ch::transpose (ctMask ({ cC, cE, cG }), -1) == ctMask ({ cB, cEb, cGb }), "transpose C major by -1");
    check (ch::transpose (ctMask ({ cC, cE, cG }), 25) == ch::transpose (ctMask ({ cC, cE, cG }), 1), "transpose by 25 = by 1");
    check (ch::transpose (0x0A5, 12) == 0x0A5, "transpose by an octave");
    check (ch::count (0xFFF) == 12 && ch::count (0) == 0 && ch::count (0xF000) == 0 && ch::count (0x891) == 4, "count");

    // --- templateIntervalIn == the 2.0 templateInterval (the refactor), and templateInterval calls it
    int wrong = 0;
    for (int mode = 0; mode < vm::scale::kScaleCount; ++mode)
    {
        int8_t steps[7];
        for (int i = 0; i < 7; ++i)
            steps[i] = (int8_t) vm::scale::kScales[vm::scale::kScales[mode].parent].steps[i];
        for (int root = 0; root < 12; ++root)
            for (int note = 0; note < 128; ++note)
                for (int d = -24; d <= 24; ++d)
                {
                    const int ref = ctTemplateInterval20 (note, root, mode, d);
                    const int viaIn = vm::scale::templateIntervalIn (note, root, steps, d);
                    const int via = vm::scale::templateInterval (note, root, mode, d, true);
                    if ((viaIn != ref || via != ref) && ++wrong <= 5)
                        check (false, "templateInterval (note %d, root %d, mode %d, %d): 2.0 %d, In %d, now %d", note, root, mode, d, ref, viaIn, via);
                }
    }
    check (wrong == 0, "templateInterval differs from 2.0 in %d cases", wrong);
    check (vm::scale::templateInterval (62, 0, 0, 4, false) == 4, "chromatic templateInterval is the distance");

    // --- home collection: the major scale the start key belongs to
    struct Home { int root, mode, tonic; const char* what; };
    const Home homes[] = { { cA, 5, cC, "A Aeolian" }, { cE, 9, cC, "E Phrygian dominant" }, { cD, 1, cC, "D Dorian" },
                           { cF, 3, cC, "F Lydian" }, { cA, 7, cC, "A harmonic minor" }, { cA, 8, cC, "A melodic minor" },
                           { cA, 11, cC, "A minor pentatonic" }, { cA, 12, cC, "A blues" }, { cG, 10, cG, "G major pentatonic" },
                           { cB, 6, cC, "B Locrian" }, { cG, 4, cC, "G Mixolydian" }, { cE, 2, cC, "E Phrygian" }, { cD, 0, cD, "D major" } };
    for (const Home& h : homes)
        check (ch::homeCollection (h.root, h.mode) == h.tonic, "homeCollection %s = %d, expected %d", h.what,
               ch::homeCollection (h.root, h.mode), h.tonic);
    for (int root = 0; root < 12; ++root)
    {
        for (int mode = 0; mode < vm::scale::kScaleCount; ++mode)
        {
            const int home = ch::homeCollection (root, mode);
            unsigned expected = 0;
            if (mode <= 6)
                expected = vm::scale::mask (root, mode, false);
            else if (mode == 7 || mode == 8 || mode == 11 || mode == 12)
                expected = vm::scale::mask (root, 5, false);         // the natural minor on that root
            else if (mode == 10)
                expected = vm::scale::mask (root, 0, false);
            else
                expected = ch::collection (ch::homeCollection (root + 5, 7));   // Phrygian dominant: harmonic minor a fifth below
            check (ch::collection (home) == expected, "home collection of root %d, mode %d: %s", root, mode, ctMaskText (ch::collection (home)).c_str());
        }
        check (ch::collection (root) == vm::scale::mask (root, 0, false), "collection (%d) is its major scale", root);
    }

    // --- the start key and the key only
    for (int root = 0; root < 12; ++root)
    {
        for (int mode = 0; mode < vm::scale::kScaleCount; ++mode)
        {
            const ch::Context x = ch::startKey (root, mode);
            const int parent = vm::scale::kScales[mode].parent;
            bool steps = x.scaleRoot == root;
            for (int i = 0; i < 7; ++i)
                steps = steps && x.scaleSteps[i] == vm::scale::kScales[parent].steps[i]
                              && ch::scaleInfo (x.scaleType).steps[i] == vm::scale::kScales[parent].steps[i];
            check (steps, "startKey (%d, %d): not the parent scale's seven steps on the root", root, mode);
            check (! x.active && ! x.hasChord && ! x.gathering && x.chordMask == 0 && ! x.chord.valid(), "startKey (%d, %d): has a chord", root, mode);
            check (x.scaleMask == vm::scale::mask (root, parent, false), "startKey (%d, %d): scale mask %s", root, mode, ctMaskText (x.scaleMask).c_str());
            check (x.pentaMask == vm::scale::mask (root, mode, true), "startKey (%d, %d): pentatonic %s", root, mode, ctMaskText (x.pentaMask).c_str());
            check (x.keyTonic == ch::homeCollection (root, mode), "startKey (%d, %d): key tonic %d", root, mode, x.keyTonic);
        }
        const ch::Context k = ch::keyOnly (root);
        check (k.scaleType == ScaleType::Ionian && k.scaleRoot == root && k.scaleMask == ch::collection (root) && k.chordMask == 0
                   && k.pentaMask == ctMask ({ root, root + 2, root + 4, root + 7, root + 9 }) && k.keyTonic == root && ! k.hasChord,
               "keyOnly (%d): %s, pentatonic %s", root, ctScale (k).c_str(), ctMaskText (k.pentaMask).c_str());
    }

    // --- names
    ch::Chord c;
    check (ch::symbol (c, false).empty(), "no symbol for an invalid chord");
    c.root = cDb; c.quality = Quality::HalfDim; c.bass = cAb;
    check (ch::symbol (c, false) == "C\xe2\x99\xafm7\xe2\x99\xad" "5/G\xe2\x99\xaf", "C#m7b5/G#: \"%s\"", ch::symbol (c, false).c_str());
    check (ch::symbol (c, true) == "D\xe2\x99\xadm7\xe2\x99\xad" "5/A\xe2\x99\xad", "Dbm7b5/Ab: \"%s\"", ch::symbol (c, true).c_str());
    c.root = cBb; c.quality = Quality::Major; c.bass = cBb;
    check (ch::symbol (c, true) == "B\xe2\x99\xad", "Bb: \"%s\"", ch::symbol (c, true).c_str());
    c.root = cF; c.quality = Quality::Dim7; c.bass = -1;
    check (ch::symbol (c, true) == "F\xc2\xb0" "7", "F dim7: \"%s\"", ch::symbol (c, true).c_str());
    c.root = cC; c.quality = Quality::MinMaj7; c.bass = cC;
    check (ch::symbol (c, false) == "Cm(maj7)", "Cm(maj7): \"%s\"", ch::symbol (c, false).c_str());
    c.root = cB; c.quality = Quality::Aug7; c.bass = cB;
    check (ch::symbol (c, false) == "B7\xe2\x99\xaf" "5", "B7#5: \"%s\"", ch::symbol (c, false).c_str());
    check (ch::symbol (c, false).size() < 24, "a symbol fits LiveFrame::chord");
    check (ch::keyName (cC, false) == "C-Dur / a-Moll", "keyName C: \"%s\"", ch::keyName (cC, false).c_str());
    check (ch::keyName (cBb, true) == "B\xe2\x99\xad-Dur / g-Moll", "keyName Bb: \"%s\"", ch::keyName (cBb, true).c_str());
    check (ch::keyName (cGb, false) == "F\xe2\x99\xaf-Dur / d\xe2\x99\xaf-Moll", "keyName F#: \"%s\"", ch::keyName (cGb, false).c_str());
    check (ch::keyName (cGb, true) == "G\xe2\x99\xad-Dur / e\xe2\x99\xad-Moll", "keyName Gb: \"%s\"", ch::keyName (cGb, true).c_str());
    for (int t = 0; t < 12; ++t)
    {
        const bool flats = t == cF || t == cBb || t == cEb || t == cAb || t == cDb || t == cGb;
        check (ch::usesFlats (t) == flats, "usesFlats (%d)", t);
    }
}

//==============================================================================
// 9.2 Recognition
void chordRecognition()
{
    namespace ch = vm::chord;

    // every root and quality in root position, without a key context: that chord
    for (int r = 0; r < 12; ++r)
        for (int q = 0; q < 18; ++q)
        {
            const uint16_t tones = ch::transpose (ch::qualityInfo ((Quality) q).tones, r);
            const ch::Chord c = ch::recognise (tones, r, 0, ch::Chord());
            check (c.valid() && c.root == r && c.quality == (Quality) q && c.bass == r && c.tones == tones && c.played == tones,
                   "root position %s%s: recognised %s", kCtNames[r], kCtQuality[q], ctName (c).c_str());
        }

    // inversions keep root and quality, the bass is the lowest note; dim7 and aug are symmetric: the bass is the root
    for (int r = 0; r < 12; ++r)
    {
        for (Quality q : { Quality::Major, Quality::Minor, Quality::Dom7, Quality::Maj7, Quality::MinMaj7,
                           Quality::Aug7, Quality::AugMaj7 })
        {
            const uint16_t tones = ch::transpose (ch::qualityInfo (q).tones, r);
            for (int b = 0; b < 12; ++b)
            {
                if (b == r || ((tones >> b) & 1) == 0)
                    continue;
                const ch::Chord c = ch::recognise (tones, b, 0, ch::Chord());
                check (c.root == r && c.quality == q && c.bass == b, "%s%s over %s: recognised %s", kCtNames[r],
                       kCtQuality[(int) q], kCtNames[b], ctName (c).c_str());
            }
        }
        for (Quality q : { Quality::Dim7, Quality::Aug })
        {
            const uint16_t tones = ch::transpose (ch::qualityInfo (q).tones, r);
            for (int b = 0; b < 12; ++b)
                if ((tones >> b) & 1)
                {
                    const ch::Chord c = ch::recognise (tones, b, 0, ch::Chord());
                    check (c.root == b && c.quality == q, "%s%s over %s: recognised %s (the bass is the root)", kCtNames[r],
                           kCtQuality[(int) q], kCtNames[b], ctName (c).c_str());
                }
        }
    }

    // the diminished triad: over its fifth it stays; over its third the scores of 4.2 (and the design's
    // prototype) read it as the minor sixth chord without fifth (D F B = Dm6)
    for (int r = 0; r < 12; ++r)
    {
        const uint16_t tones = ch::transpose (ch::qualityInfo (Quality::Dim).tones, r);
        const ch::Chord overFifth = ch::recognise (tones, r + 6, 0, ch::Chord());
        check (overFifth.root == r && overFifth.quality == Quality::Dim, "%sdim over its fifth: %s", kCtNames[r], ctName (overFifth).c_str());
        const ch::Chord overThird = ch::recognise (tones, r + 3, 0, ch::Chord());
        check (overThird.root == (r + 3) % 12 && overThird.quality == Quality::Min6, "%sdim over its third: %s", kCtNames[r], ctName (overThird).c_str());
    }

    // the table of chords.md 4.2 (key context C, no chord in force)
    struct Case { std::initializer_list<int> notes; const char* expected; };
    const Case cases[] = {
        { { cC, cE, cG, cA }, "C6" }, { { cA, cC, cE, cG }, "Am7" }, { { cE, cG, cBb, cC }, "C7/E" },
        { { cB, cD, cF, cG }, "G7/B" }, { { cF, cG, cB, cD }, "G7/F" }, { { cB, cD, cF, cAb }, "Bdim7" },
        { { cC, cE, cAb }, "Caug" }, { { cC, cEb, cGb, cBb }, "Cm7b5" }, { { cC, cEb, cG, cB }, "CmMaj7" },
        { { cC, cEb, cG, cA }, "Cm6" }, { { cC, cE, cBb }, "C7" }, { { cC, cEb, cBb }, "Cm7" }, { { cC, cE, cB }, "Cmaj7" },
        { { cC, cF, cG, cBb }, "C7sus4" }, { { cC, cE, cAb, cBb }, "C7#5" }, { { cC, cE, cG, cBb, cD }, "C7" },
        { { cC, cE, cG, cBb, cA }, "C7" }, { { cC, cE, cG, cBb, cDb }, "C7" }, { { cC, cE, cG, cBb, cEb }, "C7" },
        { { cC, cEb, cG, cBb, cD, cF }, "Cm7" }, { { cC, cE, cG, cD }, "C" }, { { cD, cC, cE, cG }, "C/D" },
        { { cC, cD, cGb, cA }, "D7/C" }, { { cG, cB, cD, cF, cAb }, "G7" },
        // clusters and foreign dyads are no chord
        { { cC, cDb, cD }, "-" }, { { cC, cGb }, "-" }, { { cE, cF }, "-" }, { { cB, cF }, "-" },
        // dyads (threshold 5.0)
        { { cC, cE }, "C" }, { { cA, cC }, "Am" }, { { cE, cG }, "Em" }, { { cC, cG }, "C5" }, { { cD, cF }, "Dm" },
    };
    for (const Case& c : cases)
    {
        const ch::Chord r = ctRec (c.notes);
        std::string notes;
        for (int n : c.notes)
            notes += std::string (kCtNames[n]) + " ";
        check (ctName (r) == c.expected, "%s-> %s (score %.2f), expected %s", notes.c_str(), ctName (r).c_str(), (double) r.score, c.expected);
    }

    // stickiness: the same keys keep their name
    const ch::Chord am7 = ctRec ({ cA, cC, cE, cG });
    check (ctName (ctRec ({ cC, cE, cG, cA }, ch::collection (0), am7)) == "Am7/C", "C E G A after Am7: %s",
           ctName (ctRec ({ cC, cE, cG, cA }, ch::collection (0), am7)).c_str());
    check (ctName (ctRec ({ cC, cE, cG, cA })) == "C6", "C E G A without Am7 before it: C6");

    // the thresholds, exactly: a dyad needs 5.0, three or more notes 4.0
    {
        const ch::Chord atFive = ctRec ({ cE, cC });   // 3 + 2 - 0.5 (no fifth) + 0.5 (in the key)
        check (atFive.valid() && ctName (atFive) == "C/E" && ctExact (atFive.score, 5.0f), "E C in C: %s at %.2f, expected C/E at exactly 5.00",
               ctName (atFive).c_str(), (double) atFive.score);
        const ch::Chord belowFive = ctRec ({ cE, cC }, ch::collection (cDb));   // not in the key: 4.5
        check (! belowFive.valid() && ctExact (belowFive.score, 4.5f), "E C in Db: %s at %.2f, expected no chord at 4.50",
               ctName (belowFive).c_str(), (double) belowFive.score);
        const ch::Chord atFour = ctRec ({ cC, cGb, cG });   // 3 - 2 (no third) + 2 - 0.5 (#11) + 1 (bass) + 0.5 (key)
        check (atFour.valid() && ctName (atFour) == "C" && ctExact (atFour.score, 4.0f), "C F# G in C: %s at %.2f, expected C at exactly 4.00",
               ctName (atFour).c_str(), (double) atFour.score);
        const ch::Chord noKey = ctRec ({ cC, cGb, cG }, 0);
        check (! noKey.valid() && ctExact (noKey.score, 3.5f), "C F# G without a key: %s at %.2f, expected no chord at 3.50",
               ctName (noKey).c_str(), (double) noKey.score);
        const ch::Chord justBelow = ctRec ({ cD, cC, cEb });   // Cm: 3 + 2 - 0.5 - 0.5 (the 9th) - 0.05 (rank)
        check (! justBelow.valid() && std::abs (justBelow.score - 3.95f) < 1.0e-6f, "D C Eb: %s at %.2f, expected no chord at 3.95",
               ctName (justBelow).c_str(), (double) justBelow.score);
    }
    check (! vm::chord::recognise (0, -1, 0, ch::Chord()).valid(), "nothing held: no chord");
    check (! ctRec ({ cC }).valid(), "one note: no chord");
}

//==============================================================================
// 9.3 Chord scales
void chordScales()
{
    namespace ch = vm::chord;

    struct Case { std::initializer_list<int> notes; int key; const char* chordName; const char* scale; };
    const Case cases[] = {
        { { cC, cE, cG }, 0, "C", "C Ionisch" },        { { cD, cF, cA }, 0, "Dm", "D Dorisch" },
        { { cE, cG, cB }, 0, "Em", "E Phrygisch" },     { { cF, cA, cC }, 0, "F", "F Lydisch" },
        { { cG, cB, cD }, 0, "G", "G Mixolydisch" },    { { cA, cC, cE }, 0, "Am", "A Aeolisch" },
        { { cB, cD, cF }, 0, "Bdim", "B Lokrisch" },
        { { cD, cGb, cA, cC }, 0, "D7", "D Mixolydisch" }, { { cD, cGb, cA }, 0, "D", "D Mixolydisch" },
        { { cE, cAb, cB, cD }, 0, "E7", "E Phrygisch Dominant" }, { { cE, cAb, cB }, 0, "E", "E Phrygisch Dominant" },
        { { cA, cDb, cE, cG }, 0, "A7", "A Mixolydisch b13" }, { { cB, cEb, cGb, cA }, 0, "B7", "B Phrygisch Dominant" },
        { { cBb, cD, cF }, 0, "Bb", "Bb Lydisch" },     { { cAb, cC, cEb }, 0, "Ab", "Ab Lydisch" },
        { { cF, cAb, cC }, 0, "Fm", "F Melodisch Moll" }, { { cG, cBb, cD }, 0, "Gm", "G Dorisch" },
        { { cDb, cE, cG }, 0, "Dbdim", "Db Alteriert bb7" }, { { cB, cD, cF, cAb }, 0, "Bdim7", "B Lokrisch nat6" },
        { { cC, cE, cAb }, 0, "Caug", "C Ionisch #5" },  { { cE, cAb, cC }, 0, "Eaug", "C Ionisch #5" },   // the same notes, the same scale
        { { cDb, cF, cAb, cB }, 0, "Db7", "Db Lydisch Dominant" }, { { cG, cB, cD, cF, cAb }, 0, "G7", "G Phrygisch Dominant" },
        { { cF, cA, cC, cEb }, 0, "F7", "F Lydisch Dominant" }, { { cF, cA, cC, cEb }, cF, "F7", "F Mixolydisch" },
        // in the context of C: a newly struck C without the held F# is Ionian; with the #11 played it is Lydian
        { { cC, cE, cG, cGb }, 0, "C", "C Lydisch" },
    };
    for (const Case& c : cases)
    {
        const ch::Chord r = ctRec (c.notes, ch::collection (c.key));
        const ch::Context x = ch::scaleFor (r, c.key);
        check (ctName (r) == c.chordName && ctScale (x) == c.scale, "%s in the key of %s: %s, expected %s %s", ctName (r).c_str(),
               kCtNames[c.key], ctScale (x).c_str(), c.chordName, c.scale);
        check (x.chordMask == r.tones && x.keyTonic == c.key && x.scaleMask == ch::scaleMask (x.scaleType, x.scaleRoot),
               "%s: the context's masks do not match", c.chordName);
    }

    // random chords in every key: the scale holds the chord, and every held tension when one of the candidates can
    std::mt19937 rng (2101);
    int checked = 0, withTensions = 0;
    for (int i = 0; i < 10000; ++i)
    {
        const int notes = std::uniform_int_distribution<int> (2, 6) (rng);
        uint16_t pcs = 0;
        while (ch::count (pcs) < notes)
            pcs = (uint16_t) (pcs | ch::pcBit (std::uniform_int_distribution<int> (0, 11) (rng)));
        int bass = std::uniform_int_distribution<int> (0, 11) (rng);
        while (((pcs >> bass) & 1) == 0)
            bass = (bass + 1) % 12;
        const int key = std::uniform_int_distribution<int> (0, 11) (rng);
        const ch::Chord c = ch::recognise (pcs, bass, ch::collection (key), ch::Chord());
        if (! c.valid())
            continue;
        ++checked;

        const ch::QualityInfo& q = ch::qualityInfo (c.quality);
        const ch::Context x = ch::scaleFor (c, key);
        const uint16_t need = (uint16_t) (c.tones | (pcs & ch::transpose (q.tensions, c.root)));
        bool anyHoldsNeed = false;
        for (int rot = 0; rot < q.rotations; ++rot)
            for (int k = 0; k < q.candidateCount; ++k)
                anyHoldsNeed = anyHoldsNeed || (ch::scaleMask (q.candidates[k], c.root + rot * 12 / q.rotations) & need) == need;
        withTensions += anyHoldsNeed && need != c.tones ? 1 : 0;

        bool ok = (x.scaleMask & c.tones) == c.tones && ch::count (x.scaleMask) == 7
               && x.scaleMask == ch::scaleMask (x.scaleType, x.scaleRoot) && (! anyHoldsNeed || (x.scaleMask & need) == need);
        for (int s = 0; s < 7; ++s)
            ok = ok && x.scaleSteps[s] == ch::scaleInfo (x.scaleType).steps[s];
        const int pentaNotes = ch::count (x.pentaMask);
        ok = ok && (x.pentaMask & ~x.scaleMask) == 0 && ((x.pentaMask >> c.root) & 1) && pentaNotes >= 3 && pentaNotes <= 5;
        if (! ok)
            check (false, "random %s (%s) in %s: scale %s, pentatonic %s", ctName (c).c_str(), ctMaskText (pcs).c_str(),
                   kCtNames[key], ctScale (x).c_str(), ctMaskText (x.pentaMask).c_str());
    }
    check (checked > 2000 && withTensions > 100, "the random chords were too few: %d, %d with tensions", checked, withTensions);
    info ("%d random chords, %d with held tensions inside a chord scale", checked, withTensions);

    // an invalid chord gets the key only
    const ch::Context none = ch::scaleFor (ch::Chord(), cG);
    check (none.chordMask == 0 && none.scaleType == ScaleType::Ionian && none.scaleRoot == cG, "scaleFor without a chord: %s", ctScale (none).c_str());
}

//==============================================================================
// 9.3 Key context. The progressions and their results are the prototype's (final parameters).
inline std::string ctProgression (int home, const std::vector<std::vector<int>>& chords)
{
    namespace ch = vm::chord;
    ch::KeyContext kc;
    kc.seed (home);
    ch::Chord current;
    std::string out;
    for (const std::vector<int>& notes : chords)
    {
        uint16_t pcs = 0;
        for (int n : notes)
            pcs = (uint16_t) (pcs | ch::pcBit (n));
        const ch::Chord c = ch::recognise (pcs, notes.front(), ch::collection (kc.key), current);
        kc.update (c);
        const ch::Context x = ch::scaleFor (c, kc.key);
        out += (out.empty() ? "" : " ; ") + ctName (c) + " " + kCtNames[kc.key] + " " + ctScale (x);
        current = c;
    }
    return out;
}

void chordKeyContext()
{
    namespace ch = vm::chord;
    using P = std::vector<std::vector<int>>;
    const std::vector<int> C = { 0, 4, 7 }, Am = { 9, 0, 4 }, F = { 5, 9, 0 }, G = { 7, 11, 2 }, D = { 2, 6, 9 }, Em = { 4, 7, 11 },
                           Bm = { 11, 2, 6 }, A = { 9, 1, 4 }, D7 = { 2, 6, 9, 0 }, Ab = { 8, 0, 3 }, Bb = { 10, 2, 5 },
                           Db = { 1, 5, 8 }, Gb = { 6, 10, 1 }, Bbm = { 10, 1, 5 }, E7 = { 4, 8, 11, 2 }, Dm = { 2, 5, 9 },
                           Fm = { 5, 8, 0 }, Gm = { 7, 10, 2 }, G7 = { 7, 11, 2, 5 }, A7 = { 9, 1, 4, 7 }, C7 = { 0, 4, 7, 10 },
                           F7 = { 5, 9, 0, 3 }, B = { 11, 3, 6 }, B7 = { 11, 3, 6, 9 };
    struct Prog { const char* name; int home; P chords; const char* expected; };
    const Prog progs[] = {
        { "tonicise G in C", 0, { C, Am, F, G, D, G, D7, G, C, F, G, C },
          "C C C Ionisch ; Am C A Aeolisch ; F C F Lydisch ; G C G Mixolydisch ; D C D Mixolydisch ; G C G Mixolydisch ; D7 C D Mixolydisch ; G C G Mixolydisch ; C C C Ionisch ; F C F Lydisch ; G C G Mixolydisch ; C C C Ionisch" },
        { "C -> G (switches at the first Bm)", 0, { C, Am, F, G, D, G, Em, C, D, G, Bm, Em, Am, D, G, C, Am },
          "C C C Ionisch ; Am C A Aeolisch ; F C F Lydisch ; G C G Mixolydisch ; D C D Mixolydisch ; G C G Mixolydisch ; Em C E Phrygisch ; C C C Ionisch ; D C D Mixolydisch ; G C G Mixolydisch ; Bm G B Phrygisch ; Em G E Aeolisch ; Am G A Dorisch ; D G D Mixolydisch ; G G G Ionisch ; C G C Lydisch ; Am G A Dorisch" },
        { "C -> D, whole step up", 0, { C, Am, F, G, D, Bm, G, A, D },
          "C C C Ionisch ; Am C A Aeolisch ; F C F Lydisch ; G C G Mixolydisch ; D C D Mixolydisch ; Bm C B Phrygisch ; G C G Mixolydisch ; A C A Mixolydisch b13 ; D G D Mixolydisch" },
        { "Mario cadence", 0, { C, Ab, Bb, C, F, G, C },
          "C C C Ionisch ; Ab C Ab Lydisch ; Bb C Bb Lydisch ; C C C Ionisch ; F C F Lydisch ; G C G Mixolydisch ; C C C Ionisch" },
        { "pop in C, start key G (corrects at the 8th chord)", 7, { C, G, Am, F, C, G, Am, F, C, G, Am, F },
          "C G C Lydisch ; G G G Ionisch ; Am G A Dorisch ; F G F Lydisch ; C G C Lydisch ; G G G Ionisch ; Am G A Dorisch ; F C F Lydisch ; C C C Ionisch ; G C G Mixolydisch ; Am C A Aeolisch ; F C F Lydisch" },
        { "C -> Db, half step (switches at Bbm)", 0, { C, F, G, C, Db, Gb, Bbm, Ab, Db, Gb, Ab, Db },
          "C C C Ionisch ; F C F Lydisch ; G C G Mixolydisch ; C C C Ionisch ; Db C Db Lydisch ; Gb C Gb Ionisch ; Bbm Db Bb Aeolisch ; Ab Db Ab Mixolydisch ; Db Db Db Ionisch ; Gb Db Gb Lydisch ; Ab Db Ab Mixolydisch ; Db Db Db Ionisch" },
        { "A minor with E7 stays C", 0, { C, Am, E7, Am, Dm, E7, Am, E7, Am },
          "C C C Ionisch ; Am C A Aeolisch ; E7 C E Phrygisch Dominant ; Am C A Aeolisch ; Dm C D Dorisch ; E7 C E Phrygisch Dominant ; Am C A Aeolisch ; E7 C E Phrygisch Dominant ; Am C A Aeolisch" },
        { "C Fm C Fm C", 0, { C, Fm, C, Fm, C },
          "C C C Ionisch ; Fm C F Melodisch Moll ; C C C Ionisch ; Fm C F Melodisch Moll ; C C C Ionisch" },
        { "C Gm C", 0, { C, Gm, C, Gm, F, C },
          "C C C Ionisch ; Gm C G Dorisch ; C C C Ionisch ; Gm C G Dorisch ; F C F Lydisch ; C C C Ionisch" },
        { "C -> D via A (switches at the 6th new chord)", 0, { C, F, G, C, A, D, G, A, D, Bm, G, A, D },
          "C C C Ionisch ; F C F Lydisch ; G C G Mixolydisch ; C C C Ionisch ; A C A Mixolydisch b13 ; D C D Mixolydisch ; G C G Mixolydisch ; A C A Mixolydisch b13 ; D C D Mixolydisch ; Bm D B Aeolisch ; G D G Lydisch ; A D A Mixolydisch ; D D D Ionisch" },
        { "secondary dominants", 0, { C, E7, Am, D7, G7, C, A7, Dm, G7, C, F },
          "C C C Ionisch ; E7 C E Phrygisch Dominant ; Am C A Aeolisch ; D7 C D Mixolydisch ; G7 C G Mixolydisch ; C C C Ionisch ; A7 C A Mixolydisch b13 ; Dm C D Dorisch ; G7 C G Mixolydisch ; C C C Ionisch ; F C F Lydisch" },
        { "C blues (moves to F at the 5th chord)", 0, { C7, F7, C7, C7, F7, F7, C7, C7, G7, F7, C7, G7 },
          "C7 C C Mixolydisch ; F7 C F Lydisch Dominant ; C7 C C Mixolydisch ; C7 C C Mixolydisch ; F7 F F Mixolydisch ; F7 F F Mixolydisch ; C7 F C Mixolydisch ; C7 F C Mixolydisch ; G7 F G Mixolydisch ; F7 F F Mixolydisch ; C7 F C Mixolydisch ; G7 F G Mixolydisch" },
        { "G -> E minor", 7, { G, C, D, Em, B, Em, Am, B7, Em },
          "G G G Ionisch ; C G C Lydisch ; D G D Mixolydisch ; Em G E Aeolisch ; B G B Phrygisch Dominant ; Em G E Aeolisch ; Am G A Dorisch ; B7 G B Phrygisch Dominant ; Em G E Aeolisch" },
        { "pop I-V-vi-IV", 0, { C, G, Am, F, C, G, Am, F, C, G, Am, F },
          "C C C Ionisch ; G C G Mixolydisch ; Am C A Aeolisch ; F C F Lydisch ; C C C Ionisch ; G C G Mixolydisch ; Am C A Aeolisch ; F C F Lydisch ; C C C Ionisch ; G C G Mixolydisch ; Am C A Aeolisch ; F C F Lydisch" },
    };
    for (const Prog& p : progs)
    {
        const std::string found = ctProgression (p.home, p.chords);
        check (found == p.expected, "%s:\n          found    %s\n          expected %s", p.name, found.c_str(), p.expected);
    }

    // the fit of one chord in a collection (4.4)
    struct Fit { std::initializer_list<int> notes; int tonic; float fit; };
    const Fit fits[] = { { { cC, cE, cG }, cC, 1.5f }, { { cG, cB, cD }, cC, 1.25f }, { { cA, cC, cE }, cC, 1.0f },
                         { { cG, cB, cD, cF }, cC, 1.25f }, { { cD, cGb, cA }, cC, 0.5f }, { { cE, cAb, cB }, cC, 1.0f },
                         { { cB, cD, cF, cAb }, cC, 0.5f }, { { cF, cAb, cC }, cC, -0.5f }, { { cAb, cC, cEb }, cC, -0.5f },
                         { { cC, cE, cG, cBb }, cC, 0.5f }, { { cC, cE, cG }, cD, -0.25f }, { { cC, cE, cG }, cG, 1.0f },
                         { { cDb, cF, cAb }, cC, -0.5f }, { { cEb, cGb, cBb }, cC, -1.5f } };
    for (const Fit& f : fits)
    {
        const ch::Chord c = ctRec (f.notes);
        const float found = ch::contextFit (c, f.tonic);
        check (std::abs (found - f.fit) < 1.0e-6f, "fit of %s in %s: %.2f, expected %.2f", ctName (c).c_str(), kCtNames[f.tonic],
               (double) found, (double) f.fit);
    }

    // seed, and the hysteresis built directly: exactly 1.25 ahead switches, 1.24 does not
    ch::KeyContext kc;
    kc.seed (cF);
    bool seeded = kc.key == cF && ctExact (kc.scores[cF], ch::kSeedScore);
    for (int t = 0; t < 12; ++t)
        seeded = seeded && (t == cF || ctExact (kc.scores[t], 0.0f));
    check (seeded, "seed: the home collection has the head start, all others 0");
    const ch::Chord cMajor = ctRec ({ cC, cE, cG });
    for (const float lead : { 0.0f, -0.0125f })
    {
        for (float& s : kc.scores)
            s = -10.0f;
        kc.key = cD;
        kc.scores[cD] = 0.0f;   // C has a tone outside D major: -0.25
        kc.scores[cG] = lead;   // in G it is the IV chord: +1.0
        const bool switched = kc.update (cMajor);
        const bool expect = ctExact (lead, 0.0f);
        check (switched == expect && kc.key == (expect ? cG : cD), "hysteresis: G ahead by %.4f after the chord: switched %d, key %d",
               (double) (kc.scores[cG] - kc.scores[cD]), (int) switched, kc.key);
    }
    for (float& s : kc.scores)
        s = 0.0f;
    kc.key = cC;
    check (! kc.update (ch::Chord()) && ctExact (kc.scores[cC], 0.0f), "an invalid chord changes nothing");
}

//==============================================================================
// 9.4 Pentatonic and voices
void chordVoices()
{
    namespace ch = vm::chord;

    // the pentatonic of chords.md 4.5, in the context of C
    struct Penta { std::initializer_list<int> notes; std::initializer_list<int> expected; };
    const Penta pentas[] = {
        { { cC, cE, cG }, { cC, cD, cE, cG, cA } }, { { cA, cC, cE }, { cA, cC, cD, cE, cG } }, { { cD, cF, cA }, { cD, cF, cG, cA, cC } },
        { { cE, cG, cB }, { cE, cG, cA, cB, cD } }, { { cG, cB, cD, cF }, { cG, cA, cB, cD, cE } }, { { cB, cD, cF }, { cB, cD, cF, cG, cA } },
        { { cE, cAb, cB, cD }, { cE, cAb, cB, cD } }, { { cB, cD, cF, cAb }, { cB, cD, cF, cAb } }, { { cC, cG }, { cC, cD, cE, cG, cA } },
    };
    for (const Penta& p : pentas)
    {
        const ch::Context x = ctChordContext (p.notes);
        check (x.pentaMask == ctMask (p.expected), "pentatonic of %s (%s): %s, expected %s", ctName (x.chord).c_str(), ctScale (x).c_str(),
               ctMaskText (x.pentaMask).c_str(), ctMaskText (ctMask (p.expected)).c_str());
        check (x.pentaMask == ch::pentatonic (x.chord, x.scaleSteps, x.scaleRoot), "pentatonic() and the context agree");
    }
    check (ch::startKey (cA, 5).pentaMask == ctMask ({ cA, cC, cD, cE, cG }), "no chord: the start key's pentatonic");
    check (ch::keyOnly (cF).pentaMask == ctMask ({ cF, cG, cA, cC, cD }), "key only: the major pentatonic of the key");

    // the voice table of chords.md 4.6: close triad, melody in octave 4
    const uint64_t triad = vm::scale::presetMask (0);
    struct V { std::initializer_list<int> chord; int melody; const char* dia; const char* hybridA; const char* hybridB; const char* penta; };
    const V table[] = {
        { { cC, cE, cG }, 60, "60 64 67", "60 64 67", "60 64 67", "60 64 67" },
        { { cC, cE, cG }, 64, "64 67 71", "64 67 72", "64 67 72", "64 67 72" },
        { { cC, cE, cG }, 67, "67 71 74", "67 72 76", "67 72 76", "67 72 74" },
        { { cC, cE, cG }, 62, "62 65 69", "62 65 69", "62 64 67", "62 64 69" },
        { { cC, cE, cG }, 71, "71 74 77", "71 74 77", "71 76 79", "71 74 76" },
        { { cA, cC, cE }, 64, "64 67 71", "64 69 72", "64 69 72", "64 67 72" },
        { { cG, cB, cD, cF }, 65, "65 69 72", "65 67 71", "65 67 71", "65 69 71" },
        { { cD, cF, cA }, 69, "69 72 76", "69 74 77", "69 74 77", "69 72 77" },
    };
    for (const V& v : table)
    {
        const ch::Context x = ctChordContext (v.chord);
        const bool chordTone = ((x.chordMask >> (v.melody % 12)) & 1) != 0;
        const std::string dia = ctVoices (ch::voices (v.melody, x, triad, vm::ChordMode::Diatonic, chordTone, false));
        const std::string a = ctVoices (ch::voices (v.melody, x, triad, vm::ChordMode::HybridA, chordTone, false));
        const std::string b = ctVoices (ch::voices (v.melody, x, triad, vm::ChordMode::HybridB, true, false));
        const std::string p = ctVoices (ch::voices (v.melody, x, triad, vm::ChordMode::Pentatonic, chordTone, false));
        check (dia == v.dia && a == v.hybridA && b == v.hybridB && p == v.penta,
               "%s, melody %d: Diatonisch %s / Hybrid A %s / Hybrid B %s / Pentatonik %s, expected %s / %s / %s / %s",
               ctName (x.chord).c_str(), v.melody, dia.c_str(), a.c_str(), b.c_str(), p.c_str(), v.dia, v.hybridA, v.hybridB, v.penta);
    }

    // without chord tones (the start key), Hybrid is Diatonisch
    {
        const ch::Context k = ch::startKey (cC, 0);
        check (ctVoices (ch::voices (62, k, triad, vm::ChordMode::HybridA, true, false)) == "62 65 69", "Hybrid without a chord: in the scale");
    }

    // a played note outside the chord scale: the voices land in the target set
    {
        const ch::Context x = ctChordContext ({ cC, cE, cG });
        check (ctVoices (ch::voices (61, x, triad, vm::ChordMode::Diatonic, false, false)) == "61 65 67", "C#4 over C, Diatonisch: %s",
               ctVoices (ch::voices (61, x, triad, vm::ChordMode::Diatonic, false, false)).c_str());
        check (ctVoices (ch::voices (61, x, triad, vm::ChordMode::Pentatonic, false, false)) == "61 64 67", "C#4 over C, Pentatonik: %s",
               ctVoices (ch::voices (61, x, triad, vm::ChordMode::Pentatonic, false, false)).c_str());
        check (ctVoices (ch::voices (61, x, triad, vm::ChordMode::HybridB, true, false)) == "61 64 67", "C#4 over C, chord tones: %s",
               ctVoices (ch::voices (61, x, triad, vm::ChordMode::HybridB, true, false)).c_str());
        check (ctVoices (ch::voices (60, x, triad, vm::ChordMode::Diatonic, false, true)) == "64 67", "the played note left out (shared channel)");
    }

    // properties over many contexts, voicings and notes
    std::vector<ch::Context> contexts = { ch::startKey (cA, 5), ch::startKey (cD, 9), ch::keyOnly (cBb) };
    std::mt19937 rng (4242);
    while (contexts.size() < 60)
    {
        uint16_t pcs = 0;
        const int notes = std::uniform_int_distribution<int> (3, 5) (rng);
        while (ch::count (pcs) < notes)
            pcs = (uint16_t) (pcs | ch::pcBit (std::uniform_int_distribution<int> (0, 11) (rng)));
        int bass = 0;
        while (((pcs >> bass) & 1) == 0)
            ++bass;
        const int key = std::uniform_int_distribution<int> (0, 11) (rng);
        const ch::Chord c = ch::recognise (pcs, bass, ch::collection (key), ch::Chord());
        if (c.valid())
            contexts.push_back (ch::scaleFor (c, key));
    }
    std::vector<uint64_t> masks;
    for (int v = 0; v < vm::scale::kVoicingCount - 1; ++v)
        masks.push_back (vm::scale::presetMask (v));
    while (masks.size() < 12 + 1000)
        masks.push_back (std::uniform_int_distribution<uint64_t> (0, (1ull << 49) - 1) (rng) & std::uniform_int_distribution<uint64_t> (0, (1ull << 49) - 1) (rng));

    int failures = 0, cases = 0;
    for (size_t mi = 0; mi < masks.size(); ++mi)
    {
        const uint64_t mask = vm::scale::cleanFreeMask (masks[mi]);
        const ch::Context& x = contexts[mi % contexts.size()];
        for (int note = 36; note <= 96; note += (mi < 12 ? 1 : 7))
        {
            for (int mode = 0; mode < 4; ++mode)
                for (bool targets : { false, true })
                    for (bool without : { false, true })
                    {
                        ++cases;
                        const vm::scale::Voices v = ch::voices (note, x, mask, (vm::ChordMode) mode, targets, without);
                        const uint16_t target = mode == 0 ? x.pentaMask
                                              : (mode == 1 || ! targets || x.chordMask == 0 ? x.scaleMask : x.chordMask);
                        std::string why;
                        if (v.count > vm::scale::kMaxVoices)
                            why = "too many voices";
                        bool hasPlayed = false;
                        for (int i = 0; i < v.count && why.empty(); ++i)
                        {
                            const int n = v.notes[i];
                            if (n < 0 || n > 127)
                                why = "outside 0..127";
                            else if (i > 0 && n <= v.notes[i - 1])
                                why = "not sorted or not distinct";
                            else if (n == note)
                                hasPlayed = true;
                            else if ((n - note) % 12 != 0 && ((target | x.scaleMask) >> (n % 12) & 1) == 0)
                                why = "a voice neither in the target set nor in the scale";
                        }
                        if (why.empty() && hasPlayed && without)
                            why = "the played note with withoutPlayedNote";
                        if (why.empty() && ! without && ((mask >> vm::scale::kMaskOffset) & 1) && ! hasPlayed)
                            why = "the played note is missing";
                        // every voice keeps its side of the played note: no more voices below (above) it than
                        // the template has distances below (above) 0
                        int below = 0, above = 0, templBelow = 0, templAbove = 0;
                        for (int i = 0; i < v.count; ++i)
                        {
                            below += v.notes[i] < note ? 1 : 0;
                            above += v.notes[i] > note ? 1 : 0;
                        }
                        for (int d = -24; d <= 24; ++d)
                            if ((mask >> (d + vm::scale::kMaskOffset)) & 1)
                            {
                                templBelow += d < 0 ? 1 : 0;
                                templAbove += d > 0 ? 1 : 0;
                            }
                        if (why.empty() && (below > templBelow || above > templAbove))
                            why = "a voice crossed the played note";
                        if (! why.empty() && ++failures <= 8)
                            check (false, "voices (%d, %s %s, mask %llX, mode %d, targets %d, without %d) = %s: %s", note, ctName (x.chord).c_str(),
                                   ctScale (x).c_str(), (unsigned long long) mask, mode, (int) targets, (int) without, ctVoices (v).c_str(), why.c_str());
                    }
        }
    }
    check (failures == 0, "%d of %d voice cases failed", failures, cases);

    // octave voicings (presets 7 .. 11) never move: the same as 2.0's voices, in every mode
    for (int preset = 7; preset <= 11; ++preset)
        for (const ch::Context& x : contexts)
            for (int note = 24; note <= 120; ++note)
                for (int mode = 0; mode < 4; ++mode)
                    for (bool without : { false, true })
                    {
                        const vm::scale::Voices a = ch::voices (note, x, vm::scale::presetMask (preset), (vm::ChordMode) mode, true, without);
                        const vm::scale::Voices b = vm::scale::voices (note, 0, 0, vm::scale::presetMask (preset), true, without);
                        if (ctVoices (a) != ctVoices (b))
                        {
                            check (false, "octave voicing %d, note %d, mode %d: %s, 2.0 gives %s", preset, note, mode, ctVoices (a).c_str(), ctVoices (b).c_str());
                            break;
                        }
                    }
}

//==============================================================================
// 9.5 The chord keyboard, hop by hop at 750 hops/s
struct ChordRigT
{
    vm::ChordTracker tracker;
    vm::ChordTracker::Config cfg;
    int hops = 0;
    uint32_t lastSerial = 0;
    int serialChanges = 0;

    ChordRigT() { tracker.prepare (750.0); }

    static vm::MidiEvent msg (int status, int channel, int d1, int d2)
    {
        vm::MidiEvent e;
        e.size = 3;
        e.bytes[0] = (uint8_t) (status | ((channel - 1) & 0x0F));
        e.bytes[1] = (uint8_t) d1;
        e.bytes[2] = (uint8_t) d2;
        return e;
    }
    static vm::MidiEvent on (int note, int channel = 1)   { return msg (0x90, channel, note, 90); }
    static vm::MidiEvent off (int note, int channel = 1)  { return msg (0x80, channel, note, 0); }
    static vm::MidiEvent pedal (bool down, int channel = 1) { return msg (0xB0, channel, 64, down ? 127 : 0); }

    /** One hop: the messages, then advance(). */
    void hop (std::initializer_list<vm::MidiEvent> events = {})
    {
        for (const vm::MidiEvent& e : events)
            tracker.midi (e);
        tracker.advance (cfg);
        ++hops;
        if (tracker.context().serial != lastSerial)
            ++serialChanges;
        lastSerial = tracker.context().serial;
    }
    void hops_ (int n) { for (int i = 0; i < n; ++i) hop(); }

    const vm::chord::Context& ctx() const { return tracker.context(); }
    std::string chordName() const         { return ctx().hasChord ? ctName (ctx().chord) : "-"; }

    /** Strikes the notes at once and lets the strike complete. */
    void strike (std::initializer_list<int> notes, int channel = 1)
    {
        for (int n : notes)
            tracker.midi (on (n, channel));
        hops_ (12);
    }
    void release (std::initializer_list<int> notes, int channel = 1)
    {
        for (int n : notes)
            tracker.midi (off (n, channel));
        hops_ (35);
    }
    bool held (int note) const
    {
        uint32_t w[4];
        tracker.heldKeys (w);
        return ((w[note / 32] >> (note % 32)) & 1u) != 0;
    }
    int heldCount() const
    {
        uint32_t w[4];
        tracker.heldKeys (w);
        int n = 0;
        for (uint32_t x : w)
            for (; x != 0; x &= x - 1)
                ++n;
        return n;
    }
};

void chordTrackerTests()
{
    namespace ch = vm::chord;
    const int c3 = 48, e3 = 52, g3 = 55, f3 = 53, a3 = 57, bb3 = 58, d3 = 50, fs3 = 54, b2 = 47, cs3 = 49;

    {   // limits at 750 hops/s, and at another rate
        ChordRigT r;
        check (r.ctx().serial == 0 && ! r.ctx().active, "a new tracker has no chord");
        r.hop();
        check (! r.ctx().active && ! r.ctx().hasChord && r.ctx().scaleType == ScaleType::Ionian && r.ctx().scaleRoot == 0,
               "before the first chord: the start key, found %s", ctScale (r.ctx()).c_str());
    }
    {   // three keys 0, 4, 8 ms apart: one commit 12 ms after the last, never an intermediate chord
        ChordRigT r;
        r.hop();
        const uint32_t before = r.ctx().serial;
        int firstChordHop = -1, gatherHops = 0;
        for (int h = 0; h < 40; ++h)
        {
            if (h == 0) r.hop ({ ChordRigT::on (c3) });
            else if (h == 3) r.hop ({ ChordRigT::on (e3) });
            else if (h == 6) r.hop ({ ChordRigT::on (g3) });
            else r.hop();
            if (r.ctx().gathering)
                ++gatherHops;
            if (r.ctx().hasChord && firstChordHop < 0)
                firstChordHop = h;
            check (! r.ctx().hasChord || r.chordName() == "C", "hop %d: intermediate chord %s", h, r.chordName().c_str());
            check (r.ctx().gathering == (h < 15), "hop %d: gathering %d", h, (int) r.ctx().gathering);
        }
        check (firstChordHop == 15, "the chord came at hop %d, expected 15 (12 ms after the last key at hop 6)", firstChordHop);
        check (r.ctx().serial - before == 2, "serial changed %u times, expected 2 (gathering begins, the chord)", r.ctx().serial - before);
        check (gatherHops == 15 && r.ctx().active && r.ctx().scaleType == ScaleType::Ionian, "gathering %d hops; scale %s", gatherHops, ctScale (r.ctx()).c_str());
    }
    {   // keys 10 ms apart forever: the commit comes 35 ms after the first
        ChordRigT r;
        r.hop();
        const int notes[] = { 36, 40, 43, 46, 50, 53, 57, 60 - 12 + 7 };
        int commitHop = -1, k = 0;
        for (int h = 0; h < 30; ++h)
        {
            if (h % 15 == 0 || h % 15 == 8)   // 7 or 8 hops apart: 9.3 / 10.7 ms
                r.hop ({ ChordRigT::on (notes[k++ % 8]) });
            else
                r.hop();
            if (commitHop < 0 && r.ctx().hasChord)
                commitHop = h;
        }
        check (commitHop == 26, "a strike that never goes quiet was committed at hop %d, expected 26 (35 ms)", commitHop);
    }
    {   // two strikes 60 ms apart: two commits
        ChordRigT r;
        r.hop();
        r.hop ({ ChordRigT::on (c3), ChordRigT::on (e3), ChordRigT::on (g3) });
        r.hops_ (44);
        check (r.chordName() == "C", "first strike: %s", r.chordName().c_str());
        r.hop ({ ChordRigT::off (c3), ChordRigT::off (e3), ChordRigT::off (g3), ChordRigT::on (41), ChordRigT::on (45), ChordRigT::on (c3) });
        r.hops_ (8);
        check (r.chordName() == "C" && r.ctx().gathering, "second strike gathering: %s", r.chordName().c_str());
        r.hop();
        check (r.chordName() == "F" && ! r.ctx().gathering, "second strike committed after 9 hops: %s", r.chordName().c_str());
    }
    {   // the split: keys at and above it do not count; the whole keyboard counts them; a split change applies at once
        ChordRigT r;
        r.hop();
        r.strike ({ 60, 64, 67 });
        check (! r.ctx().active && ! r.ctx().gathering, "C4 E4 G4 above the split started a chord");
        check (r.held (60) && r.held (64), "keys above the split are still shown as held");
        r.cfg.split = 72;
        r.hop();
        check (r.chordName() == "C", "split raised to C5: the held keys are taken at once, found %s", r.chordName().c_str());
        ChordRigT w;
        w.cfg.wholeKeyboard = true;
        w.hop();
        w.strike ({ 72, 76, 79 });
        check (w.chordName() == "C", "whole keyboard: C5 E5 G5 is C, found %s", w.chordName().c_str());
        w.cfg.wholeKeyboard = false;
        w.cfg.split = 60;
        w.hop();
        check (w.chordName() == "C", "the range shrinks under the held keys: the latched chord stays, found %s", w.chordName().c_str());
    }
    {   // pedal: released keys stay held; pedal up: 40 ms later the latch keeps the chord
        ChordRigT r;
        r.hop();
        r.hop ({ ChordRigT::pedal (true) });
        r.strike ({ c3, e3, g3 });
        r.release ({ c3, e3, g3 });
        check (r.held (c3) && r.held (e3) && r.held (g3) && r.chordName() == "C", "keys under the pedal are held");
        r.hop ({ ChordRigT::pedal (false) });
        check (! r.held (c3) && r.heldCount() == 0, "pedal up: nothing held");
        r.hops_ (40);
        check (r.chordName() == "C" && r.ctx().hasChord, "latch: the chord stays after keys and pedal are up, found %s", r.chordName().c_str());
    }
    {   // latch off: nothing held means the key only
        ChordRigT r;
        r.cfg.latch = false;
        r.hop();
        r.strike ({ c3 + 2, f3 + 1, a3 });   // D F# A
        check (r.chordName() == "D", "D major struck: %s", r.chordName().c_str());
        for (int n : { c3 + 2, f3 + 1, a3 })
            r.tracker.midi (ChordRigT::off (n));
        r.hops_ (30);
        check (r.ctx().hasChord, "latch off: the chord stays for 40 ms after the release");
        r.hop();
        check (! r.ctx().hasChord && r.ctx().chordMask == 0 && r.ctx().scaleType == ScaleType::Ionian && r.ctx().scaleRoot == r.ctx().keyTonic
                   && r.ctx().pentaMask == ctMask ({ 0, 2, 4, 7, 9 }) && r.ctx().active,
               "latch off, all up: the key only (C Ionian), found %s, chord mask %s", ctScale (r.ctx()).c_str(), ctMaskText (r.ctx().chordMask).c_str());
    }
    for (bool latch : { true, false })
    {   // a staccato chord, released inside the gather window: committed, then the latch decides 40 ms later
        ChordRigT r;
        r.cfg.latch = latch;
        r.hop();
        r.hop ({ ChordRigT::on (c3), ChordRigT::on (e3), ChordRigT::on (g3) });
        r.hops_ (4);
        r.hop ({ ChordRigT::off (c3), ChordRigT::off (e3), ChordRigT::off (g3) });
        r.hops_ (8);
        check (r.chordName() == "C" && r.heldCount() == 0, "staccato C, latch %d: committed from the struck keys, found %s", (int) latch,
               r.chordName().c_str());
        r.hops_ (30);
        check (r.ctx().hasChord == latch, "staccato C, latch %d: 40 ms later hasChord %d", (int) latch, (int) r.ctx().hasChord);
    }
    {   // latch switched off while nothing is held: no chord at once
        ChordRigT r;
        r.hop();
        r.strike ({ c3, e3, g3 });
        r.release ({ c3, e3, g3 });
        check (r.ctx().hasChord, "latched");
        r.cfg.latch = false;
        r.hop();
        check (! r.ctx().hasChord, "latch switched off with nothing held: the chord goes");
    }
    {   // the pedal is global: channel 2's pedal holds channel 1's keys; one of two pedals up changes nothing
        ChordRigT r;
        r.hop();
        r.hop ({ ChordRigT::pedal (true, 2) });
        r.strike ({ c3, e3, g3 }, 1);
        r.release ({ c3, e3, g3 }, 1);
        check (r.held (c3) && r.held (g3), "pedal on channel 2 holds the notes of channel 1");
        r.hop ({ ChordRigT::pedal (true, 1) });
        r.hop ({ ChordRigT::pedal (false, 1) });
        check (r.held (c3) && r.held (e3), "pedal down on 1 and 2, up on 1: still held");
        r.hop ({ ChordRigT::pedal (false, 2) });
        check (! r.held (c3) && r.heldCount() == 0, "both pedals up: released");
    }
    {   // a newly struck chord wins over left-over keys
        ChordRigT r;
        r.hop();
        r.hop ({ ChordRigT::pedal (true) });
        r.strike ({ c3, e3, g3 });
        r.release ({ c3, e3, g3 });
        r.strike ({ 41, 45, c3 });   // F2 A2 C3
        check (r.chordName() == "F/C" || r.chordName() == "F", "pedal-held C E G + struck F A C: %s", r.chordName().c_str());
        check (r.ctx().chord.root == cF && r.ctx().chord.quality == Quality::Major, "pedal-held C E G + struck F A C: F major");
    }
    {
        ChordRigT r;
        r.hop();
        r.strike ({ c3, e3, g3 });
        r.strike ({ bb3 });
        check (r.chordName() == "C7", "held C E G + struck Bb: %s", r.chordName().c_str());
    }
    {   // a stuck D (its note-off lost), then C E G: C
        ChordRigT r;
        r.hop();
        r.strike ({ d3 });
        r.strike ({ c3, e3, g3 });
        check (r.chordName() == "C" && r.ctx().scaleType == ScaleType::Ionian, "stuck D + struck C E G: %s %s", r.chordName().c_str(), ctScale (r.ctx()).c_str());
    }
    {   // a stuck F#: C, and Ionian (the stuck key is not a played #11)
        ChordRigT r;
        r.hop();
        r.strike ({ fs3 });
        check (! r.ctx().active, "a single F# in C is no chord");
        r.strike ({ c3, e3, g3 });
        check (r.chordName() == "C" && r.ctx().scaleType == ScaleType::Ionian, "stuck F# + struck C E G: %s %s (expected C Ionisch, not Lydisch)",
               r.chordName().c_str(), ctScale (r.ctx()).c_str());
    }
    {   // one and two keys
        ChordRigT r;
        r.hop();
        r.strike ({ 43, 47, 50 });   // G2 B2 D3
        r.release ({ 43, 47, 50 });
        check (r.chordName() == "G", "G");
        r.strike ({ c3 });
        check (r.chordName() == "C" && r.ctx().chord.bass == cC, "a single C after G: the triad of C, found %s", r.chordName().c_str());
        r.release ({ c3 });
        r.strike ({ e3 });
        check (r.chordName() == "C/E", "a single E under C: C over E, found %s", r.chordName().c_str());
        r.release ({ e3 });
        r.strike ({ b2 });
        check (r.chordName() == "C/E", "a single B (the diminished degree): kept, found %s", r.chordName().c_str());
        r.release ({ b2 });
        r.strike ({ cs3 });
        check (r.chordName() == "C/E", "a single C# (not in the key): kept, found %s", r.chordName().c_str());
        r.release ({ cs3 });
        r.strike ({ c3, g3 });
        check (r.chordName() == "C/E", "C G under C: part of the chord, kept, found %s", r.chordName().c_str());
        r.release ({ c3, g3 });
        r.strike ({ e3, g3 });
        check (r.chordName() == "C/E", "E G under C: part of the chord, kept, found %s", r.chordName().c_str());
        r.release ({ e3, g3 });
        r.strike ({ d3, f3 });
        check (r.chordName() == "Dm", "D F under C: Dm, found %s", r.chordName().c_str());
        ChordRigT fresh;
        fresh.hop();
        fresh.strike ({ e3, g3 });
        check (fresh.chordName() == "Em", "E G with no chord before: Em, found %s", fresh.chordName().c_str());
        fresh.release ({ e3, g3 });
        fresh.strike ({ b2, f3 });
        check (fresh.chordName() == "Em", "B F: no chord, Em kept, found %s", fresh.chordName().c_str());
    }
    {   // shrinking: C7, B-flat released: C after 40 ms; down to one note: kept
        ChordRigT r;
        r.hop();
        r.strike ({ c3, e3, g3, bb3 });
        check (r.chordName() == "C7", "C7");
        const int tonic = r.ctx().keyTonic;
        r.hop ({ ChordRigT::off (bb3) });
        r.hops_ (29);
        check (r.chordName() == "C7", "39 ms after the release: still C7");
        r.hop();
        check (r.chordName() == "C" && r.ctx().keyTonic == tonic, "40 ms after the release: C, found %s", r.chordName().c_str());
        r.release ({ e3, g3 });
        check (r.chordName() == "C", "down to one key: kept, found %s", r.chordName().c_str());
    }
    {   // all notes off, all sound off, reset controllers, 0xFF and keysUp: keys gone, the latched chord stays
        for (int which = 0; which < 5; ++which)
        {
            ChordRigT r;
            r.hop();
            r.hop ({ ChordRigT::pedal (true, 3) });
            r.strike ({ c3, e3, g3 }, 3);
            r.tracker.midi (ChordRigT::off (c3, 3));
            if (which == 0) r.tracker.midi (ChordRigT::msg (0xB0, 3, 123, 0));
            if (which == 1) r.tracker.midi (ChordRigT::msg (0xB0, 3, 120, 0));
            if (which == 2) r.tracker.midi (ChordRigT::msg (0xB0, 3, 121, 0));
            if (which == 3) { vm::MidiEvent e; e.size = 1; e.bytes[0] = 0xFF; r.tracker.midi (e); }
            if (which == 4) r.tracker.keysUp();
            const char* names[] = { "CC 123", "CC 120", "CC 121", "0xFF", "keysUp()" };
            if (which == 2)
                check (! r.held (c3) && r.held (e3) && r.held (g3), "%s: the pedal of the channel is up, the keys still down stay", names[which]);
            else
                check (r.heldCount() == 0, "%s: %d keys still held", names[which], r.heldCount());
            r.hops_ (60);
            check (r.chordName() == "C", "%s: the latched chord stays, found %s", names[which], r.chordName().c_str());
        }
        ChordRigT r;
        r.hop();
        r.strike ({ c3, e3, g3 });
        r.tracker.midi (ChordRigT::msg (0xB0, 2, 123, 0));
        check (r.heldCount() == 3, "CC 123 on another channel changes nothing");
    }
    {   // reset: the start key again; the first chord ever flips `active` and the serial
        ChordRigT r;
        r.cfg.homeRoot = cD;
        r.hop();
        const uint32_t s0 = r.ctx().serial;
        r.strike ({ 45, 49, 52 });   // A2 C#3 E3: A major in D
        check (r.ctx().active && r.ctx().serial != s0 && r.chordName() == "A", "first chord: active, serial changed");
        r.tracker.reset();
        check (! r.ctx().active && ! r.ctx().hasChord && r.ctx().scaleRoot == cD && r.ctx().scaleType == ScaleType::Ionian && r.heldCount() == 0,
               "reset: back to the start key D, found %s", ctScale (r.ctx()).c_str());
        r.hop();
        check (! r.ctx().active, "reset: no chord at the next hop");
    }
    {   // a new start key re-seeds the key context and gives the chord in force its scale there
        ChordRigT r;
        r.cfg.homeRoot = cG;
        r.hop();
        r.strike ({ c3, e3, g3 });
        check (r.chordName() == "C" && ctScale (r.ctx()) == "C Lydisch", "C in G: %s", ctScale (r.ctx()).c_str());
        r.cfg.homeRoot = cC;
        r.hop();
        check (ctScale (r.ctx()) == "C Ionisch" && r.ctx().keyTonic == cC, "start key changed to C: %s at once", ctScale (r.ctx()).c_str());
        ChordRigT n;
        n.hop();
        n.cfg.homeRoot = cA;
        n.cfg.homeMode = 5;
        n.hop();
        check (! n.ctx().active && n.ctx().scaleRoot == cA && n.ctx().scaleType == ScaleType::Aeolian && n.ctx().keyTonic == cC,
               "no chord yet, start key A minor: %s", ctScale (n.ctx()).c_str());
    }
    {   // the tracker follows a progression with the same key context as the chord functions
        ChordRigT r;
        r.hop();
        const int prog[][3] = { { 48, 52, 55 }, { 45, 48, 52 }, { 53, 57, 48 }, { 55, 59, 50 }, { 50, 54, 57 }, { 55, 59, 50 }, { 52, 55, 59 },
                                { 48, 52, 55 }, { 50, 54, 57 }, { 55, 59, 50 }, { 47, 50, 54 }, { 52, 55, 59 } };
        std::string keys;
        for (const auto& c : prog)
        {
            r.hop ({ ChordRigT::on (c[0]), ChordRigT::on (c[1]), ChordRigT::on (c[2]) });
            r.hops_ (20);
            r.hop ({ ChordRigT::off (c[0]), ChordRigT::off (c[1]), ChordRigT::off (c[2]) });
            r.hops_ (5);
            keys += kCtNames[r.ctx().keyTonic];
        }
        check (keys == "CCCCCCCCCCGG", "C -> G through the tracker: key context %s, expected CCCCCCCCCCGG", keys.c_str());
    }

    // random MIDI streams: the held keys equal a plain model after every message
    std::mt19937 rng (6150);
    int mismatches = 0;
    for (int stream = 0; stream < 1000 && mismatches < 5; ++stream)
    {
        ChordRigT r;
        r.cfg.split = std::uniform_int_distribution<int> (24, 96) (rng);
        r.cfg.latch = stream % 2 == 0;
        bool down[16][128] = {}, sus[16][128] = {}, ped[16] = {};
        const int length = std::uniform_int_distribution<int> (20, 300) (rng);
        for (int m = 0; m < length; ++m)
        {
            const int kind = std::uniform_int_distribution<int> (0, 99) (rng);
            const int chn = std::uniform_int_distribution<int> (1, stream % 3 == 0 ? 16 : 2) (rng);
            const int note = std::uniform_int_distribution<int> (0, 127) (rng) % (stream % 4 == 0 ? 128 : 24) + (stream % 4 == 0 ? 0 : 40);
            vm::MidiEvent e;
            const int c = chn - 1;
            bool anyPedal = false;
            for (bool p : ped) anyPedal = anyPedal || p;
            if (kind < 40)       { e = ChordRigT::on (note, chn); down[c][note] = true; sus[c][note] = false; }
            else if (kind < 75)  { e = ChordRigT::off (note, chn); if (down[c][note] && anyPedal) sus[c][note] = true; down[c][note] = false; }
            else if (kind < 80)  { e = ChordRigT::msg (0x90, chn, note, 0); if (down[c][note] && anyPedal) sus[c][note] = true; down[c][note] = false; }
            else if (kind < 90)
            {
                const bool d = kind < 85;
                e = ChordRigT::pedal (d, chn);
                ped[c] = d;
                bool any = false;
                for (bool p : ped) any = any || p;
                if (! any)
                    for (auto& row : sus) for (bool& b : row) b = false;
            }
            else if (kind < 93)  { e = ChordRigT::msg (0xB0, chn, kind == 90 ? 120 : 123, 0); for (int k = 0; k < 128; ++k) down[c][k] = sus[c][k] = false; }
            else if (kind < 95)
            {
                e = ChordRigT::msg (0xB0, chn, 121, 0);
                ped[c] = false;
                bool any = false;
                for (bool p : ped) any = any || p;
                if (! any)
                    for (auto& row : sus) for (bool& b : row) b = false;
            }
            else if (kind < 96)  { e.size = 1; e.bytes[0] = 0xFF; for (auto& row : down) for (bool& b : row) b = false; for (auto& row : sus) for (bool& b : row) b = false; for (bool& p : ped) p = false; }
            else                 { e = ChordRigT::msg (0xE0, chn, 0, 64); }   // ignored

            r.tracker.midi (e);
            if (std::uniform_int_distribution<int> (0, 2) (rng) == 0)
                r.hop();

            uint32_t w[4];
            r.tracker.heldKeys (w);
            bool anyPedal2 = false;
            for (bool p : ped) anyPedal2 = anyPedal2 || p;
            for (int k = 0; k < 128; ++k)
            {
                bool expect = false;
                for (int cc = 0; cc < 16; ++cc)
                    expect = expect || down[cc][k] || (sus[cc][k] && anyPedal2);
                const bool found = ((w[k / 32] >> (k % 32)) & 1u) != 0;
                if (found != expect && ++mismatches <= 5)
                    check (false, "random stream %d, message %d: key %d held %d, the model says %d", stream, m, k, (int) found, (int) expect);
            }
            const vm::chord::Context& x = r.ctx();
            if (x.hasChord && ((x.scaleMask & x.chordMask) != x.chordMask || (x.pentaMask & ~x.scaleMask) != 0) && ++mismatches <= 5)
                check (false, "random stream %d: chord %s outside its scale %s", stream, ctName (x.chord).c_str(), ctScale (x).c_str());
        }
        r.hops_ (60);
        if (! r.cfg.latch && r.heldCount() == 0 && r.ctx().hasChord && ++mismatches <= 5)
            check (false, "random stream %d: latch off, nothing held, but still a chord %s", stream, r.chordName().c_str());
    }
    check (mismatches == 0, "%d mismatches in the random streams", mismatches);
}
