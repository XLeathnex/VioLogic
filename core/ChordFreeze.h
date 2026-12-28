// One action per press. The release simply rearms the button. A Step is
// resolved against the live harmony in OutputStage (R7f), never the frozen one.
#pragma once

#include "Types.h"

namespace vm
{
class ChordFreeze
{
public:
    bool press (Settings& s) noexcept
    {
        if (down)
            return false;
        down = true;
        if (s.freezeStepMode)
        {
            s.freezeHarmony = true;
            ++s.freezeHarmonyStep;
        }
        else
            s.freezeHarmony = ! s.freezeHarmony;
        return true;
    }

    // The CC 25 pedal sends exactly 127 and 0. Intermediate messages must
    // neither fire a second take nor rearm the switch.
    bool controller (int value, Settings& s) noexcept
    {
        if (value == 0)
            release();
        return value == 127 && press (s);
    }

    void release() noexcept { down = false; }
    bool held() const noexcept { return down; }

private:
    bool down = false;
};
} // namespace vm
