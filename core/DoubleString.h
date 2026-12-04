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
// stage, with all their settings) and adds the second note as a note of its
// own on the main channel, with its octave voices on the harmony channel.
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
    static constexpr int kMaxEventsPerHop = 16;   ///< second note and its voices, off and on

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
        const int* harmony = nullptr;   ///< the stage's harmony notes now
        int  harmonyCount = 0;
    };

    /** `sampleRate`: the engine's analysis rate (44.1 or 48 kHz). Allocates. */
    void prepare (double sampleRate);

    /** History and notes forgotten, nothing sent. */
    void reset() noexcept;

    /** One hop of the analysis signal. With `analyse` false only the history
        fills. Returns true when a new analysis was made (see pitches()). */
    bool push (const float* x, int n, const Settings& s, bool analyse) noexcept;
    const Pitches& pitches() const noexcept { return found; }
    /** Analyses made since prepare() (tests: none while the mode is off). */
    long long analyses() const noexcept { return analysisCount; }

    /** The same two notes in the last analyses in a row: the double stop, lower note
        first. The engine hands the tracker one of them when it hears neither (two
        strings of equal strength have no clear single period). */
    bool stablePair (float& lower, float& upper) const noexcept;

    /** The second note and its octave voices, once per hop after the output
        stage. `stageStart`: where this hop's events of the stage begin in `out`;
        a note of the stage that collides with one held here ends it first. */
    void midi (const Settings& s, const Main& main, int offset, MidiEventList& out, size_t stageStart) noexcept;

    /** Every note this class holds ends (note-offs into `out`). */
    void end (int offset, MidiEventList& out) noexcept;

    bool  sounding() const noexcept { return second >= 0 || voiceCount > 0; }
    int   note2() const noexcept    { return second; }
    float pitch2() const noexcept   { return second >= 0 ? secondPitch : 0.0f; }

    /** The settings the main path runs with in double-string mode: only the
        octave voices of the voicing, counted in semitones from the fixed key
        (chord modes locked), jump guard off. */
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

    void  analyse (const Settings& s) noexcept;
    Fit   fit (float f0, uint64_t explained, float shared) const noexcept;
    Fit   fitRefined (float f0, uint64_t explained, float shared) const noexcept;
    void  fft (int n) noexcept;
    void  learnStage (const MidiEventList& out, size_t from) noexcept;
    void  noteOff (int channel, int note, int offset, MidiEventList& out, size_t from) noexcept;
    static void noteOn (int channel, int note, int velocity, int offset, MidiEventList& out) noexcept;

    // analysis
    double fs = 48000.0, fsD = 12000.0;
    int    decim = 4, decimPhase = 0;
    float  decimSum = 0.0f;
    std::vector<float> ring, window, re, im, cosT, sinT, db;
    int    ringPos = 0, filled = 0, sinceAnalysis = 0, step = 128;
    Peak   peaks[kMaxPeaks];
    int    peakCount = 0;
    float  fLo = 50.0f, fHi = 2000.0f, fTop = 4500.0f, binHz = 6.0f;
    Pitches found;
    bool   fresh = false;      // an analysis since the last midi()
    long long analysisCount = 0;
    int    pairAgree = 0;      // analyses in a row with the same two notes
    int    pairNotes[2] = { -1, -1 };

    // the second note
    int   second = -1;            // sounding on the main channel, or -1
    float secondPitch = 0.0f;
    int   pending = -1, agree = 0, misses = 0;
    float pendingPitch = 0.0f;
    int   voices[5] = {};         // its octave voices on the harmony channel
    int   voiceCount = 0;
    int   mainChannel = 0, harmonyChannel = 1;
    int   mainVelocity = 100, harmonyVelocity = 85;
    bool  harmonyKnown = false;
    bool  stageMain[128] = {}, stageHarmony[128] = {};   // what the stage holds on those channels
};

} // namespace vm
