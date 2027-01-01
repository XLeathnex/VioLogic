// ViolinMIDI core - turns the per-hop pitch/level stream into MIDI.
//
// The violin-specific decisions live here:
//   * a finger change under one bow is a sudden pitch step  -> new note (legato)
//   * a finger sliding on the string is a continuous change -> pitch bend
//   * a new bow stroke on the same pitch (level dips, then rises) -> new note
//   * vibrato can be passed on, filtered out, or ignored (three bend modes)
//   * bow loudness is followed continuously with a controller (CC11, CC1 or CC2)
//   * velocity can also reflect how the note began (plucked or bowed)
//
// 2.1: the camera announces changes of bow (Settings::bowAssist, Input::bowCue).
// The audio still decides when; the camera only lets a softer dip count:
//
// B1  Without bowAssist, or when bowCue has not been true in the last 60 ms,
//     the tracker does exactly what 2.0 does, event for event.
// B2  The cue is on while bowAssist is set and bowCue is true now or was within
//     the last 60 ms, and its window is not spent. Spent is cleared once bowCue
//     has been false for 60 ms.
// B3  Same pitch. While the cue is on, a drop of bowCueDipDb (3 .. 8) below the
//     recent maximum arms the dip like 2.0's 9 dB drop (deepening to 9 dB makes
//     it 2.0's dip). When the level is back up by min (6, 0.6 bowCueDipDb) above
//     the dip's minimum, the note is at least 40 ms old and not dying away, and
//     the pitch is not in a transition: note-off and note-on of the same note in
//     this hop, at the same sample offset, with the velocity of a new attack.
// B4  New pitch. While the cue is on and such a dip is armed (or B5 waits), a
//     pitch step the transition logic accepts (a new note, not dying, the note
//     at least 40 ms old) is note-off old, then note-on new with the velocity
//     of a new attack, same offset - instead of the legato order (new on, old
//     off, soft velocity). A step without such a dip stays legato.
// B5  A rise of B3 during a pitch transition waits: a step then is B4, a return
//     to the old pitch (a stray estimate) within 60 ms is B3 at that hop;
//     anything else drops it.
// B6  A dip of 9 dB or more is 2.0's new stroke, cue or not; it spends an open
//     window.
// B7  At most one new stroke per window (B3, B4 or B6).
//
// attacks() counts the note-ons with a new attack (a fresh note, B3, B4; not a
// legato change), cueStrokes() the strokes made by B3 and B4. Neither is reset.
//
// 2.2, detection fixes (all always on):
// D1  A pitch transition inside a sounding note ends at its timeout only with an
//     estimate of onset clarity; the timeout is measured in periods of the lower
//     of the old and the new pitch, and after four timeouts the estimate is taken
//     anyway. (A scratchy bow change on a low string no longer becomes a random note.)
// D2  Quantized mode: a change of semitone needs a hop with clarity 0.8 or more,
//     or has waited 40 ms.
// D3  A new bow stroke out of a slow fall (a ringing string, a stroke getting
//     softer): armed 9 dB below the note's own peak after the attack, it fires on
//     a rise of 6 dB within 40 ms, back within 18 dB of the peak, at the same pitch.
// D4  Within 40 ms of a note's start, an octave correction downwards to an
//     estimate of clarity 0.98 or more, clearly above the start's, bypasses the
//     octave and the jump guards (an attack that began on an overtone).
// D5  Settings::doubleString: the jump guard is off.
// D6  A rise already accepted as a fresh stroke by D3 or B6 is not tested
//     against the stricter same-pitch tail threshold for a second time.
// D7  A fast attack crossing In and rapidly decaying above Out may finish
//     confirmation on its tail. Require a stable pitch and no octave doubt.
//     "Ganz sicher" retains the full C1 confirmation.
//
// 2.3, Response::Certain ("Ganz sicher"), on top of Safe's longer window:
// C1  A note starts only after 8 hops (and 3 periods) of estimates with clarity
//     0.90 or more; a hop with octave doubt starts the count again.
// C2  A change of pitch inside a note counts only such hops (6 in a row, 2 periods),
//     and its timeout ends a transition only with such a hop.
// C3  Never a doubtful pitch: where the other modes take the estimate anyway (after
//     four timeouts), the note ends instead. A short loss of lock (a bow change,
//     a stray estimate) keeps the note; a pitch that comes back is the note again.
//     The audio gate (silent while in doubt) is the Engine's (Engine::updateCertainGate).
#pragma once

#include "Types.h"

#include <vector>

namespace vm
{

class NoteTracker
{
public:
    struct Input
    {
        bool  voiced  = false;
        float pitch   = 0.0f;     ///< fractional MIDI note, valid when voiced
        float clarity = 0.0f;
        float hintClarity = 0.0f; ///< periodicity still present at the sounding note's period
        float hintFundamentalDb = 0.0f; ///< 2.3.1: PitchDetector::Result::hintFundamentalDb
        bool  octaveDoubt = false; ///< the detector suspects an overtone
        float levelDb = -120.0f;  ///< RMS level of the filtered input
        bool  bowCue = false;     ///< 2.1: the camera announces a change of bow now (Settings::bowAssist)
    };

