// ViolinMIDI core - 2.4: the intonation meter ("Zielton- & Intonationsanzeige").
//
// Once per analysis hop: the note the player aims at (the target, with hysteresis), how far the
// vibrato-free pitch is from it in cents (equal temperament, or just intonation above the tonic of
// the active key), the fast vibrato excursion apart from it, and flat / in tune / sharp.
//
//  - The slow mean: two moving averages in a row, one vibrato period each (1/6 s and 1/4.8 s, so a
//    vibrato of 4.5 .. 7 Hz leaves at most a few percent of its width). The display's needle shows
//    it; the vibrato is reported apart (excursion: now, vibrato: its width).
//  - The target: a real change moves it at once and restarts the mean (the name never lags, the
//    needle starts calm): a new note after a pause, an attack the caller reports (`onset`), a leap
//    of more than 0.85 semitone that lasts 20 ms, a step of more than 0.7 semitone that lasts 50 ms.
//    A slow glide moves it once its mean is 0.62 semitone away. A vibrato of +-40 cents near the
//    half-semitone border changes nothing.
//
// Real-time safe: no allocation (fixed buffers), a few dozen operations per hop.
#pragma once

#include <cstdint>

namespace vm
{

class Intonation
{
public:
    /** What the cents are measured against ("Bezug"). */
    enum class Reference : int
    {
        Tempered = 0,   ///< equal temperament from a4Hz ("Temperiert")
        Just     = 1    ///< a scale degree: its just interval above the key's tonic ("Rein (Tonart)"); outside the scale tempered
    };

    enum class State : int { None = 0, Flat = 1, InTune = 2, Sharp = 3 };

    static constexpr float kInTuneCents = 5.0f;           ///< the spec's tolerance window, +-5 cents
    static constexpr float kStateHysteresisCents = 1.0f;  ///< in tune stays in tune up to 6 cents (no flicker at the edge)
    static constexpr float kProvisionalShare = 0.4f;      ///< the first average alone leaves up to 0.3 of a 4.5 Hz vibrato's width

    /** The key a just target is counted in: its tonic and the pitch classes of its scale. */
    struct Key
    {
        int root = -1;          ///< pitch class of the tonic, -1 = none (everything tempered)
        uint16_t mask = 0;      ///< bit n: pitch class n belongs to the scale
        bool valid() const noexcept   { return root >= 0 && mask != 0; }
    };

    /** A fixed key: tonic and Settings::scaleMode (scale::kScales). */
    static Key keyOf (int root, int scaleMode) noexcept;
    /** Any scale: its tonic and `count` steps above it (a chord scale of Chord.h, 7 steps). */
    static Key keyOf (int root, const int8_t* steps, int count) noexcept;

    /** Cents of the just interval `semitones` above the tonic (0 .. 11): 1/1, 16/15, 9/8, 6/5, 5/4,
        4/3, 45/32, 3/2, 8/5, 5/3, 9/5, 15/8. */
    static float justCents (int semitones) noexcept;
    /** Just minus tempered for the note in the key, in cents (E in C major: -13.7); 0 for a note
        outside the scale or without a key. */
    static float justOffsetCents (int note, const Key& key) noexcept;

    struct Input
    {
        float pitch = 0.0f;      ///< detected pitch, fractional MIDI note (measured from a4Hz), 0 = none
        bool  voiced = false;
        float a4Hz = 440.0f;
        Key   key;               ///< the active key (fixed key, the chord's scale, Auto-Scale), for Reference::Just
        Reference reference = Reference::Tempered;
        bool  onset = false;     ///< the caller heard a new attack now (optional): a new target at once
    };

    struct Reading
    {
        bool  active = false;      ///< a note is measured (voiced, or a short gap after it)
        bool  settled = false;     ///< the mean covers a whole vibrato period since the target changed
        bool  provisional = false; ///< settled on the first average only, or a gap still in the averages: a slow vibrato may still move the mean (slack())
        int   note = -1;           ///< the target, MIDI note; -1 = none yet
        float meanPitch = 0.0f;    ///< the vibrato-free pitch, fractional MIDI note
        float temperedCents = 0.0f;///< meanPitch - note, in cents
        bool  inScale = false;     ///< the note is a degree of the key: the just target applies
        int   keyRoot = -1;        ///< the key's tonic (pitch class), -1 = none
        float justOffset = 0.0f;   ///< cents of the just target above the tempered one (0 unless inScale)
        float cents = 0.0f;        ///< deviation from the target of the input's reference
        State state = State::None; ///< of `cents`, with hysteresis
        float excursion = 0.0f;    ///< the fast vibrato: the pitch now minus the mean, cents
        float vibrato = 0.0f;      ///< the vibrato's width (half its peak-to-peak), cents
        float targetHz = 0.0f;     ///< the target of the input's reference, in Hz (from a4Hz)
        unsigned serial = 0;       ///< counts the target changes that restarted the mean

