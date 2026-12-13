// ViolinMIDI core - Auto-Scale (2.4): the key and scale of the notes just played,
// for the harmony voices (Settings::harmonySource == HarmonySource::AutoScale).
//
// What it hears: the tracker's notes, before the key filter of the output stage
// (a filter on the key found must not be able to lock that key). Each note counts
// with its duration and its accent (the level at its start against the notes
// before it) into a pitch-class histogram of the last Settings::autoScaleNotes
// notes (8 .. 16); older notes of the window weigh a little less.
//
// The keys: 12 roots x Dur, natürlich Moll, Dorisch, Mixolydisch, harmonisch
// Moll, melodisch Moll (kModes). A key's score is
//   - how much of the window's weight lies in its scale,
//   - how the weight sits on its tonic, fifth and third (a key profile per mode),
//   - tonic evidence: notes a phrase ends on (a rest follows), starts with, long
//     notes and the lowest note of the window, on its root (a little on its fifth).
// Modes that share one set of notes (C-Dur, a-Moll, D-Dorisch, G-Mixolydisch) are
// told apart by the last two only; for the harmony they are the same (the voices
// count steps in that set of notes).
//
// Confidence (0 .. 1): a softmax over the scores; the confidence of a key is the
// share of all keys with its set of notes (how sure the notes of the scale are).
//
// Hysteresis: the key in force changes only when another key
//   - has at least Settings::autoScaleConfidence,
//   - beats the key in force (which gets a small bonus) by kMargin,
//   - and, if its notes differ, at least two notes of the window are its own
//     (in it, not in the key in force) with some duration between them,
// at two decisions in a row that belong to different notes. Decisions are made
// when a note starts and when a phrase ends (a rest of kPhraseRestSec). A single
// foreign note or short chromatic passing notes therefore never change it.
// "Lock Scale" (Config::lock) keeps the key in force. Until kMinNotes notes were
// heard the start key (keyRoot / scaleMode) stays.
//
// Real-time safe: fixed-size state, no allocation; the analysis runs only at
// note starts and phrase ends (72 keys x 12 pitch classes).
#pragma once

#include "Types.h"

namespace vm
{

class AutoScale
{
public:
    static constexpr int kMaxNotes = 16;      ///< Settings::autoScaleNotes, 8 .. 16
    static constexpr int kMinWindow = 8;
    static constexpr int kModeCount = 6;
    /** The scales it chooses from (scale::kScales): Dur, natürlich Moll, Dorisch, Mixolydisch, harmonisch Moll, melodisch Moll. */
    static constexpr int kModes[kModeCount] = { 0, 5, 1, 4, 7, 8 };
    static constexpr int kMinNotes = 6;        ///< before this many notes the start key stays
    static constexpr float kMargin = 0.08f;    ///< score a new key needs above the key in force
    static constexpr float kBias = 0.03f;      ///< the key in force's bonus
    static constexpr double kPhraseRestSec = 0.2;   ///< a rest this long ends a phrase (and starts the next)

    struct Config
    {
        int   notes = 12;          ///< the window, 8 .. 16
        float confidence = 0.6f;   ///< 0.3 .. 0.95
        bool  lock = false;        ///< "Lock Scale"
    };
    static Config configFor (const Settings&) noexcept;

    void prepare (double hopsPerSecond) noexcept;

    /** Starts anew from this key (the start key), with an empty window. */
    void reset (int root, int mode) noexcept;

    /** The tracker was reset: a note in progress is forgotten; the window and the key stay. */
    void forgetNote() noexcept;

    /** One analysis hop: the tracker's events of the hop (note-on, note-off; others are ignored)
        and the input level. True if the key in force changed in this hop. */
    bool hop (const MidiEvent* events, int count, float levelDb, const Config&) noexcept;

    int   root() const noexcept           { return keyRoot; }      ///< the key in force: 0 = C .. 11
    int   mode() const noexcept           { return keyMode; }      ///< scale::kScales index
    float confidence() const noexcept     { return keyConfidence; } ///< of the key in force at the last decision
    int   notes() const noexcept          { return heard; }        ///< notes in the window (with the sounding one)
    bool  locked() const noexcept         { return isLocked; }
    /** The last change came with a note that started in that hop (Engine: OutputStage::keyFollowsNote). */
    bool  changedWithNote() const noexcept { return withNote; }
    unsigned changes() const noexcept     { return changeCount; }

    /** The analysis of the window now (for tests and tools). */
    struct Result
    {
        int   root = 0, mode = 0;     ///< the best key (with the bonus of the key in force)
        float score = 0.0f, confidence = 0.0f;
        float currentScore = 0.0f, currentConfidence = 0.0f;
    };
    Result analyse() const noexcept;

private:
    struct Note
    {
        int   note = -1;
        float weight = 0.0f;       ///< duration x accent
        bool  first = false;       ///< starts a phrase
        bool  last = false;        ///< ends a phrase
        bool  longNote = false;
        unsigned serial = 0;
    };

    void finish() noexcept;
    void decide (unsigned serial, bool atNoteStart) noexcept;
    void gather (float (&weight)[12], float (&cue)[12], float& total, int& count) const noexcept;
    float durationWeight (int hops) const noexcept;
    float accentOf (float onsetDb) const noexcept;

    double hopRate = 750.0;
    int  phraseRestHops = 150, longHops = 450, onsetHops = 22;
    Config cfg;

    Note ring[kMaxNotes];
    int  ringHead = 0, ringCount = 0;   // finished notes, newest at ringHead - 1

    // the sounding note
    bool  curActive = false;
    int   curNote = -1, curHops = 0;
    float curOnsetDb = -120.0f;
    bool  curFirst = true;
    unsigned serial = 0;

    int   restHops = 1 << 20;
    bool  pendingEnd = false;
    float avgOnsetDb = 0.0f;
    bool  haveAvg = false;

    int   keyRoot = 0, keyMode = 0;
    float keyConfidence = 0.0f;
    int   heard = 0;
    bool  isLocked = false;
    bool  withNote = false;
    unsigned changeCount = 0;

    int   streakRoot = -1, streakMode = -1, streak = 0;
    unsigned streakSerial = 0;
};

} // namespace vm