    void prepare (double hopsPerSecond);

    /** Forgets everything without sending MIDI. */
    void reset() noexcept;

    /** Call once per analysis hop. Appends events at the given sample offset. */
    void process (const Input& in, const Settings& settings, int sampleOffset, MidiEventList& out);

    /** Ends the sounding note and returns the controllers to neutral. */
    void shutdown (int sampleOffset, MidiEventList& out);

    bool  isActive() const noexcept      { return active; }
    Silent silentWhy() const noexcept    { return active ? Silent::none : idleReason; }
    int   note() const noexcept          { return curNote; }
    float trackedPitch() const noexcept  { return lastPitch; }
    float outputPitch() const noexcept   { return outPitch; }
    /** True while the detector should hold on to the sounding note's period. */
    bool  wantsHint() const noexcept     { return active && ! inTransition; }

    /** 2.1: note-ons with a new attack so far (the audio harmonizer's Frame::attack). */
    unsigned attacks() const noexcept;
    /** 2.1: new strokes the camera's bow cue made (rules B3 and B4), for the display. */
    unsigned cueStrokes() const noexcept;

    /** 2.2: true while the jump guard keeps a wide leap back (the note stays at its
        own pitch until the leap has lasted Settings::jumpLockMs). For the display. */
    bool octaveHeld() const noexcept;  ///< octave guard has not yet accepted a new pitch
    bool jumpHeld() const noexcept       { return active && jumpHolding; }

    /** 2.2: true while the sounding note has glided away from where its last attack
        or clean finger step put it: its vibrato-free pitch (a 60 ms average, vibrato
        up to +-40 cents removed) is more than half a semitone from that point, and it
        got there without a new attack or a step (a slide, a glissando). Vibrato alone
        never sets it. Cleared by a new attack (a fresh note, a re-bow), a clean finger
        change (a sudden step, legato), the note's end, and once the pitch is back
        within a quarter semitone of that point. Same in all bend modes. */
    bool sliding() const noexcept        { return active && gliding; }

    /** 2.3.1: true while the note only rings out: its level fell under In (Settings::gateDb),
        falling faster than its peak (3 dB below it), and has neither come back 2 dB above In nor
        levelled off since; a new attack ends it. "Ganz sicher" keeps the harmonizer open then
        (CertainGate). While the note's own period (and, under an estimate above it, its own
        fundamental) is still there, the tracker also keeps the note against the estimate flipping
        to its overtones (ringing hold); anything else still changes or ends it. Out ends the note. */
    bool ringing() const noexcept        { return active && ringingNow; }

private:
    void applySettings (const Settings& s, int offset, MidiEventList& out);
    enum class ExprUpdate { Follow, Raise, Seed };
    void updateExpression (float levelDb, int offset, MidiEventList& out, ExprUpdate kind);
    void handBackControllers (unsigned mask, int offset, MidiEventList& out);
    void processIdle (const Input& in, int offset, MidiEventList& out);
    void processActive (const Input& in, int offset, MidiEventList& out);
    void startNote (float pitch, float levelDb, int offset, MidiEventList& out);
    void endNote (int offset, MidiEventList& out);
    void switchNote (int newNote, float levelDb, int offset, MidiEventList& out);
    void acceptPitch (float pitch, float levelDb, bool step, int offset, MidiEventList& out);
    void sendBend (float semitones, int offset, MidiEventList& out);
    void sendBendValue (int value14, int offset, MidiEventList& out);
    void sendController (int number, int value, int offset, MidiEventList& out);
    int  velocityFor (float levelDb) const noexcept;
    int  noteOnVelocity (float levelDb, bool softStart) const noexcept;
    float attackSlopeDbPerMs() const noexcept;
    int  clampNote (int n) const noexcept;
    float periodInHops (float pitch) const noexcept;
    bool  attackInProgress() const noexcept;
    void resetSmoother (float pitch) noexcept;
    float smooth (float pitch) noexcept;
    void fillHistory (float pitch) noexcept;
    void pushHistory (float pitch) noexcept;
    // 2.1: the bow cue (B1 - B7)
    void updateCue (bool bowCue) noexcept;
    bool cueRecent() const noexcept      { return cfg.bowAssist && hopsSinceCue <= cueGraceHops; }
    bool cueOn() const noexcept          { return cueRecent() && ! cueSpent; }
    void cueStroke (float pitch, float levelDb, int offset, MidiEventList& out);

    Settings cfg;
    bool haveCfg = false;
    double hopRate = 750.0;

