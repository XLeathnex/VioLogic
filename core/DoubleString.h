// ViolinMIDI core - two strings at once (2.2 beta, Settings::doubleString).
//
// One pickup carries every string, so a double stop arrives as one signal with
// two harmonic series in it. About every 11 ms a spectrum of the last 85 ms
// (170 ms with strings below C3) is searched for the strongest harmonic series
// (the first note). Its partials are then set aside, and the strongest series
// among the rest must stand on partials of its own, about as strong as the
// first note's, to count as a second note (a neighbouring string ringing along
// is weaker). An octave or twelfth above the first note has no partials of its
// own and is not found: its octave voices would double the first note's anyway.
//
// The engine keeps its single-note path for the main note (tracker and output
// stage, with all their settings). This class decides which second note the
// player sounds; the output stage sends it (OutputStage R10: main channel,
// octave voices on the harmony channel, key filter, freeze, duplicates).
//
// Runs only while doubleString is on; allocates in prepare() only.
#pragma once

#include "Types.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vm
{

class DoubleString
{
public:
    static constexpr int kMaxFft = 2048;     ///< at about 11 to 12 kHz
    static constexpr int kMaxPeaks = 64;
    static constexpr int kMaxEventsPerHop = 16;   ///< the stage's second note and its voices, off and on (R10)

    /** The distances double-string mode plays: whole octaves (and the note itself). */
    static constexpr uint64_t kOctaveBits = scale::maskBit (-24) | scale::maskBit (-12) | scale::maskBit (0)
                                          | scale::maskBit (12) | scale::maskBit (24);

    /** What one analysis found: 0, 1 or 2 notes, the strongest first. */
    struct Pitches
    {
        int   count = 0;
        float pitch[2] = {};      ///< fractional MIDI notes
        float salience[2] = {};
        float ownDb[2] = {};      ///< the strongest partial of its own, dB under the strongest of all
    };

    /** The main note as the output stage has it, once per hop. */
    struct Main
    {
        bool sounding = false;     ///< a main note sounds and the player is playing
        int  note = -1;            ///< the main note sent
        int  trackerNote = -1;     ///< the note the tracker hears (before key filter or sustain)
    };

    /** `sampleRate`: the engine's analysis rate (44.1 or 48 kHz). Allocates. */
    void prepare (double sampleRate);

    /** History and notes forgotten, nothing sent. */
    void reset() noexcept;

    /** One hop of the analysis signal. With `analyse` false only the history
        fills. Returns true when an analysis is complete (see pitches()); it is spread
        over two hops, so no single hop carries all of it. */
    bool push (const float* x, int n, const Settings& s, bool analyse) noexcept;
    const Pitches& pitches() const noexcept { return found; }
    /** Analyses made since prepare() (tests: none while the mode is off). */
    long long analyses() const noexcept { return analysisCount; }

    /** The same two notes in the last analyses in a row: the double stop, lower note
        first. The engine hands the tracker one of them when it hears neither (two
        strings of equal strength have no clear single period). */
    bool stablePair (float& lower, float& upper) const noexcept;

    /** 2.3: the lowest note found has stayed the same for the last analyses, and `estimate` (the
        period detector's note) is one of the notes found: the spectrum confirms it. A double stop
        lowers the clarity of the single period, so the tracker would not start on it otherwise. */
    bool confirms (float estimate) const noexcept;
    /** 2.3: `estimate` lies far under the stable notes found, at their common subharmonic (what a
        period detector hears in a double stop); `lowest` is then the lowest note found. */
    bool underneath (float estimate, float& lowest) const noexcept;

    /** `note` lies a whole-number ratio (2 to 8) under both notes of a pair: their common
        subharmonic, which a period detector hears in two strings of equal strength. */
    static bool subharmonic (float note, float lower, float upper) noexcept;

    /** Follows the second note, once per hop after the output stage. note2() is
        what the engine hands the stage before its next hop (OutputStage::setSecondNote);
        the stage decides whether it is sent. Sends nothing itself. */
    void follow (const Main& main) noexcept;

    /** The second note is forgotten (the stage ended it); the analysis goes on. */
    void forget() noexcept;

    bool  sounding() const noexcept { return second >= 0; }
    int   note2() const noexcept    { return second; }
    float pitch2() const noexcept   { return second >= 0 ? secondPitch : 0.0f; }

    /** The settings the main path runs with in double-string mode: only the
        octave voices of the voicing, counted in semitones from the fixed key
        (chord modes locked), jump guard and glissando lock off (the audio
        octaves follow the signal, so the MIDI octaves must not hold). */
    static Settings restrict (const Settings& s) noexcept;

    /** The octave voices for the OctaveShifter: bit i for OctaveShifter::kShiftSemis[i] (-24, -12, +12, +24). */
    static unsigned octaveShifts (const Settings& s) noexcept;

    /** The voicing holds the note itself and rootInHarmony is on. */
    static bool rootVoice (const Settings& s) noexcept;

private:
    struct Peak { float hz, db, sal; };
    struct Fit
    {
        float    f0 = 0.0f, score = -1.0e9f, refined = 0.0f, ownDb = -200.0f;
        int      hits = 0, fresh = 0, freshLow = 0, harmonics = 0;
        uint64_t used = 0;                       ///< bit per peak
        float    salience[12] = {};              ///< per harmonic, 0 where none was found
    };

    // One analysis in steps: the first half of the FFT, the rest of it with the spectrum's peaks
    // (both in the hop it begins), the first note's sieve and the second note's (the next hop).
    static constexpr int kStages = 4;
    static constexpr int kSplitLen = 64;   // FFT butterflies up to this length in analyseBegin(), the rest in the first step

    bool  analyseBegin (const Settings& s) noexcept;   // true when the analysis is complete
    bool  analyseStep() noexcept;
    bool  finish() noexcept;
    Fit   fit (float f0, uint64_t explained, float shared) const noexcept;
    Fit   fitRefined (float f0, uint64_t explained, float shared) const noexcept;
    void  fftReorder (int n) noexcept;
    void  fftStages (int n, int fromLen, int toLen) noexcept;

    // analysis
    double fs = 48000.0, fsD = 12000.0;
    int    decim = 4, decimPhase = 0;
    float  decimSum = 0.0f;
    std::vector<float> ring, window, re, im, cosT, sinT, db;
    int    ringPos = 0, filled = 0, sinceAnalysis = 0, step = 128;
    Peak   peaks[kMaxPeaks];
    int    peakCount = 0;
    float  fLo = 50.0f, fHi = 2000.0f, fTop = 4500.0f, binHz = 6.0f;
    Pitches found, work;       // the last complete analysis, the one under way
    int    stage = 0;          // the next step of an analysis under way, 0 = none
    int    fftN = kMaxFft, lowestA = 34, highestA = 96, candidateCount = 0;
    float  a4A = 440.0f, maxDb = -200.0f;
    float  candidates[4 * kMaxPeaks] = {};
    Fit    firstFit;
    bool   fresh = false;      // an analysis since the last follow()
    long long analysisCount = 0;
    int    pairAgree = 0;      // analyses in a row with the same two notes
    int    pairNotes[2] = { -1, -1 };
    int    lowAgree = 0, lowNote = -1;   // 2.3: analyses in a row with the same lowest note
    int    openNotes[8] = {}, openCount = 0, openFor = -1;   // 2.3: the open strings (level rule)

    int    lastMain = -1, oldMain = -1, oldMainAge = 1000;   // 2.3: the main note before the last change

    bool  isOpen (float note) const noexcept;   // 2.3
    int   windowAnalyses() const noexcept;      // 2.3

    // the second note
    int   second = -1;            // the second note the player sounds, or -1
    float secondPitch = 0.0f;
    int   pending = -1, agree = 0, misses = 0;
    float pendingPitch = 0.0f;
};

} // namespace vm
