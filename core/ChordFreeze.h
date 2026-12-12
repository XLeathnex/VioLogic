// ViolinMIDI core - the "Harmonie halten" button's two modes (2.3, Chord Freeze).
//
// Toggle mode: a short press freezes the harmony (Settings::freezeHarmony), the
// next one releases it. Holding the button for kHoldSec switches to step mode
// and the chord is frozen (if the press had released it, the chord played then).
// Step mode: every short press takes the chord played now in place of the
// frozen one (Settings::freezeHarmonyStep, OutputStage R7f) and keeps it until
// the next press; holding for kHoldSec again returns to toggle mode and the
// frozen chord ends.
//
// A press acts at once (the chord of that moment, no wait for the release);
// the hold acts once, kHoldSec after the press, while the button is still down.
// Used by the button, the MIDI remote (note on/off, controller >= 64 / < 64),
// the performance view and the camera's gestures (a nod is a press and release).
// Plain C++, message thread; the Settings it changes go to the engine as usual.
#pragma once

#include "Types.h"

#include <algorithm>

namespace vm
{

class ChordFreeze
{
public:
    static constexpr double kHoldSec = 4.0;

    /** The button goes down at `nowSec`. Returns true if `s` changed. A press while it is
        already down (a controller repeating 127) is ignored. */
    bool press (double nowSec, Settings& s) noexcept
    {
        if (down)
            return false;
        down = true;
        holdDone = false;
        pressedAt = nowSec;

        if (! step)
            s.freezeHarmony = ! s.freezeHarmony;
        else if (s.freezeHarmony)
            ++s.freezeHarmonyStep;
        else
            s.freezeHarmony = true;   // something else ended the freeze meanwhile
        return true;
    }

    /** The button comes up. Nothing changes in the settings (the press already acted). */
    bool release (double /*nowSec*/, Settings& /*s*/) noexcept
    {
        down = false;
        holdDone = false;
        return false;
    }

    /** Call regularly while the button is down: after kHoldSec the mode changes (once per
        press). Returns true if the mode or `s` changed. */
    bool tick (double nowSec, Settings& s) noexcept
    {
        if (! down || holdDone || nowSec - pressedAt < kHoldSec)
            return false;
        holdDone = true;
        return setStepMode (! step, s);
    }

    /** A press and its release at once (a nod of the head, a click). */
    bool tap (double nowSec, Settings& s) noexcept
    {
        const bool changed = press (nowSec, s);
        release (nowSec, s);
        return changed;
    }

    /** What the hold does, directly: step mode on (the chord frozen) or off (released). */
    bool setStepMode (bool on, Settings& s) noexcept
    {
        const bool changed = on != step || s.freezeHarmony != on;
        step = on;
        s.freezeHarmony = on;
        return changed;
    }

    bool stepMode() const noexcept { return step; }
    bool held() const noexcept     { return down; }

    /** 0..1 while the button is down and the hold has not acted yet (for its display), else 0. */
    float holdProgress (double nowSec) const noexcept
    {
        if (! down || holdDone)
            return 0.0f;
        return (float) std::min (1.0, std::max (0.0, (nowSec - pressedAt) / kHoldSec));
    }

    /** Toggle mode, the button up; the settings are left alone. */
    void reset() noexcept
    {
        step = down = holdDone = false;
        pressedAt = 0.0;
    }

private:
    bool step = false, down = false, holdDone = false;
    double pressedAt = 0.0;
};

} // namespace vm