        /** The deviation against the other reference (the engine measures, the window chooses). */
        float centsFor (Reference r) const noexcept   { return temperedCents - (r == Reference::Just ? justOffset : 0.0f); }
        /** How far a slow vibrato may still move the mean while provisional (cents): a verdict that this could
            change is not given yet. While provisional, `vibrato` is at least half the pitch's range over the
            first average's window (at least 0.85 of a 4.5 to 7 Hz vibrato's width; the mean may still be off
            by up to 0.30 of it). */
        float slack() const noexcept   { return provisional ? vibrato * kProvisionalShare : 0.0f; }
    };

    void prepare (double hopsPerSecond) noexcept;
    void reset() noexcept;
    const Reading& update (const Input&) noexcept;
    const Reading& reading() const noexcept   { return out; }

    /** Flat / in tune / sharp for a deviation, with hysteresis: `previous` in tune stays in tune up to
        kInTuneCents + kStateHysteresisCents. `slack`: the deviation may still be off by this much; a verdict
        it could change is not given: then `previous` stays while the deviation is still on its side (a
        verdict never contradicts the needle), otherwise None (no verdict yet). */
    static State classify (float cents, State previous, float slack = 0.0f) noexcept;

    /** The reading in one 64-bit word, for the meters between the audio thread and the window
        (note, active, settled, inScale, keyRoot; tempered cents, just offset and vibrato to 0.01 cent).
        0 = no reading. */
    static uint64_t pack (const Reading&) noexcept;
    static Reading unpack (uint64_t) noexcept;

    /** The note names of the app (Widgets' noteName): "C", "C♯" ... "B" (UTF-8), and the octave (60 = C4). */
    static const char* pitchName (int note) noexcept;
    static int octaveOf (int note) noexcept;
    /** The frequency of a fractional MIDI note. */
    static float noteHz (float note, float a4Hz) noexcept;

    // Timing (public for the tests)
    static constexpr double kMeanA = 1.0 / 6.0;    ///< the first moving average: zero at 6 Hz
    static constexpr double kMeanB = 1.0 / 4.8;    ///< the second: zero at 4.8 Hz
    static constexpr float  kLeapSemis = 0.85f;    ///< a leap this far from the target...
    static constexpr double kLeapSec = 0.020;      ///< ...that lasts this long is a new note
    static constexpr float  kStepSemis = 0.70f;    ///< a step this far...
    static constexpr double kStepSec = 0.050;      ///< ...that lasts this long is a new note
    static constexpr float  kStraySemis = 1.5f;    ///< a hop this far from the target that starts nothing is a stray (octave, period error): not averaged
    static constexpr float  kDriftSemis = 0.62f;   ///< the mean this far away (a glide): the target follows
    static constexpr double kHoldSec = 0.12;       ///< the pitch may vanish this long within a note
    static constexpr double kGapSec = 0.010;       ///< a gap this long within a note makes the reading provisional again
    static constexpr double kVibratoSec = 0.25;    ///< the vibrato width's smoothing
    static constexpr int    kMaxBox = 512;         ///< hops per moving average at most (750 hops/s: 125 and 156)

private:
    struct Box
    {
        float buf[kMaxBox] = {};
        int len = 1, count = 0, pos = 0;
        double sum = 0.0;

        void clear() noexcept   { count = 0; pos = 0; sum = 0.0; }
        float push (float x) noexcept;
        bool full() const noexcept   { return count >= len; }
    };

    void restart (int note, float pitch) noexcept;
    void finish (const Input& in) noexcept;
    float pushMean (float x) noexcept;   // x = pitch - ref into both averages; the mean (absolute)

    double hopRate = 750.0;
    float vibCoeff = 1.0f;
    int leapHops = 15, stepHops = 38, holdHops = 90, gapMinHops = 8;

    Box boxA, boxB;
    float ref = 0.0f;          // the pitch the averages are measured from (numerical range)
    float vibSquare = 0.0f;    // mean square of the excursion, semitones^2
    float vibWeight = 0.0f;    // the same smoothing of a constant 1: corrects vibSquare for its start at 0
    int awayCandidate = -1, awayHops = 0, leapRun = 0, gapHops = 0;
    int unsureHops = 0;        // after a gap: hops until its fill has left both averages (provisional till then)
    State lastState = State::None;
    Reading out;
};

} // namespace vm
