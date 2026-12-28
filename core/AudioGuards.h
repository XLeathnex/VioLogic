// ViolinMIDI core - 2.3: two small decisions of the audio path, kept apart so they can be tested.
//
// AudioPitchGuard: the tracker owns the leap/transition window. No raw
// detector estimate can override a held MIDI pitch. Smooth the pitch
// correction in semitones, i.e. in the logarithm of the shift ratio.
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
    void reset() noexcept { valid = false; }

    float update (float correction, double hopSec, float smoothing, bool restart, bool held) noexcept
    {
        if (held && valid)
            return smooth;
        if (! valid || restart || std::abs (correction - smooth) >= 1.0f)
            smooth = correction;
        else
        {
            const double ms = 5.0 + 20.0 * smoothing;
            smooth += (correction - smooth) * (float) -std::expm1 (-1000.0 * hopSec / ms);
        }
        valid = true;
        return smooth;
    }

private:
    float smooth = 0;
    bool valid = false;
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