    // timing, in hops
    int confirmHops = 3, holdHops = 22, quietHopsNeeded = 2, stableHops = 2, octaveStableHops = 8;
    int transitionMaxHops = 18, minRetriggerHops = 30, ccMinHops = 4;
    int doubtHops = 22, subharmonicGuardHops = 75, sameNoteHops = 150, deferMaxHops = 34;
    int attackWindowHops = 52, levelAgoHops = 11;
    // playing aids: holdHops above follows Settings::bridgeMs; the jump guard
    // ("wrong string filter") watches jumpWindowHops after a note began and
    // makes a wide leap last jumpLockHops before it is believed
    int jumpWindowHops = 60, jumpLockHops = 38;
    float onsetClarity = 0.80f, sustainClarity = 0.55f, holdPeriods = 1.15f, onsetPeriods = 1.0f;
    float peakDecayPerHop = 0.004f, recentDecayPerHop = 0.08f, onsetGateDecayPerHop = 0.027f;
    float exprAttack = 0.2f, exprRelease = 0.03f;
    float exprSmoothCoeff = 1.0f;   // extra one-pole on the controller level, 1 = none

    // note state
    bool  active = false;
    int   curNote = 60;
    int   curChannel = 0;
    float lastPitch = 60.0f;   // last accepted raw pitch
    float outPitch = 60.0f;    // pitch after the bend mode has been applied
    int   noteAgeHops = 0;
    int   hopsSinceAttack = 1000000;  // since the bow started this stretch of sound
    int   unvoicedHops = 0;
    int   quietHops = 0;
    float notePeakDb = -120.0f;
    float recentMaxDb = -120.0f;
    bool  dipArmed = false;
    float dipMinDb = 0.0f;

    // short level memory, to see whether the level is still rising
    static constexpr int kLevelHistory = 16;
    float levelHistory[kLevelHistory] = {};
    int   levelHistoryPos = 0;

    // longer level memory, only read at a note-on (articulation)
    static constexpr int kRiseHistory = 64;
    float riseHistory[kRiseHistory] = {};
    int   riseHistoryPos = 0;

    // onset
    int   candCount = 0;
    float candPitch = 0.0f;     // where the current run of consistent estimates began
    float lastLevelDb = -120.0f;
    float onsetGateDb = -200.0f; // raised right after a note, falls back with time
    float idleMinDb = -200.0f;   // lowest level since the last note ended
    int   hopsSinceNoteEnd = 1000000;
    float lastEndedPitch = -100.0f;
    int   deferHops = 0;         // quantized mode: waiting for an unclear start to settle
    Silent idleReason = Silent::none;
    bool  reattack = false;       // an explicit D3/B6 retrigger, valid for one short confirmation
    int   transientHops = 0, transientWindow = 0, transientLookback = 0;
    float transientPeak = -120.0f;

    // step / slide discrimination
    static constexpr int kHistory = 4;
    float history[kHistory] = { 0, 0, 0, 0 };
    int   historyPos = 0;
    bool  inTransition = false;
    float frozenPitch = 0.0f;
    float anchorPitch = 0.0f;    // where the last small jump started from
    int   anchorHops = 1000000;  // hops since then
    float transitionPrev = 0.0f;
    int   transitionHops = 0;
    int   stableCount = 0;
    bool  jumpWatch = false;     // this transition began inside the jump guard's window

    // vibrato filter (moving average with a dead band)
    std::vector<float> smoothBuffer;   // sized for the longest window
    int    smoothLen = 1;              // the part of it in use
    int    smoothPos = 0;
    double smoothSum = 0.0;

    // controller state
    int   lastBend14 = -1;
    int   lastExpression = -1;
    int   hopsSinceExpression = 1000;
    float expressionDb = -120.0f;
    float exprSmoothDb = -120.0f;  // expressionDb after the extra smoothing
    unsigned ownedControllers = 0; // kOwn* bits: sent by us, must be handed back

    // 2.1: the bow cue (B1 - B7)
    bool  dipByCue = false;          // the armed dip is the cue's softer one (B3), not 2.0's
    bool  cueSpent = false;          // B7: this window has had its new stroke
    bool  pendingCueStroke = false;  // B5: the rise came during a pitch transition
    int   hopsSinceCue = 1000000;    // since Input::bowCue was last true (with bowAssist)
    int   pendingCueHops = 0;
    int   cueGraceHops = 45;         // 60 ms
    unsigned attackCount = 0;        // note-ons with a new attack, never reset
    unsigned cueStrokeCount = 0;     // B3 / B4 strokes, never reset

    // 2.2: detection fixes (D1 - D5) and the display / glide state
    float hopClarity = 0.0f;         // clarity of the current hop
    float startClarity = 0.0f;       // clarity at the note's start (fresh or by a change of note)
    int   onsetFixHops = 30;         // D4: 40 ms
    int   quantWaitHops = 0;         // D2: hops a quantized change has waited for a clear hop
    int   quantWaitMaxHops = 30;     // 40 ms
    bool  riseArmed = false;         // D3
    float riseMinDb = 0.0f;
    int   riseMinAge = 0;
    int   riseWindowHops = 30;       // 40 ms
    bool  jumpHolding = false;
    bool  ringingNow = false;    // 2.3.1: under In and falling
    bool  ringingOwn = false;    // 2.3.1: ...with the note's own period still there
    bool  gliding = false;
    float glideAnchor = 60.0f;       // where the last attack or clean step put the pitch
    float glideCentre = 60.0f;       // vibrato-free pitch
    float glideCoeff = 0.03f;        // one-pole, 60 ms
};

} // namespace vm
