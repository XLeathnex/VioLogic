// ViolinMIDI core - 2.3: two small decisions of the audio path, kept apart so they can be tested.
//
// AudioPitchGuard: the input pitch the audio voices are measured from (Engine::updateHarmonizerFrame).
//   Normally the tracker's accepted pitch. While the jump guard holds a leap back, the harmonizer hears
//   the leap, so 2.2 took the raw estimate of every hop there. On the 2026-11-30 takes that estimate
//   flipped between string, octave and fifth hop by hop (G2 / G3 / D4 on one stroke), so the frame's
//   period and the voices' intervals jumped every hop: a new layer and crossfade each time, layers taken
//   away mid-fade, crackle (45 takes, wet-only clicks 317 / 476 with the root on / off; 36 / 114 with this).
//   Now a raw estimate counts only when it is clear (clarity 0.85+, no octave doubt) and either near the
//   pitch in use (vibrato) or the same for kStableHops hops in a row (a real new pitch, which the
//   harmonizer crossfades); otherwise the last trusted pitch holds. The run of clear estimates is counted
//   in every hop, since a leap is usually a hop or two old when the guard starts to hold it.
//
// CertainGate: "Ganz sicher" (Response::Certain), the audio side. The tracker starts and changes notes
//   only on a confident lock (NoteTracker C1..C3); a note start or an accepted change opens the gate.
//   Within a note, kCloseHops doubtful hops in a row (unvoiced, clarity under 0.70, octave doubt, more
//   than half a semitone from the note's pitch, a transition or a held leap) close it: the voices fade out
//   within a few ms (Harmonizer::Frame::mute) and stay silent for at least 25 ms and until kOpenHops
//   certain hops in a row (clarity 0.90+, none of the doubts), or until the tracker's next lock.
//
// Plain C++17, no allocation: called once per analysis hop on the audio thread.
#pragma once

#include <cmath>

namespace vm
{

struct AudioPitchGuard
{
    static constexpr float kClarity = 0.85f;   // a raw estimate counts only this clear, without octave doubt, ...
    static constexpr float kBand = 0.5f;       // ... near the pitch in use (same note: vibrato, intonation) ...
    static constexpr int   kStableHops = 5;    // ... or this many hops in a row near each other (7 ms): a new pitch

    float heard = -1.0f, cand = 0.0f;
    int   candHops = 0;

    void reset() noexcept   { heard = -1.0f; candHops = 0; }

    /** `tracked`: the tracker's accepted pitch; `held`: the jump guard holds a leap back now;
        the rest is the detector's estimate of this hop. Returns the pitch to measure the voices from. */
    float update (float tracked, bool held, bool voiced, float raw, float clarity, bool octaveDoubt) noexcept
    {
        const bool clear = voiced && raw > 0.0f && clarity >= kClarity && ! octaveDoubt;
        if (! clear)
            candHops = 0;
        else if (candHops > 0 && std::abs (raw - cand) < kBand)
            ++candHops;
        else
        {
            cand = raw;
            candHops = 1;
        }

        if (! held || heard < 0.0f)
            heard = tracked;
        else if (clear && (std::abs (raw - heard) < kBand || candHops >= kStableHops))
            heard = raw;   // the same note (vibrato), or a new pitch that holds
        return heard;
    }
};

struct CertainGate
{
    static constexpr float kOpenClarity = 0.90f;   // a hop this clear (no octave doubt, on the note's pitch) is certain ...
    static constexpr float kHoldClarity = 0.70f;   // ... below this (or unvoiced, octave doubt, away, a transition) doubtful
    static constexpr float kBand = 0.5f;
    static constexpr int   kOpenHops = 6;          // certain hops in a row that open the gate again (8 ms)
    static constexpr int   kCloseHops = 3;         // doubtful hops in a row that close it (4 ms)
    static constexpr int   kMinClosedHops = 19;    // once closed, it stays so at least this long (25 ms): no flutter

    bool open = false;
    int  clearHops = 0, doubtHops = 0, closedHops = 0, note = -1;
    unsigned attacks = 0;

    void reset() noexcept   { open = false; clearHops = doubtHops = closedHops = 0; note = -1; }

    /** One hop while the tracker holds a note. `settled`: not in a transition and no leap held back;
        `trackerNote` / `trackerAttacks`: a change of either is the tracker's own new lock.
        2.3.1 `ringing` (NoteTracker::ringing()): the note only rings out under In. Its overtones
        take over and the estimate's doubt grows (octave doubt, less clarity, flips, drift) while
        nothing new can start: an open gate stays open, as a Schmitt trigger (no flutter in the
        decay). The tracker still decides: a change of note is a new lock, its end ends the gate. */
    bool update (float tracked, bool settled, int trackerNote, unsigned trackerAttacks,
                 bool voiced, float raw, float clarity, bool octaveDoubt, bool ringing = false) noexcept
    {
        const bool near = voiced && std::abs (raw - tracked) < kBand;
        const bool certain = near && settled && clarity >= kOpenClarity && ! octaveDoubt;
        const bool doubt = ! ringing && (! near || ! settled || clarity < kHoldClarity || octaveDoubt);
        clearHops = certain ? clearHops + 1 : 0;
        doubtHops = doubt ? doubtHops + 1 : 0;
        const bool locked = trackerNote != note || trackerAttacks != attacks;
        note = trackerNote;
        attacks = trackerAttacks;
        closedHops = open ? 0 : closedHops + 1;
        if (locked && settled)
            open = true;
        else if (! open && clearHops >= kOpenHops && closedHops >= kMinClosedHops)
            open = true;
        else if (open && doubtHops >= kCloseHops)
            open = false;
        return open;
    }
};

} // namespace vm
