// ViolinMIDI core - tells a slide on the string from a finger step (2.2, the glissando lock).
//
// Fed once per analysis hop with what the tracker plays: its note (-1 = none), its
// continuous pitch (fractional MIDI note, in every bend mode) and whether a new bow
// stroke began in this hop (a fresh note or a re-attack, not a legato change).
//
// G1  The note the pitch rests on: at an attack (or the first hop of a note) the
//     semitone nearest to the pitch; later a semitone the pitch has stayed within
//     0.3 of for 40 ms, while nothing is held (G3).
// G2  A slide: the pitch is more than half a semitone away from the note it rested
//     on, it got there by moving one way by more than half a semitone within the
//     last 80 ms (reversals of up to 0.1 semitone are jitter), in small moves (no
//     single hop jumps more than 0.3 semitone), and it has not yet stayed within 0.3
//     of a semitone for 40 ms.
// G3  held() turns on with a slide and stays on - also once the pitch rests again -
//     until a new attack, a finger step, or the end of the note.
// G4  A finger step: the pitch jumps by more than 0.3 semitone from one hop to the
//     next (the tracker holds the old pitch while a finger changes and then jumps to
//     the new one). It ends the hold at once and is the note the pitch rests on now.
//     stepped() is true for that hop.
//
// Vibrato stays within half a semitone of the note and never counts as a slide.
// Real-time safe: fixed arrays, no allocation.
#pragma once

#include <algorithm>
#include <cmath>

namespace vm
{

class GlissDetector
{
public:
    static constexpr float kCrossSemis   = 0.5f;    // G2: past the half-way point
    static constexpr float kMoveSemis    = 0.5f;    // G2: moved this far within the window
    static constexpr float kJitterSemis  = 0.1f;    // G2: a reversal this small is still one way
    static constexpr float kStepSemis    = 0.3f;    // G4: a jump between two hops
    static constexpr float kRestSemis    = 0.3f;    // G1: resting within this of a semitone
    static constexpr double kWindowSec   = 0.080;
    static constexpr double kRestSec     = 0.040;

    void prepare (double hopsPerSecond) noexcept
    {
        const double rate = std::max (50.0, hopsPerSecond);
        windowHops = std::min (kRing - 1, std::max (2, (int) std::lround (kWindowSec * rate)));
        restHops = std::max (1, (int) std::lround (kRestSec * rate));
        reset();
    }

    void reset() noexcept
    {
        count = 0;
        pos = 0;
        restNote = -1;
        nearNote = -1;
        nearCount = 0;
        slidingNow = false;
        steppedNow = false;
        holding = false;
    }

    void update (int trackedNote, float pitch, bool attack) noexcept
    {
        slidingNow = false;
        steppedNow = false;

        if (trackedNote < 0 || ! std::isfinite (pitch))
        {
            reset();
            return;
        }

        const int nearest = (int) std::lround (pitch);
        const bool near = std::abs (pitch - (float) nearest) <= kRestSemis;

        if (attack || count == 0)
        {
            // G1: a new stroke starts from where it is.
            count = 0;
            push (pitch);
            restNote = nearest;
            nearNote = near ? nearest : -1;
            nearCount = near ? 1 : 0;
            holding = false;
            return;
        }

        const float prev = at (0);

        if (near && nearest == nearNote)
        {
            ++nearCount;
        }
        else
        {
            nearNote = near ? nearest : -1;
            nearCount = near ? 1 : 0;
        }

        if (std::abs (pitch - prev) > kStepSemis)
        {
            // G4: the finger stepped. The movement starts again from here.
            count = 0;
            push (pitch);
            restNote = nearest;
            holding = false;
            steppedNow = true;
            return;
        }

        push (pitch);

        const bool rests = nearCount >= restHops;
        slidingNow = ! rests && std::abs (pitch - (float) restNote) > kCrossSemis && movedOneWay();

        if (slidingNow)
            holding = true;                                   // G3
        else if (rests && ! holding)
            restNote = nearNote;                              // G1
    }

    bool sliding() const noexcept  { return slidingNow; }   ///< G2: in this hop
    bool held() const noexcept     { return holding; }      ///< G3
    bool stepped() const noexcept  { return steppedNow; }   ///< G4: in this hop
    int  restingNote() const noexcept { return restNote; }

private:
    static constexpr int kRing = 256;

    void push (float pitch) noexcept
    {
        ring[pos] = pitch;
        pos = (pos + 1) % kRing;
        count = std::min (count + 1, kRing);
    }

    /** The pitch `back` hops ago (0 = the newest). */
    float at (int back) const noexcept   { return ring[(pos - 1 - back + 2 * kRing) % kRing]; }

    bool movedOneWay() const noexcept
    {
        const int span = std::min (count - 1, windowHops);
        if (span < 1)
            return false;

        // From the oldest pitch in the window to now: far enough, one way, in small moves.
        const float first = at (span);
        const float net = at (0) - first;
        if (std::abs (net) <= kMoveSemis)
            return false;

        const float dir = net > 0.0f ? 1.0f : -1.0f;
        float best = first * dir;
        for (int k = span - 1; k >= 0; --k)
        {
            const float p = at (k) * dir;
            if (best - p > kJitterSemis)
                return false;
            best = std::max (best, p);
        }
        return true;
    }

    float ring[kRing] = {};
    int   count = 0, pos = 0;
    int   windowHops = 60, restHops = 30;
    int   restNote = -1, nearNote = -1, nearCount = 0;
    bool  slidingNow = false, steppedNow = false, holding = false;
};

} // namespace vm
